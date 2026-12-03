#!/usr/bin/env python3
r"""S113 NOTEFILES selftest: new files staged by path (`staged: PATH`) and whole-file deletions (`delete file: PATH`) in a settle note.

  py -I tools\handback\note_files_selftest.py

Everything happens in scratch git repositories in a temp folder (NOT this repository). Part 1 runs tools\handback\note_sites.py (--check /
--apply) on them; part 2 lands a note with tools\handback\land_note.py (the quick compile stubbed, prove.py real) and reads the commit.
Each arm was first seen to FAIL on the tool before S113 NOTEFILES (the note's proof: the old tools copied beside this file).
Arms: a staged file missing / empty / whose target exists / named under another path; a delete of a file that does not exist / is not tracked;
the apply copies byte-identical (a CRLF and an LF file) and removes; a second apply changes nothing; an old-style note passes unchanged; a
```file block over 80 lines WARNs (not FAIL) and a short one does not; the landing commits the staged file and the removal; a re-land changes nothing.
Last line: `note_files_selftest: OK` or `note_files_selftest: FAIL (n)`. 0 game runs."""
import contextlib
import hashlib
import importlib.util
import io
import os
import shutil
import stat
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "note_sites.py")
FAILS = []

A_H = b"// a.h\nint a = 1;\n"
OLD_H = b"// old.h, to be deleted\n"
LF_NEW = b"// lf.h\nint lf = 1;\n"
CRLF_NEW = b"// crlf.cpp\r\nint crlf = 2;\r\n"


def check(cond, what, detail=""):
    print("%s  %s" % ("ok  " if cond else "FAIL", what))
    if not cond:
        FAILS.append(what)
        if detail:
            print("      " + detail.replace("\n", "\n      ")[:1500])


def git(cwd, *a):
    r = subprocess.run(["git", "-c", "core.autocrlf=false", *a], cwd=cwd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode:
        raise RuntimeError("git %s: %s" % (" ".join(a), r.stderr))
    return r.stdout


def wb(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def rd(path):
    with open(path, "rb") as f:
        return f.read()


def rmtree(p):
    def onerr(fn, path, exc):
        os.chmod(path, stat.S_IWRITE)
        fn(path)
    shutil.rmtree(p, onerror=onerr)


def tree_hash(root):
    h = hashlib.sha256()
    for dp, dn, fn in os.walk(root):
        dn[:] = sorted(x for x in dn if x not in (".git", "docs", "out"))   # the notes and the staging folder are written by the test itself
        h.update(dp[len(root):].encode())
        for n in sorted(fn):
            h.update(n.encode())
            h.update(rd(os.path.join(dp, n)))
    return h.hexdigest()


def make_repo(root):
    os.makedirs(root)
    git(root, "init", "-q", "-b", "main")
    git(root, "config", "user.email", "t@example.invalid")
    git(root, "config", "user.name", "t")
    git(root, "config", "core.autocrlf", "false")
    wb(os.path.join(root, ".gitignore"), b"out/\n")
    wb(os.path.join(root, "src", "a.h"), A_H)
    wb(os.path.join(root, "src", "old.h"), OLD_H)
    git(root, "add", "-A")
    git(root, "commit", "-q", "-m", "base")
    wb(os.path.join(root, "src", "untracked.h"), b"// not added\n")


def note(*sites, proof=None):
    t = "# Notefiles fixture\n\nprose\n\n## Sites the build will touch\n\n" + "\n".join(sites)
    if proof:
        t += "\n```proof\n%s\n```\n" % proof
    return t + "\n## What else\n\nprose\n"


def edit(n, path, cur, new):
    return "### Site %d: %s\n```current\n%s\n```\n```new\n%s\n```\n" % (n, path, cur, new)


def staged(n, path, named=None):
    return "### Site %d: %s\nstaged: %s\n" % (n, path, named or path)


def remove(n, path):
    return "### Site %d: %s\ndelete file: %s\n" % (n, path, path)


def fileblock(n, path, nlines):
    return "### Site %d: %s\n```file\n%s\n```\n" % (n, path, "\n".join("// line %d" % k for k in range(nlines)))


def part1(tmp):
    def go(root, mode, text, nm="NFIX", stage=True):
        np = os.path.join(root, "docs", nm + ".md")
        wb(np, text.encode("utf-8"))
        cmd = [sys.executable, "-I", TOOL, mode, np, "--root", root]
        p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
        return p.returncode, p.stdout + p.stderr

    def stage(root, rel, data, nm="NFIX"):
        wb(os.path.join(root, "out", "notes", nm, "files", rel), data)

    # 1 a good mixed note: an edit, two staged files (LF and CRLF) in new folders, a deletion; the staging folder is the default one
    r = os.path.join(tmp, "good")
    make_repo(r)
    stage(r, "src/new/deep/lf.h", LF_NEW)
    stage(r, "src/new/crlf.cpp", CRLF_NEW)
    good = note(edit(1, "src/a.h", "int a = 1;", "int a = 2;"), staged(2, "src/new/deep/lf.h"), staged(3, "src/new/crlf.cpp"), remove(4, "src/old.h"))
    rc, out = go(r, "--check", good)
    check(rc == 0 and out.splitlines()[-1] == "note_sites: 4 sites, 1 edits, 2 new files, 1 removed files: OK", "good: --check OK with the counts", out)
    check(not os.path.exists(os.path.join(r, "src", "new")) and os.path.exists(os.path.join(r, "src", "old.h")), "good: --check changed nothing")
    rc, out = go(r, "--apply", good)
    check(rc == 0 and "removed: " in out, "good: --apply exit 0 and names the removal", out)
    check(os.path.isfile(os.path.join(r, "src/new/deep/lf.h")) and rd(os.path.join(r, "src/new/deep/lf.h")) == LF_NEW, "apply: the LF staged file is copied byte-identical")
    check(os.path.isfile(os.path.join(r, "src/new/crlf.cpp")) and rd(os.path.join(r, "src/new/crlf.cpp")) == CRLF_NEW, "apply: the CRLF staged file is copied byte-identical (CRLF kept)")
    check(not os.path.exists(os.path.join(r, "src", "old.h")), "apply: the deleted file is gone")
    check(rd(os.path.join(r, "src", "a.h")) == b"// a.h\nint a = 2;\n", "apply: the edit pair still applies")
    h = tree_hash(r)
    rc, out = go(r, "--apply", good)
    check(rc == 0 and "already applied" in out and "changed:" not in out and "removed:" not in out and tree_hash(r) == h, "second apply changes nothing", out)
    rc, out = go(r, "--check", good)
    check(rc == 0 and out.count("already applied") >= 3, "check after apply: every site already applied", out)
    # an explicit --stage-dir is honoured
    sd = os.path.join(tmp, "elsewhere")
    wb(os.path.join(sd, "src", "x.h"), LF_NEW)
    np = os.path.join(r, "docs", "OTHER.md")
    wb(np, note(staged(1, "src/x.h")).encode())
    p = subprocess.run([sys.executable, "-I", TOOL, "--check", np, "--root", r, "--stage-dir", sd], capture_output=True, text=True)
    check(p.returncode == 0, "--stage-dir: the staged file is read from the given folder", p.stdout)

    # 2 the refusals: nothing changes on --apply
    r = os.path.join(tmp, "bad")
    make_repo(r)
    stage(r, "src/a.h", b"// another a.h\n")
    stage(r, "src/empty.h", b"  \n")
    stage(r, "src/nul.h", b"x\x00y\n")
    h = tree_hash(r)
    rc, out = go(r, "--check", note(staged(1, "src/missing.h")))
    check(rc == 1 and "is missing" in out, "staged file missing: FAIL", out)
    rc, out = go(r, "--apply", note(staged(1, "src/missing.h"), remove(2, "src/old.h")))
    check(rc == 1 and "REFUSED" in out and tree_hash(r) == h, "staged file missing: --apply refused, nothing changed (not even the deletion)", out)
    rc, out = go(r, "--check", note(staged(1, "src/a.h")))
    check(rc == 1 and "already exists and differs" in out, "staged target already exists: FAIL", out)
    rc, out = go(r, "--check", note(staged(1, "src/empty.h")))
    check(rc == 1 and "is empty" in out, "staged file empty: FAIL", out)
    rc, out = go(r, "--check", note(staged(1, "src/nul.h")))
    check(rc == 1 and "NUL" in out, "staged file not text: FAIL", out)
    rc, out = go(r, "--check", note(staged(1, "src/new.h", named="src/other.h")))
    check(rc == 1 and "must be the same" in out, "staged line naming another path than its heading: FAIL", out)
    rc, out = go(r, "--check", note("### Site 1: src/n.h\nstaged: src/n.h\n```file\nx\n```\n"))
    check(rc == 1 and "stands alone" in out, "a staged line with a block under it: FAIL", out)
    rc, out = go(r, "--check", note(remove(1, "src/nope.h")))
    check(rc == 1 and "NOT FOUND" in out, "delete of a file that does not exist: FAIL", out)
    rc, out = go(r, "--check", note(remove(1, "src/untracked.h")))
    check(rc == 1 and "does not track" in out, "delete of an untracked file: FAIL", out)
    # 2b path safety (S113 NOTEFILES review): a path that is not a plain repo path (`..`, a drive, a trailing slash, a sibling folder whose
    #    name starts with the repo's: the old prefix test let it through) or lies under game_data/, out/, generated/ (any case) is refused
    #    by --check and never written by --apply
    for bp in ("src/../game_data/x.h", "game_data/x.h", "Out/x.h", "generated/x.h", "C:x.h", "../%s_sib/x.h" % os.path.basename(r), "src/new/"):
        wb(os.path.normpath(os.path.join(r, "out", "notes", "NFIX", "files", bp)), b"// staged\n")
        rc, out = go(r, "--apply", note(staged(1, bp)))
        check(rc == 1 and "ERROR: path" in out and not os.path.exists(os.path.normpath(os.path.join(r, bp))),
              "staged path %r: refused, nothing written" % bp, out)
    rc, out = go(r, "--apply", note(remove(1, "src/../src/old.h")))
    check(rc == 1 and "ERROR: path" in out and os.path.isfile(os.path.join(r, "src", "old.h")), "delete file: with a `..` path: refused, nothing removed", out)
    check(tree_hash(r) == h, "the refusals changed nothing")

    # 3 an old-style note (pairs + a short ```file block) passes exactly as before; a long ```file block WARNs and still passes
    r = os.path.join(tmp, "old")
    make_repo(r)
    rc, out = go(r, "--check", note(edit(1, "src/a.h", "int a = 1;", "int a = 3;"), fileblock(2, "src/short.h", 10)))
    check(rc == 0 and out.splitlines()[-1] == "note_sites: 2 sites, 1 edits, 1 new files: OK", "old-style note: unchanged last line, exit 0", out)
    check("WARN" not in out, "a short ```file block: no WARN", out)
    rc, out = go(r, "--check", note(fileblock(1, "src/long.h", 120)))
    check(rc == 0 and "WARN" in out and "stage it by path" in out and "out\\notes\\<NOTE>\\files\\src\\long.h" in out and "staged: src/long.h" in out,
          "a ```file block over 80 lines: WARN naming the staging path and the staged: line, exit 0", out)
    p = subprocess.run([sys.executable, "-I", TOOL, "--template"], capture_output=True, text=True)
    check("staged: " in p.stdout and "delete file: " in p.stdout and "80 lines" in p.stdout, "--template shows staged:, delete file: and the 80-line WARN")


def part2(tmp):
    spec = importlib.util.spec_from_file_location("land_note", os.path.join(HERE, "land_note.py"))
    ln = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(ln)
    repo = os.path.join(tmp, "landrepo")
    make_repo(repo)
    os.remove(os.path.join(repo, "src", "untracked.h"))
    stub = os.path.join(tmp, "compile_stub.py")
    wb(stub, b"import sys\nsys.exit(0)\n")
    nm = "NLAND"
    wb(os.path.join(repo, "out", "notes", nm, "files", "tools", "new_crlf.txt"), CRLF_NEW)
    wb(os.path.join(repo, "out", "notes", nm, "files", "tools", "deep", "new_lf.txt"), LF_NEW)
    text = note(edit(1, "src/a.h", "int a = 1;", "int a = 5;"), staged(2, "tools/new_crlf.txt"), staged(3, "tools/deep/new_lf.txt"), remove(4, "src/old.h"),
                proof='py -I -c "import sys; sys.exit(0)"')
    np = os.path.join(repo, "docs", nm + ".md")
    wb(np, text.encode())
    head0 = git(repo, "rev-parse", "HEAD").strip()
    status0 = git(repo, "status", "--porcelain")

    def land(args):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = ln.main(args + ["--repo", repo, "--compile-cmd", stub, "--wait-proof"])   # S112 lever 7: no detached proof holding the temp repo
        return rc, buf.getvalue()
    rc, out = land([np, "--branch", "s-files"])
    check(rc == 0, "landing: exit 0", out)
    names = set(git(repo, "show", "--name-only", "--format=", "s-files").split())
    check(names == {"src/a.h", "src/old.h", "tools/new_crlf.txt", "tools/deep/new_lf.txt", "docs/NLAND.md"},
          "landing: the commit holds the edit, both staged files, the removal and the note", str(sorted(names)))
    check(git(repo, "ls-tree", "--name-only", "s-files", "--", "src/old.h").strip() == "", "landing: src/old.h is removed in the commit")
    check(git(repo, "show", "s-files:tools/new_crlf.txt").encode() == CRLF_NEW.replace(b"\r\n", b"\n") or
          subprocess.run(["git", "-c", "core.autocrlf=false", "cat-file", "blob", "s-files:tools/new_crlf.txt"], cwd=repo, capture_output=True).stdout == CRLF_NEW,
          "landing: the staged CRLF file is committed")
    wt = os.path.join(repo, "out", "wt", "land_s-files")
    check(rd(os.path.join(wt, "tools", "new_crlf.txt")) == CRLF_NEW and rd(os.path.join(wt, "tools", "deep", "new_lf.txt")) == LF_NEW,
          "landing: the worktree copies are byte-identical (CRLF and LF)")
    check(git(wt, "status", "--porcelain").strip() == "", "landing: the worktree is clean after the commit")
    check("applied: 4 sites (1 edits, 2 new files, 1 removed files)" in out, "landing: the final block counts the staged files and the removal", out)
    check(git(repo, "rev-parse", "HEAD").strip() == head0 and git(repo, "status", "--porcelain") == status0 and os.path.isfile(os.path.join(repo, "src", "old.h")),
          "landing: the main checkout is untouched (HEAD, status, the deleted file still there)")
    rc, out = land([np, "--branch", "s-files", "--amend"])
    check(rc == 0 and git(repo, "rev-list", "--count", "main..s-files").strip() == "1", "re-land (--amend): exit 0 and no further commit (nothing changed)", out)
    # a staged file with copied-game-shaped text is refused by the copy lint (made-up listing lines, NOT game text)
    fake = "\n".join("0x82%06X: lwz r3,%d(r4)" % (0x1000 + 4 * k, 4 * k) for k in range(8)) + "\n"
    wb(os.path.join(repo, "out", "notes", "NCOPY", "files", "tools", "listing.txt"), fake.encode())
    npc = os.path.join(repo, "docs", "NCOPY.md")
    wb(npc, note(staged(1, "tools/listing.txt"), proof='py -I -c "import sys; sys.exit(0)"').encode())
    rc, out = land([npc, "--branch", "s-copy", "--no-copy-index"])
    check(rc == 8 and "staged file" in out, "landing: a staged file holding a pasted listing is refused (exit 8, the staged file named)", out)
    # note_copy's own command line reads the note's staging folder too (S113 NOTEFILES review: it scanned the note's blocks only)
    p = subprocess.run([sys.executable, "-I", os.path.join(HERE, "note_copy.py"), npc, "--no-index"], capture_output=True, text=True, encoding="utf-8", errors="replace")
    check(p.returncode == 1 and "staged file" in p.stdout, "note_copy.py NOTE: the staged file holding a pasted listing is named (exit 1)", p.stdout + p.stderr)
    # a staged path that leaves its folder through `..` into game_data/ is refused before anything is created (no branch, no worktree)
    wb(os.path.join(repo, "out", "notes", "NGD", "files", "game_data", "x.h"), b"// staged\n")
    npg = os.path.join(repo, "docs", "NGD.md")
    wb(npg, note(staged(1, "src/../game_data/x.h"), proof='py -I -c "import sys; sys.exit(0)"').encode())
    rc, out = land([npg, "--branch", "s-gd"])
    check(rc == 4 and subprocess.run(["git", "rev-parse", "-q", "--verify", "refs/heads/s-gd"], cwd=repo, capture_output=True).returncode != 0
          and not os.path.isdir(os.path.join(repo, "out", "wt", "land_s-gd")), "landing: a `src/../game_data/` staged path: exit 4, no branch, no worktree", out)


def main():
    tmp = tempfile.mkdtemp(prefix="note_files_st_")
    try:
        part1(tmp)
        part2(tmp)
    except Exception as e:   # noqa: BLE001 (an old tool raises; that is a failing arm, not a crash of the test)
        check(False, "the selftest ran to its end (%s: %s)" % (type(e).__name__, e))
    finally:
        try:
            rmtree(tmp)
        except OSError as e:
            print("(could not remove %s: %s)" % (tmp, e))
    print("note_files_selftest: %s" % ("OK" if not FAILS else "FAIL (%d)" % len(FAILS)))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
