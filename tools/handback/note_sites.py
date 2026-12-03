#!/usr/bin/env python3
r"""S110 NOTE_SITES: check and apply the `Sites the build will touch` section of a settle note, mechanically.

  py -I tools\handback\note_sites.py --check NOTE [--root DIR] [--stage-dir DIR]
  py -I tools\handback\note_sites.py --apply NOTE [--root DIR] [--stage-dir DIR]
  py -I tools\handback\note_sites.py --template

FORMAT (one fixed format; docs\agents\note_sites.md repeats it). The section is the heading "Sites the build will touch" (any level 1-6,
case-insensitive) up to the next heading of the same or a higher level. Inside it each site is a heading line

  ### Site N: <repo-relative path>            (optionally  <path>:<line>  : the line is a hint only, never used)

followed by EITHER one or more edit pairs OR one new file OR one staged new file OR one file deletion:
  - an edit pair: a fenced block opened by a line "```current" holding the exact current text (never empty; an insertion quotes the line it
    goes after or before), then a fenced block opened by "```new" holding the replacement in full (an insertion repeats the quoted line).
    Several pairs may follow one heading (same file); each is checked against the file as the pairs above it left it.
  - a new file: ONE fenced block opened by "```file" holding the whole file. --check WARNs (never fails) on a ```file block over
    FILE_WARN_LINES lines: stage it by path instead (below).
  - a STAGED new file (S113 NOTEFILES): ONE line at column 0 `staged: <the heading's path>`. The probe writes the file once (Write tool) in
    the note's staging folder at its repo path: <root>\out\notes\<NOTE>\files\<repo path> (NOTE = the note's file name without .md;
    --stage-dir DIR overrides; land_note.py passes the folder of the checkout the note lives in). --check: the staged file exists, is non-empty
    UTF-8 text without NUL bytes, and the target does not exist yet (or is byte-identical: already applied). --apply copies it byte for byte
    (line endings and encoding kept), folders created. The folder lives under out\ (scratch): it only has to last until the landing.
  - a FILE DELETION (S113 NOTEFILES): ONE line at column 0 `delete file: <the heading's path>`. --check: the file exists and git tracks it
    (`git ls-files` at --root); a file already gone that git still has in its index or HEAD is "already applied". --apply removes it;
    land_note.py stages the removal with the commit. (Not the ```delete block below: that removes LINES of a file.)
  A `staged:` / `delete file:` line stands alone under its heading (no pair, no other block) and names the same path as the heading.
  Every site path is a plain repo path (path_problem): no `..` / `.` part, no drive, no trailing slash, nothing under game_data/, out/,
  generated/ (except generated/rexglue.cmake), any case; anything else is an ERROR in --check and is never written.
Fence lines start at column 0. A fence of four or more backticks carries text that holds triple backticks: it closes only on a line of the
same or a longer run of backticks. Anything else in the section (prose, other fences, the proof commands) is ignored; a heading that is not
a site heading ends the current site. The carried text has no trailing newline of its own: lines are joined with LF.

DELETION (S111 LANDCOPY): removed text that came from the GAME is never quoted in a ```current block (the landing would commit the note, and with it
  the game's text). Under the site heading write a fenced block opened by "```delete" holding one range per line:
      lines A-B sha1 <40 hex>
  A-B = 1-based inclusive line numbers of the file AS COMMITTED (every range of the site counts on the original file; ranges must not overlap),
  sha1 = of those lines, LF-normalised, each line followed by "\n" (`py -I tools\handback\note_sites.py --sha1 FILE A-B` prints it, and the
  line count). --check / --apply compare the hash first and refuse a site whose lines are not those (the file moved on, or a wrong range); the
  lines are removed before the site's current/new pairs are applied. A site may hold ```delete blocks and pairs, not a ```file block. Not
  idempotent: after the apply the lines are gone, so a second run reports a hash mismatch (land_note's --amend resets the file first).
--check: per site OK / OK (already applied) / NOT FOUND / AMBIGUOUS / ERROR. Texts are compared after normalising CRLF to LF on both sides.
  `current` must occur in the file EXACTLY ONCE. A `file` site must not exist yet (or be identical: already applied).
  Last line: `note_sites: N sites, M edits, K new files: OK|FAIL` (K counts ```file and staged files; `, R removed files` is added before the
  colon only when the note deletes files); exit 0 only on OK.
--apply: runs the check first and changes NOTHING unless every site is OK; then writes the edits (each file keeps its own line endings; a file
  with mixed endings is refused), the new files (folders created) and the deletions. A second --apply changes nothing ("already applied").
--template: prints an empty, commented example of the section.
NOTHING TO CHANGE: a probe whose honest answer is "no edits" writes, inside the section, ONE line `No sites: <reason>` (case-insensitive, column
  0, a non-empty reason) and no `### Site` heading. --check prints `note_sites: 0 sites: OK (no sites: <reason>)` and exits 0; --apply changes
  nothing and exits 0; land_note.py refuses it (exit 7: nothing to land). An empty reason, or that line together with a site heading, is an error.
CLAIMS (S111 LODGE): a note may carry ONE fenced block opened by "```claims" (column 0, anywhere in the note), one row per line:
  ADDRESS | MARK | CLAIM | evidence: WHAT YOU READ [| KIND KEY [NAME]] [| seam=TOPIC ours=PATH:LINE verdict=match|replace|repeat] [| system=render]
  e.g.  0x82331BC0 | C | the loading card's release waits for the load task to report done | evidence: decomp sub_82331BC0 +0x40 | site sub_82331BC0+0x40
  The optional TYPE column `KIND KEY [NAME]` (tools\q\qfactkey.py: site sub_X+OFF, role sub_X, field vt:VT+OFF | g:ADDR[+OFF] | ctor:sub_X+OFF,
  embed vt:A+OFF => vt:B, enum arg:sub_X.rN=V, when sub_X) is checked by --check: it must parse and resolve (a site is an instruction of that
  function); an embed row is [C] only when a constructor stores the vptr at that offset.
--check also validates that block (tools\handback\claims.py): every address resolves through the code index (`q addr`), the mark is C / L / U,
  no game code (no instruction text) in the claim or the evidence. tools\handback\lodge_note.py writes the rows to the note's own file
  db\claims\<sNNN>_<NOTE>.json (never an existing db file); land_note.py runs it.
Stdlib only; reads the note and the files it names; 0 game runs."""
import argparse
import difflib
import hashlib
import os
import re
import subprocess
import sys

SECTION_RE = re.compile(r"^(#{1,6})\s+sites the build will touch\b", re.I)
HEADING_RE = re.compile(r"^(#{1,6})\s+\S")
SITE_RE = re.compile(r"^#{1,6}\s+Site\s+\d+\s*:\s*(.+?)\s*$")
NOSITES_RE = re.compile(r"^no sites:(.*)$", re.I)
FENCE_RE = re.compile(r"^(\s*)(`{3,})\s*([A-Za-z]*)\s*$")
LINEHINT_RE = re.compile(r":\d+(-\d+)?$")
DELETE_RE = re.compile(r"^lines\s+(\d+)-(\d+)\s+sha1\s+([0-9a-fA-F]{40})$")
STAGED_RE = re.compile(r"^staged:\s*(\S.*?)\s*$")         # S113 NOTEFILES: a new file staged by path
RMFILE_RE = re.compile(r"^delete file:\s*(\S.*?)\s*$")    # S113 NOTEFILES: the site deletes the whole file
FILE_WARN_LINES = 80   # a ```file block longer than this WARNs: stage it by path (the model writes the file once, the note stays small)

TEMPLATE = """## Sites the build will touch

<!-- note_sites format (docs/agents/note_sites.md): one "### Site N: path" heading per file, then fenced blocks at column 0.
     An edit = a ```current block (exact current text, every line to be replaced, never empty) then a ```new block (full replacement).
     An insertion quotes the line it goes after/before in current and repeats it in new. A new file = ONE ```file block (the whole file)
     for a tiny file; over 80 lines --check WARNs: stage it by path (Site 3). A whole file removed = a `delete file:` line (Site 4).
     Text that contains triple backticks: open and close that block with four (or more) backticks. -->

### Site 1: src/example/thing.h:120
```current
  int a = 1;
  int b = 2;
```
```new
  int a = 1;
  int b = 3;
```

### Site 2: tools/example/new_unit.cpp
```file
// the whole new file (a few lines; a longer one is staged, Site 3)
int main() { return 0; }
```

A new file of any size, staged by path (S113 NOTEFILES): write it ONCE (Write tool) at out\\notes\\<NOTE>\\files\\<repo path>
(NOTE = this note's file name without .md: out\\notes\\MYLANE\\files\\src\\example\\big_module.cpp), then ONE line under the heading:

### Site 3: src/example/big_module.cpp
staged: src/example/big_module.cpp

A whole file removed (tracked by git; the landing commits the removal), ONE line under the heading:

### Site 4: src/example/obsolete.h
delete file: src/example/obsolete.h

Removing text that came from the GAME (names, tables, listings)? Never quote it in ```current (the landing refuses a note that carries copied game text). Use the deletion form under the site heading:

### Site 5: src/example/old_table.h
```delete
lines 120-168 sha1 0123456789abcdef0123456789abcdef01234567
```
(`py -I tools\\handback\\note_sites.py --sha1 FILE 120-168` prints the hash; the range counts on the file as committed.)

Nothing to change? Replace the sites by ONE line at column 0 (and no "### Site" heading): No sites: <the reason, not empty>

The claims (optional, anywhere in the note; written to db\\claims\\<sNNN>_<NOTE>.json by tools/handback/lodge_note.py, which land_note.py runs): ONE ```claims block, one row per
[C] / [L] / [U] claim that has a game address, in OUR words, never a listing: ADDRESS | MARK | CLAIM | evidence: WHAT YOU READ  [| seam=TOPIC ours=PATH:LINE verdict=match|replace|repeat] [| system=render]
```claims
0x82331BC0 | C | the loading card is released only when the load task reports done | evidence: decomp sub_82331BC0 +0x40
0x836F38D0 | L | table of the game's character objects, one word per slot | evidence: inputs_contrib.h:146-158 | system=match
0x825A21E0 | C | the created flag char+5076 is 1 when the info id is <=u 9999 | evidence: asm sub_825A20A0 0x825A21C0..0x825A21E0 | field vt:0x8201E6E8+5076 created_flag
```
The optional TYPE column after the evidence is `KIND KEY [NAME]` (site sub_X+OFF | role sub_X | field vt:VT+OFF | embed vt:A+OFF => vt:B | enum arg:sub_X.rN=V): docs/agents/note_sites.md.

The proof (optional; tools/handback/land_note.py runs it): ONE ```proof block, prove.py's file format, one command per line:
```proof
py -I tools\\example\\thing_selftest.py
compile
lints
```
"""


class NoteError(Exception):
    pass


class NoSites(NoteError):
    """The section holds `No sites: <reason>`: the note's honest answer is 'nothing to change'."""
    def __init__(self, reason):
        NoteError.__init__(self, "no sites: " + reason)
        self.reason = reason


def parse_note(text):
    """-> list of sites {path, edits: [(cur, new)], file: str|None, line: int}. Raises NoteError."""
    return parse_note_full(text)[0]


def parse_proof(text):
    """-> the note's ```proof block text (prove.py's file format) or None. Raises NoteError like parse_note."""
    return parse_note_full(text)[1]


def parse_note_full(text):
    """-> (sites, proof|None). A ```proof block (column 0, anywhere in the section) holds one prove.py command per line; validated
    (not empty, at most one) and otherwise ignored by check / apply."""
    proof = None
    lines = text.lstrip("﻿").replace("\r\n", "\n").split("\n")
    sites, cur_site, in_sec, sec_level = [], None, False, 0
    i, n = 0, len(lines)
    found = False
    nosites = []  # (line, reason) of each `No sites:` line inside the section
    pend_cur = None  # (text, line) of a `current` block waiting for its `new`
    def close_site():
        nonlocal cur_site, pend_cur
        if pend_cur is not None:
            raise NoteError("line %d: a ```current block has no ```new block after it" % pend_cur[1])
        cur_site = None
    while i < n:
        ln = lines[i]
        fm = FENCE_RE.match(ln)
        if fm:
            indent, ticks, tag = fm.groups()
            j = i + 1
            while j < n:
                cm = FENCE_RE.match(lines[j])
                if cm and cm.group(3) == "" and len(cm.group(2)) >= len(ticks):
                    break
                j += 1
            if j >= n:
                raise NoteError("line %d: fence is never closed (a block carrying triple backticks needs a four-backtick fence)" % (i + 1))
            body = "\n".join(lines[i + 1:j])
            if in_sec and indent == "" and tag.lower() == "proof":
                if proof is not None:
                    raise NoteError("line %d: two ```proof blocks" % (i + 1))
                if not [x for x in body.split("\n") if x.strip() and not x.strip().startswith("#")]:
                    raise NoteError("line %d: empty ```proof block (one prove.py command per line)" % (i + 1))
                proof = body + "\n"
            elif in_sec and cur_site is not None and indent == "" and tag.lower() in ("current", "new", "file", "delete") and (cur_site["staged"] or cur_site["remove"]):
                raise NoteError("line %d: site %r: a ```%s block under a `staged:` / `delete file:` line (that line stands alone under its heading)"
                                % (i + 1, cur_site["path"], tag.lower()))
            elif in_sec and cur_site is not None and indent == "" and tag.lower() == "delete":
                if pend_cur is not None or cur_site["file"] is not None:
                    raise NoteError("line %d: site %r: a ```delete block cannot follow an open ```current or sit with a ```file block" % (i + 1, cur_site["path"]))
                rows = [x.strip() for x in body.split("\n") if x.strip()]
                if not rows:
                    raise NoteError("line %d: empty ```delete block (one `lines A-B sha1 <40 hex>` per line)" % (i + 1))
                for r in rows:
                    dm = DELETE_RE.match(r)
                    if not dm or int(dm.group(1)) < 1 or int(dm.group(2)) < int(dm.group(1)):
                        raise NoteError("line %d: bad ```delete row %r (the form is `lines A-B sha1 <40 hex>`, 1 <= A <= B)" % (i + 1, r))
                    cur_site["deletes"].append((int(dm.group(1)), int(dm.group(2)), dm.group(3).lower()))
            elif in_sec and cur_site is not None and indent == "" and tag.lower() in ("current", "new", "file"):
                tag = tag.lower()
                if tag == "current":
                    if pend_cur is not None:
                        raise NoteError("line %d: two ```current blocks in a row" % (i + 1))
                    if cur_site["file"] is not None:
                        raise NoteError("line %d: site %r mixes a file block and an edit" % (i + 1, cur_site["path"]))
                    if body.strip() == "":
                        raise NoteError("line %d: empty ```current block (an insertion quotes the line it goes after or before)" % (i + 1))
                    pend_cur = (body, i + 1)
                elif tag == "new":
                    if pend_cur is None:
                        raise NoteError("line %d: ```new block without a ```current block before it" % (i + 1))
                    cur_site["edits"].append((pend_cur[0], body))
                    pend_cur = None
                else:
                    if cur_site["edits"] or cur_site["deletes"] or pend_cur is not None or cur_site["file"] is not None:
                        raise NoteError("line %d: site %r has a ```file block and another block" % (i + 1, cur_site["path"]))
                    cur_site["file"] = body + "\n"
            i = j + 1
            continue
        km = (STAGED_RE.match(ln) or RMFILE_RE.match(ln)) if in_sec and cur_site is not None else None
        if km:
            kind = "staged" if ln.startswith("staged:") else "remove"
            got = LINEHINT_RE.sub("", km.group(1).strip().strip("`")).replace("\\", "/")
            if got != cur_site["path"].replace("\\", "/"):
                raise NoteError("line %d: `%s` names %r but the site heading names %r (they must be the same repo path)"
                                % (i + 1, ln.split(":")[0] + ":", got, cur_site["path"]))
            if cur_site["edits"] or cur_site["deletes"] or pend_cur is not None or cur_site["file"] is not None or cur_site["staged"] or cur_site["remove"]:
                raise NoteError("line %d: site %r: a `staged:` / `delete file:` line stands alone under its heading (no pair, no other block or line)"
                                % (i + 1, cur_site["path"]))
            cur_site[kind] = True
            i += 1
            continue
        nm = NOSITES_RE.match(ln)
        if nm and in_sec:
            nosites.append((i + 1, nm.group(1).strip()))
        hm = HEADING_RE.match(ln)
        if hm:
            level = len(hm.group(1))
            if in_sec and level <= sec_level:
                close_site()
                in_sec = False
            sm = SECTION_RE.match(ln)
            if sm and not in_sec:
                in_sec, sec_level, found = True, len(sm.group(1)), True
                close_site()
            elif in_sec:
                close_site()
                s = SITE_RE.match(ln)
                if s:
                    path = LINEHINT_RE.sub("", s.group(1).strip().strip("`"))
                    cur_site = {"path": path, "edits": [], "deletes": [], "file": None, "staged": False, "remove": False, "line": i + 1}
                    sites.append(cur_site)
        i += 1
    close_site()
    if not found:
        raise NoteError("section 'Sites the build will touch' not found")
    if nosites:
        if sites:
            raise NoteError("line %d: a `No sites:` line together with a '### Site' heading: keep one of them" % nosites[0][0])
        if len(nosites) > 1:
            raise NoteError("line %d: more than one `No sites:` line" % nosites[1][0])
        if not nosites[0][1]:
            raise NoteError("line %d: `No sites:` needs a reason after the colon" % nosites[0][0])
        raise NoSites(nosites[0][1])
    if not sites:
        raise NoteError("section found, but it has no '### Site N: <path>' heading (nothing to change? write one line: `No sites: <reason>`)")
    for s in sites:
        if not s["edits"] and not s["deletes"] and s["file"] is None and not s["staged"] and not s["remove"]:
            raise NoteError("line %d: site %r has no ```current/```new pair, no ```delete block, no ```file block, no `staged:` and no `delete file:` line"
                            % (s["line"], s["path"]))
    return sites, proof


def stage_dir_for(note_path, root):
    """S113 NOTEFILES: the note's staging folder, <root>/out/notes/<note file name without its extension>/files."""
    return os.path.join(root, "out", "notes", os.path.splitext(os.path.basename(note_path))[0], "files")


def load_staged(sites, stage_dir):
    """Reads each `staged:` site's file (stage_dir/<its repo path>) into s["staged_data"] (bytes; None when missing) and s["staged_src"]."""
    for s in sites:
        if s.get("staged"):
            p = os.path.normpath(os.path.join(stage_dir, s["path"].replace("\\", "/")))
            s["staged_src"] = p
            try:
                with open(p, "rb") as f:
                    s["staged_data"] = f.read()
            except OSError:
                s["staged_data"] = None


def staged_problem(data):
    """-> why a staged file cannot be copied in, or None."""
    if data is None:
        return "is missing (write it there first: the staging folder mirrors the repo path)"
    if not data.strip():
        return "is empty"
    if b"\x00" in data:
        return "is not text (it holds a NUL byte)"
    try:
        data.decode("utf-8")
    except UnicodeDecodeError as e:
        return "is not UTF-8 text (%s)" % e
    return None


def git_tracked(root, rel):
    """True when git at ROOT has REL in its index or in HEAD (a removed file stays in both until the removal is committed)."""
    try:
        if subprocess.run(["git", "ls-files", "--error-unmatch", "--", rel], cwd=root, capture_output=True).returncode == 0:
            return True
        return subprocess.run(["git", "cat-file", "-e", "HEAD:./" + rel], cwd=root, capture_output=True).returncode == 0
    except OSError:
        return False


def path_problem(rel):
    """S113 NOTEFILES review: -> why a site path is not a plain repo path a note may write, or None. Refused: absolute or with a drive
    (`C:x`), an empty / `.` / `..` part (a trailing slash too), a character a Windows file name cannot hold (also git's pathspec magic `:`
    and its globs `*` `?`), and anything under game_data/, out/ or generated/ (except generated/rexglue.cmake), in any case (Windows
    folds case). Every site kind goes through it, in --check and in land_note.py before anything is created."""
    r = rel.replace("\\", "/")
    if os.path.isabs(r) or r.startswith("/") or re.match(r"^[A-Za-z]:", r):
        return "is not repo-relative"
    parts = r.split("/")
    if any(p in ("", ".", "..") for p in parts):
        return "is not repo-relative (an empty, `.` or `..` part: write the plain repo path, no trailing slash)"
    if any(c in '<>:"|?*' for c in r):
        return "holds a character a Windows file name cannot hold (< > : \" | ? *)"
    if r.lower() != "generated/rexglue.cmake" and parts[0].lower() in ("game_data", "out", "generated"):
        return "lies under game_data/, out/ or generated/ (never written or committed from a note)"
    return None


def read_file(path):
    with open(path, "rb") as f:
        raw = f.read().decode("utf-8", "surrogateescape")
    crlf = "\r\n" in raw
    mixed = crlf and re.search(r"(?<!\r)\n", raw) is not None
    return raw.replace("\r\n", "\n"), ("\r\n" if crlf else "\n"), mixed


def lines_sha1(text, a, b):
    """-> (sha1 hex of lines a..b (1-based, inclusive) of LF text, each followed by LF, number of lines of the text)."""
    rows = text.split("\n")
    if rows and rows[-1] == "":
        rows.pop()
    part = rows[a - 1:b]
    return hashlib.sha1(("\n".join(part) + "\n").encode("utf-8", "surrogateescape")).hexdigest(), len(rows)


def apply_deletes(text, deletes, tag="delete"):
    """-> (new text, [messages], ok). Every range counts on the ORIGINAL text; the hash of each is checked before anything is removed."""
    msgs, ok = [], True
    spans = sorted(deletes)
    for (a1, b1, _h1), (a2, _b2, _h2) in zip(spans, spans[1:]):
        if a2 <= b1:
            return text, ["%s: ERROR: the ranges %d-%d and %d-%d overlap" % (tag, a1, b1, a2, _b2)], False
    for a, b, h in spans:
        got, total = lines_sha1(text, a, b)
        if b > total:
            msgs.append("%s lines %d-%d: HASH MISMATCH: the file has only %d lines" % (tag, a, b, total))
            ok = False
        elif got != h:
            msgs.append("%s lines %d-%d: HASH MISMATCH: the lines of the file hash to %s, the note says %s (the file changed, or the range is wrong)" % (tag, a, b, got, h))
            ok = False
        else:
            msgs.append("%s lines %d-%d: OK (sha1 matches, %d lines removed)" % (tag, a, b, b - a + 1))
    if not ok:
        return text, msgs, False
    rows = text.split("\n")
    tail = rows[-1] == ""
    if tail:
        rows.pop()
    for a, b, _h in reversed(spans):
        del rows[a - 1:b]
    return "\n".join(rows) + ("\n" if tail else ""), msgs, True


def first_diff(a, b):
    k = 0
    while k < len(a) and k < len(b) and a[k] == b[k]:
        k += 1
    return k


def closest(cur, text):
    """A short report for a `current` text that does not occur: the closest file line and the first differing character."""
    flines = text.split("\n")
    fset = set(flines)
    for idx, cl in enumerate(cur.split("\n")):
        if cl not in fset:
            best = difflib.get_close_matches(cl, flines, n=1, cutoff=0.4)
            if best:
                ln = flines.index(best[0]) + 1
                k = first_diff(cl, best[0])
                return ("note line %d of the block differs from file line %d at column %d (note has %r, file has %r)\n        note: %s\n        file: %s"
                        % (idx + 1, ln, k + 1, cl[k:k + 1], best[0][k:k + 1], cl, best[0]))
            return "note line %d of the block (%s) is close to no line of the file" % (idx + 1, cl)
    return "every line of the block exists in the file, but not as these consecutive lines (order, blank lines or a missing line)"


def check_sites(sites, root):
    """-> (results, plans). results: per site (status, [messages]); status OK / APPLIED / FAIL.
    plans: per site ('edit', path, newtext, eol) / ('file', path, text) / None (already applied or failed)."""
    results, plans, seen_new = [], [], set()
    for s in sites:
        rel = s["path"].replace("\\", "/")
        full = os.path.normpath(os.path.join(root, rel))
        msgs, status, plan = [], "OK", None
        why = path_problem(rel)   # S113 NOTEFILES review: replaces a prefix test that let `../<repo name>X/...` and `src/../game_data/...` through
        if why:
            results.append(("FAIL", ["ERROR: path %r %s" % (s["path"], why)]))
            plans.append(None)
            continue
        if rel in seen_new:
            status, msgs = "FAIL", ["ERROR: the path has two site headings: put all its pairs under one heading"]
        elif s["file"] is not None:
            if os.path.exists(full):
                old, _, _ = read_file(full)
                if old == s["file"]:
                    status, msgs = "APPLIED", ["OK (already applied: the file is identical)"]
                else:
                    status, msgs = "FAIL", ["ERROR: the file already exists and differs (a new file must not exist yet)"]
            else:
                msgs = ["OK (new file, %d lines)" % s["file"].count("\n")]
                plan = ("file", full, s["file"])
            if s["file"].count("\n") > FILE_WARN_LINES:  # TWIN:filewarn
                msgs.append("WARN: a ```file block of %d lines (over %d): stage it by path: write it at out\\notes\\<NOTE>\\files\\%s and put the "
                            "line `staged: %s` under the heading instead of the block (py -I tools\\handback\\note_sites.py --template)"
                            % (s["file"].count("\n"), FILE_WARN_LINES, rel.replace("/", "\\"), rel))
        elif s.get("staged"):
            data, src = s.get("staged_data"), s.get("staged_src", "(no staging folder was read)")
            why = staged_problem(data)
            if why:  # TWIN:staged
                status, msgs = "FAIL", ["ERROR: the staged file %s %s" % (src, why)]
            elif os.path.exists(full):
                old = None
                if os.path.isfile(full):
                    with open(full, "rb") as f:
                        old = f.read()
                if old == data:
                    status, msgs = "APPLIED", ["OK (already applied: the file is identical to the staged one)"]
                else:
                    status, msgs = "FAIL", ["ERROR: the file already exists and differs from the staged one (a new file must not exist yet)"]
            else:
                msgs = ["OK (new file, staged: %s, %d bytes)" % (src, len(data))]
                plan = ("copy", full, data)
        elif s.get("remove"):
            tracked = git_tracked(root, rel)
            if os.path.isfile(full):
                if tracked:
                    msgs = ["OK (file removed: git tracks it)"]
                    plan = ("remove", full, None)
                else:
                    status, msgs = "FAIL", ["ERROR: the file exists but git does not track it (only a committed file is the landing's to delete)"]
            elif os.path.exists(full):
                status, msgs = "FAIL", ["ERROR: the path is a folder (`delete file:` removes one file)"]
            elif tracked:
                status, msgs = "APPLIED", ["OK (already applied: the file is gone)"]
            else:
                status, msgs = "FAIL", ["NOT FOUND: the file does not exist (nothing to delete)"]
        elif not os.path.isfile(full):
            status, msgs = "FAIL", ["NOT FOUND: the file does not exist"]
        else:
            text, eol, mixed = read_file(full)
            if mixed:
                status, msgs = "FAIL", ["ERROR: the file has mixed line endings (CRLF and LF); fix it first"]
            else:
                changed, applied = False, 0
                if s["deletes"]:
                    text, dmsgs, dok = apply_deletes(text, s["deletes"])
                    msgs += dmsgs
                    if dok:
                        changed = True
                    else:
                        status = "FAIL"
                for k, (cur, new) in enumerate(s["edits"], 1):
                    if status != "OK":
                        break
                    tag = "edit %d" % k
                    nnew = text.count(new)
                    ncur = text.count(cur)
                    # applied already: the new text is there and the old is gone (or the new text contains the old: an insertion)
                    if nnew >= 1 and (ncur == 0 or cur in new):
                        msgs.append("%s: OK (already applied)" % tag)
                        applied += 1
                        continue
                    count = ncur
                    if count > 1:  # TWIN:ambiguous
                        status = "FAIL"
                        msgs.append("%s: AMBIGUOUS (%d matches): quote more lines in ```current so it occurs once" % (tag, count))
                    elif count == 0:
                        status = "FAIL"
                        msgs.append("%s: NOT FOUND: %s" % (tag, closest(cur, text)))
                    else:
                        msgs.append("%s: OK (1 match)" % tag)
                        text = text.replace(cur, new, 1)
                        changed = True
                if status == "OK":
                    if changed:
                        plan = ("edit", full, text, eol)
                    elif applied == len(s["edits"]):
                        status = "APPLIED"
        seen_new.add(rel)
        results.append((status, msgs))
        plans.append(plan if status == "OK" else None)
    return results, plans


def report(sites, results):
    for s, (status, msgs) in zip(sites, results):
        print("%s  %s" % ("OK  " if status in ("OK", "APPLIED") else "FAIL", s["path"]))
        for m in msgs:
            print("      " + m)
    nedit = sum(len(s["edits"]) + len(s["deletes"]) for s in sites)
    nfile = sum(1 for s in sites if s["file"] is not None or s.get("staged"))
    nrm = sum(1 for s in sites if s.get("remove"))
    ok = all(st in ("OK", "APPLIED") for st, _ in results)
    print("note_sites: %d sites, %d edits, %d new files%s: %s" % (len(sites), nedit, nfile, ", %d removed files" % nrm if nrm else "", "OK" if ok else "FAIL"))
    return ok


def write_text(path, text, eol):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    data = text.replace("\n", eol).encode("utf-8", "surrogateescape")
    with open(path, "wb") as f:
        f.write(data)


def claims_check(text, root=None, table=None):
    """S111 LODGE: validate the note's ```claims block (tools\\handback\\claims.py). -> 0 OK (or no block), 1 problems. Prints one line per problem."""
    import importlib.util
    spec = importlib.util.spec_from_file_location("claims", os.path.join(os.path.dirname(os.path.abspath(__file__)), "claims.py"))
    cl = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(cl)
    try:
        rows = cl.parse_claims(text)
    except cl.ClaimsError as e:
        print("note_sites: claims: ERROR: %s" % e)
        return 1
    if not rows:
        return 0   # no block: silent (lodge_note.py says "no claims block" when it runs)
    try:
        if table:   # selftest: a fixed address table instead of the code index (land_note.py --lodge-resolver-table)
            import json
            with open(table, encoding="utf-8") as f:
                t = json.load(f)
            resolver = cl.TableResolver(t.get("funcs", {}), t.get("data", []), t.get("facts"))
        else:
            resolver = cl.QResolver(root)
    except Exception as e:   # noqa: BLE001 (no code index in this checkout)
        resolver = None
        print("note_sites: claims: no code index (%s: %s)" % (type(e).__name__, e))
    errs = cl.check_rows(rows, resolver)
    for x in errs:
        print("note_sites: claims: ERROR: " + x)
    print("note_sites: claims: %d rows: %s" % (len(rows), "OK" if not errs else "FAIL"))
    return 1 if errs else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description="check / apply the 'Sites the build will touch' section of a note")
    ap.add_argument("--check", metavar="NOTE")
    ap.add_argument("--apply", metavar="NOTE")
    ap.add_argument("--template", action="store_true")
    ap.add_argument("--sha1", nargs=2, metavar=("FILE", "A-B"), help="print the sha1 and the line count the ```delete form needs for lines A-B of FILE")
    ap.add_argument("--root", default=".", help="repo root the site paths are relative to (default: the current folder)")
    ap.add_argument("--stage-dir", default=None, help="the folder staged files are read from (default: ROOT/out/notes/<NOTE>/files)")
    ap.add_argument("--resolver-table", default=None, help=argparse.SUPPRESS)
    a = ap.parse_args(argv)
    if a.template:
        sys.stdout.write(TEMPLATE)
        return 0
    if a.sha1:
        m = re.match(r"^(\d+)-(\d+)$", a.sha1[1])
        if not m or not os.path.isfile(a.sha1[0]):
            print("note_sites: --sha1 FILE A-B (an existing file, 1 <= A <= B)")
            return 1
        text, _eol, _mixed = read_file(a.sha1[0])
        h, total = lines_sha1(text, int(m.group(1)), int(m.group(2)))
        print("lines %s sha1 %s    (the file has %d lines)" % (a.sha1[1], h, total))
        return 0
    note = a.check or a.apply
    if not note or (a.check and a.apply):
        ap.error("give exactly one of --check NOTE, --apply NOTE, --template")
    root = os.path.abspath(a.root)
    try:
        with open(note, "rb") as f:
            note_text = f.read().decode("utf-8", "replace")
        sites = parse_note(note_text)
    except NoSites as e:
        print("note_sites: 0 sites: OK (no sites: %s)" % e.reason)
        if a.apply:
            print("note_sites: nothing to apply, nothing changed")
            return 0
        return claims_check(note_text, root, a.resolver_table)
    except (NoteError, OSError) as e:
        print("note_sites: ERROR: %s" % e)
        print("note_sites: 0 sites, 0 edits, 0 new files: FAIL")
        return 1
    load_staged(sites, os.path.abspath(a.stage_dir) if a.stage_dir else stage_dir_for(note, root))
    results, plans = check_sites(sites, root)
    ok = report(sites, results)
    if a.check:
        crc = claims_check(note_text, root, a.resolver_table)
        return 0 if ok and not crc else 1
    all_ok = ok
    if not all_ok:  # TWIN:refuse
        print("note_sites: apply REFUSED, nothing changed")
        return 1
    done = 0
    for p in plans:
        if p is None:
            continue
        if p[0] == "edit":
            write_text(p[1], p[2], p[3])
        elif p[0] == "copy":
            os.makedirs(os.path.dirname(p[1]), exist_ok=True)
            with open(p[1], "wb") as f:   # byte for byte: the staged file's line endings and encoding are kept
                f.write(p[2])
        elif p[0] == "remove":
            os.remove(p[1])
            print("removed: " + os.path.relpath(p[1], root))
            done += 1
            continue
        else:
            write_text(p[1], p[2], "\n")
        print("changed: " + os.path.relpath(p[1], root))
        done += 1
    if done == 0:
        print("note_sites: already applied, nothing changed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
