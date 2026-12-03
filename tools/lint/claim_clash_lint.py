#!/usr/bin/env python3
r"""S111 CLAIMCLASH: two lodged claims that deny each other (db\claims\*.json, any notes).

    py -I tools\lint\claim_clash_lint.py [--root DIR] [--base REF] [--all] [--no-flow] [--no-roads | --roads FILE]

Why: CAALOGO_ALL read the first of two stores to one field in sub_822B2E98 and lodged "the stage-list copy"; DESKROAD read the later store (an
overwrite) and lodged the opposite. Both stayed in db\claims side by side; `q look` showed both and nothing said "which store runs last?".

Two passes over the claims of DIFFERENT notes (a text heuristic: it finds candidates for a reader, it does not decide):
  SAME FUNCTION  both rows name one function (`function`, else the address) and share a KEY (a `+OFFSET` written in the claim text, a category
                 number, or an identifier with an underscore: ji_top). They clash when one claim REPLACES what the other asserts (>= 3 content
                 words inside the window after replacing / replaced / overwrites / instead of / rather than are asserted words of the other claim
                 and are not replaced there too), or DENIES it (a shared key sits inside the window after not / no / never / none / without ... and
                 >= 2 content words of that window are asserted words of the other claim, not denied there within a wider window; FAIL only when
                 the asserting claim has no negation of its own, else WARN: "names no X" against "no record names it" is for a reader), or one
                 says "only" where the other says "also / both" (WARN). NOT caught (no FAIL, no WARN; the selftest pins it): a denial that names no key
                 ("is never called" against "is called from two functions") and "the only caller is A" against a list "A and B". When the claims
                 name an offset and are about a store, the flow index
                 (tools\q\qflow_db.py, the W rows of the function) lists every store to that field in address order and the line asks "which store
                 runs last?": the last store is what the game keeps, an earlier one is a default that gets overwritten.
  ACROSS         two functions: >= 4 shared RARE words (in <= 60 claims) and >= 3 rare words one denies (not, no, none, never, without, ...) and
                 the other asserts. WARN only (never FAIL).
  ROAD           two claims about functions of DISJOINT roads (tools\q\qroads.py, the table tools\q\roads.toml) that say the same two-word subject phrase
                 ("live paint"), when they do not both name their road: a possible road mix-up. WARN only (tools\lint\claim_clash_roads.py).
Two structural passes, no list of exceptions:
  ARMS           two claims that carry ONE condition with opposite polarity are its two arms, not a contradiction: one claim's negated condition
                 ("with no X", "without X", "when no / not X", "if no / not X", "unless X") and the other's plain condition ("with / when / if /
                 whose X") share >= 2 content words. "only when / only if / only while / only once" is the condition's GUARD, not an exclusivity
                 claim: it never counts as "only". A negation inside a when / if / while clause whose sentence names the other arm with
                 else / otherwise ("Y when c is not X, else Z") is that condition, not a denial: it opens no denial window (S114 CLASHLINT:
                 MODES2 vs CELLAUDIT on sub_8288FAF8 said one thing in two phrasings). Without the else / otherwise arm it still denies.
  SUPERSEDES     one form, the one the readers strike (tools\q\qclaimview.py live, tools\q\qfactcard.py _live, tools\handback\rev_mark.py): the
                 NEWER claim's row carries `supersedes=NOTE [+0xOFF]` in its note's ```claims block (tools\handback\claims.py; lodge_note.py writes
                 the `supersedes` field). A pair passes when one row's `supersedes` names the other row's note and both are about one function
                 (what the readers strike). A `supersedes` that strikes nothing FAILS: its note has no lodged claim, or none about the row's
                 function (a typo, or a correction lodged on the wrong function).
Mark [C] on either side of a same-function replace / deny clash = FAIL (exit 1), otherwise WARN (exit 0).
--base REF: only pairs where one claim sits in a claims file the diff REF -> tree changed (check.py's row; gate: db\claims); a diff that changes
this lint itself checks every pair. --all (also the default): every pair. --no-flow: skip the flow index (selftest). Stdlib only; 0 game runs."""
import argparse
import glob
import itertools
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
SELF = "tools/lint/claim_clash_lint.py"

STOP = set("""a an the of to in on at by for from with as is are was were be been it its this that these those and or but so than then which who whom
what when where how also both each every all any some such into onto over under up down out off one two per via only not no none never nor
without instead rather there their they them his her has have had does do did can may might must will would should could too very just more most""".split())
NEG_CUES = re.compile(r"\b(not|none|never|no|neither|nor|without|cannot|replacing|replaced|replaces|instead of|rather than|unlike)\b", re.I)
OVER_CUES = re.compile(r"\b(replacing|replaced|replaces|overwrit\w*|instead of|rather than)\b", re.I)
NEG_COND = re.compile(r"\b(?:with\s+no|without|when\s+(?:no|not)|if\s+(?:no|not)|unless)\b", re.I)
POS_COND = re.compile(r"\b(?:with|when|if|whose)\b(?!\s+(?:no|not)\b)", re.I)
ONLY = re.compile(r"\bonly\b(?!\s+(?:when|if|while|once)\b)", re.I)
NEG_WORD = re.compile(r"(?:not|none|never|no|neither|nor|without|cannot)$", re.I)   # the plain negations (arm_negation); not replacing / instead of
COND_OPEN = re.compile(r"\b(?:when|whenever|if|while)\b", re.I)
OTHER_ARM = re.compile(r"\b(?:else|otherwise)\b", re.I)
OFFSET = re.compile(r"\+\s?(0x[0-9A-Fa-f]+|\d{2,})\b")
CATEGORY = re.compile(r"\bcategor(?:y|ies)\s+(\d+)(?:\s*(?:and|/|,)\s*(\d+))?", re.I)
IDENT = re.compile(r"\b[a-z][a-z0-9]*_[a-z0-9_]+\b")
WORD = re.compile(r"[a-z][a-z0-9_']*|\d+", re.I)
STOREISH = re.compile(r"\b(stor\w*|writ\w*|overwrit\w*|sets?|puts?|paints?|replac\w*)\b", re.I)
RARE_DF, X_SHARED, X_DENIED, OVER_WORDS, DENY_WORDS, ARM_WORDS = 60, 4, 3, 3, 2, 2
WIN, WIDE = 6, 12   # the denial window (tokens) that makes a hit, and the wider one that clears it (the other claim denies the same thing a little further on)


def stem(w):
    w = w.lower().replace("'s", "").replace("'", "")
    if w.endswith("ies") and len(w) > 4:
        return w[:-3] + "y"
    if w.endswith("s") and len(w) > 3 and not w.endswith("ss"):
        return w[:-1]
    return w


def content(text_words):
    return {w for w in text_words if w not in STOP and len(w) > 2 and not w.isdigit()}


def words_of(text):
    return [stem(w) for w in WORD.findall(text)]


def phrases(text):
    """the content-word stems of each clause (cut at , ; : . ( )): what the ROAD pass (claim_clash_roads.py) takes adjacent pairs of"""
    return [[w for w in words_of(cl) if w not in STOP and len(w) > 2 and not w.isdigit()] for cl in re.split(r"[,;:.()]", text)]


def roads_loader(path, off):
    """-> roads_of(function text) -> frozenset of road names, or None (no road data: the ROAD pass is skipped, and the line says so).
    path: a json {"0xADDR": [road, ..]} (selftest); else the real roads (tools\\q\\qroads.py: roads.toml + coverage + the index's call graph)"""
    if off:
        return None
    if path:
        with open(path, encoding="utf-8") as f:
            d = {k.lower(): frozenset(v) for k, v in json.load(f).items()}
        return lambda fn: d.get(str(fn).lower(), frozenset())
    qdir = os.path.join(REPO, "tools", "q")
    if qdir not in sys.path:
        sys.path.insert(0, qdir)
    try:
        import qroads
        r = qroads.real()
    except Exception:
        return None
    if r is None:
        return None

    def of(fn):
        try:
            return r.names(int(str(fn), 16), static_only=True)      # the roads an entry reaches it on: coverage only says where it was SEEN
        except ValueError:
            return frozenset()
    return of


def window_words(text, cues, n=5, drop=None):
    """The content words in the window after each cue (up to n tokens, cut at , ; : . ( )); a cue for which drop(text, match) is True opens none."""
    out = set()
    for m in cues.finditer(text):
        if drop and drop(text, m):
            continue
        tail = re.split(r"[,;:.()]", text[m.end():], 1)[0]
        out |= content(words_of(tail)[:n])
    return out


def window_keys(text, cues, n, drop=None):
    """The KEYS (keys_of) written inside the window after each cue (up to n tokens, cut at , ; : . ( )); a cue for which drop(text, match) is True opens none."""
    out = set()
    for m in cues.finditer(text):
        if drop and drop(text, m):
            continue
        tail = re.split(r"[,;:.()]", text[m.end():], 1)[0]
        w = re.match(r"(?:\W*[\w']+){1,%d}" % n, tail)
        out |= keys_of(w.group(0)) if w else set()
    return out


def note_stem(p):
    return os.path.splitext(os.path.basename(str(p or "").replace("\\", "/")))[0]


def keys_of(text):
    ks = set()
    for m in OFFSET.finditer(text):
        ks.add("off:%d" % int(m.group(1), 0))
    for m in CATEGORY.finditer(text):
        for g in m.groups():
            if g:
                ks.add("cat:" + g)
    for m in IDENT.finditer(text.lower()):
        if not m.group(0).startswith("sub_"):
            ks.add("id:" + m.group(0))
    return ks


def arm_negation(text, m):
    """S114 CLASHLINT: True when the negation cue m is the condition of a two-arm statement, not a denial: a plain negation (not / no / never ..)
    in a clause opened by when / whenever / if / while ("when c is not X"), in a sentence that names the other arm with else / otherwise
    (", else Z"). Such a claim asserts both arms: "Y when c is not X, else Z" and "Z when c is X, Y otherwise" say one thing. A conditional
    negation with no else / otherwise arm still denies ("shows Z when c is not X" against "Z when c is X")."""
    if not NEG_WORD.match(m.group(0)):
        return False
    head = re.split(r"[,;:()]|\.(?:\s|$)", text[:m.start()])[-1]
    tail = re.split(r";|\.(?:\s|$)", text[m.end():], 1)[0]
    return bool(COND_OPEN.search(head)) and bool(OTHER_ARM.search(tail))


def profile(t):
    """the text-derived facts of one claim's words (what `denies` / `clashes` read): the one definition, load_claims and reading_denied both use it.
    A negation that is one arm of a stated two-arm condition (arm_negation) opens no denial window and does not make the claim one that negates."""
    d = arm_negation
    return {"words": content(words_of(t)), "den": window_words(t, NEG_CUES, drop=d), "over": window_words(t, OVER_CUES),
            "den_keys": window_keys(t, NEG_CUES, WIN, d), "den_wide": window_words(t, NEG_CUES, WIDE, d), "den_keys_wide": window_keys(t, NEG_CUES, WIDE, d),
            "negates": any(not d(t, m) for m in NEG_CUES.finditer(t)), "ncond": window_words(t, NEG_COND), "pcond": window_words(t, POS_COND), "keys": keys_of(t),
            "only": bool(ONLY.search(t)), "also": bool(re.search(r"\b(also|both)\b", t, re.I))}


def reading_denied(claim_text, reading_text):
    """S111 GAPCLOSE: the words of a stored READING that a claim's denial windows deny (>= DENY_WORDS content words, not denied by the reading itself
    within the wider window), else an empty set. The `denies` test on the same profiles, without its shared-key step: a reading is prose that
    names no offsets, so no key could be shared; the window words and DENY_WORDS threshold are `denies`'s own."""
    a, b = profile(claim_text), profile(reading_text)
    dw = (a["den"] & b["words"]) - b["den_wide"]
    return dw if len(dw) >= DENY_WORDS else set()


def load_claims(root):
    out = []
    for p in sorted(glob.glob(os.path.join(root, "db", "claims", "*.json"))):
        try:
            with open(p, encoding="utf-8") as f:
                rows = json.load(f)
        except (OSError, ValueError):
            continue
        if not isinstance(rows, list):
            continue
        rel = "db/claims/" + os.path.basename(p)
        for i, r in enumerate(rows):
            if not isinstance(r, dict) or not r.get("claim"):
                continue
            t = r["claim"]
            sup = str(r.get("supersedes") or "").split()
            out.append({"file": rel, "row": i, "note": r.get("note", rel), "mark": r.get("mark", "?"), "claim": t,
                        "fn": r.get("function") or r.get("address"), "addr": r.get("address"),
                        **profile(t), "sup": note_stem(sup[0]) if sup else "", "sup_text": " ".join(sup)})
    return out


def arms(a, b):
    """True when a and b carry one condition with opposite polarity (the two arms of it)."""
    return len(a["ncond"] & b["pcond"]) >= ARM_WORDS or len(b["ncond"] & a["pcond"]) >= ARM_WORDS


def superseded(a, b):
    """the readers' rule (tools\\q\\qclaimview.py live, tools\\q\\qfactcard.py _live): one row's `supersedes` names the other row's note and both are
    about one function. Across functions nothing is struck, so nothing passes here either: the reader still shows both."""
    return any(s["sup"] and s["sup"] == note_stem(o["note"]) and s["fn"] == o["fn"] for s, o in ((a, b), (b, a)))


def dangling(claims):
    """-> [(row, why)]: a `supersedes` that strikes nothing in the readers: its note has no lodged claim, or none about this row's function."""
    about = {}
    for c in claims:
        about.setdefault(note_stem(c["note"]), set()).add(c["fn"])
    out = []
    for c in claims:
        if not c["sup"]:
            continue
        if c["sup"] not in about:
            out.append((c, "supersedes %r: no lodged claim of a note %s" % (c["sup_text"], c["sup"])))
        elif c["fn"] not in about[c["sup"]]:
            out.append((c, "supersedes %r: %s has no claim about %s, so the readers strike nothing" % (c["sup_text"], c["sup"], c["fn"])))
    return out


def denies(a, b):
    """-> (the words of b that a denies, FAIL?): a key b writes sits inside a's denial window and >= DENY_WORDS content words of that window are
    asserted by b (neither denied by b within its wider window). FAIL only when b carries no negation of its own: when it does ("names no X" against
    "no record names it"), the text cannot tell what b denies, so a reader decides (WARN)."""
    dk = (a["den_keys"] & b["keys"]) - b["den_keys_wide"]
    if not dk:
        return set(), False
    dw = (a["den"] & b["words"]) - b["den_wide"]
    return (dw, not b["negates"]) if len(dw) >= DENY_WORDS else (set(), False)


def clashes(claims, only_files=None):
    """-> [(same_function?, a, b, why words, shared keys)]; same_function None = a WARN-only hint"""
    df = {}
    for c in claims:
        for w in c["words"]:
            df[w] = df.get(w, 0) + 1
    out = []
    by_fn = {}
    for c in claims:
        by_fn.setdefault(c["fn"], []).append(c)

    def skip(a, b):
        if note_stem(a["note"]) == note_stem(b["note"]) or superseded(a, b) or arms(a, b):
            return True
        return only_files is not None and a["file"] not in only_files and b["file"] not in only_files

    for fn, cs in by_fn.items():
        for a, b in itertools.combinations(cs, 2):
            if skip(a, b):
                continue
            keys = a["keys"] & b["keys"]
            if not keys:
                continue
            cw = ((a["over"] & b["words"]) - b["over"]) | ((b["over"] & a["words"]) - a["over"])
            (dab, fab), (dba, fba) = denies(a, b), denies(b, a)
            oa = ((a["only"] and b["also"]) or (b["only"] and a["also"])) and len(a["words"] & b["words"]) >= 4
            if len(cw) >= OVER_WORDS:
                out.append((True, a, b, sorted(cw), sorted(keys)))
            elif dab or dba:
                out.append(("deny" if fab or fba else "deny?", a, b, sorted(dab | dba), sorted(keys)))
            elif oa:
                out.append((None, a, b, ["only / also"], sorted(keys)))
    inv = {}
    for i, c in enumerate(claims):
        for w in c["words"]:
            if df[w] <= RARE_DF:
                inv.setdefault(w, []).append(i)
    cnt = {}
    for ids in inv.values():
        for i, j in itertools.combinations(ids, 2):
            cnt[(i, j)] = cnt.get((i, j), 0) + 1
    for (i, j), n in cnt.items():
        a, b = claims[i], claims[j]
        if n < X_SHARED or a["fn"] == b["fn"] or skip(a, b):
            continue
        cw = {w for w in ((a["den"] & b["words"]) - b["den"]) | ((b["den"] & a["words"]) - a["den"]) if df.get(w, 0) <= RARE_DF}
        if len(cw) >= X_DENIED:
            out.append((False, a, b, sorted(cw), []))
    return out


def stores_of(fn_addr, offs):
    """-> {offset: [store site addresses in address order]} from the flow index's W rows of the function, or None (index unavailable)"""
    qdir = os.path.join(REPO, "tools", "q")
    if qdir not in sys.path:
        sys.path.insert(0, qdir)
    try:
        import qflow_db
        c = qflow_db.open_db(wait=False)
        if c is None:
            return None
        res = {}
        for site, kind, atom, delta, x1, x2, x3 in qflow_db.rows_of(c, int(fn_addr, 16)):
            if kind == "W" and delta in offs:
                res.setdefault(delta, []).append(site)
        c.close()
        return {k: sorted(set(v)) for k, v in res.items()}
    except Exception:
        return None


_flow_cache = {}


def describe(same, a, b, why, use_flow):
    def mk(c):
        return "[%s %s %s]" % (c["mark"], note_stem(c["note"]), c["addr"])
    verb = {False: "denies", None: "differ on only / also", "deny": "denies", "deny?": "may deny (both claims negate: read them)"}.get(same, "replaces")
    line = "claim clash%s %s vs %s: one %s what the other asserts (%s)" % (" (across functions)" if same is False else "", mk(a), mk(b), verb, ", ".join(why[:6]))
    extra = []
    offs = {int(k[4:]) for k in set(a["keys"]) | set(b["keys"]) if k.startswith("off:")}
    if same is not False and offs and use_flow and (STOREISH.search(a["claim"]) or STOREISH.search(b["claim"])):
        key = (a["fn"], tuple(sorted(offs)))
        if key not in _flow_cache:
            _flow_cache[key] = stores_of(a["fn"], offs)
        st = _flow_cache[key]
        if st is None:
            extra.append("stores to the field: flow index not available here (py -I tools\\q\\qflow_db.py build); which store runs last?")
        else:
            multi = ["+%d: %s" % (o, ", ".join("0x%08X" % s for s in v)) for o, v in sorted(st.items()) if len(v) > 1]
            if multi:
                extra.append("stores to the field in %s, address order: %s: which store runs last?" % (a["fn"], "; ".join(multi)))
    extra.append("a: \"%s\"" % a["claim"][:170])
    extra.append("b: \"%s\"" % b["claim"][:170])
    extra.append("fix: the newer claim is right: on its row in its note's ```claims block add the column `| supersedes=docs/research/sNNN/OLDNOTE.md` and lodge "
                 "that note again (tools\\handback\\lodge_note.py); two arms of one condition: write the condition into both claims")
    return line, extra


def changed_files(root, base):
    r = subprocess.run(["git", "-C", root, "diff", "--name-only", "--no-renames", base, "--", "db/claims", SELF], capture_output=True)
    names = set(r.stdout.decode("utf-8", "replace").split())
    r = subprocess.run(["git", "-C", root, "ls-files", "--others", "--exclude-standard", "--", "db/claims"], capture_output=True)
    return {n.replace("\\", "/") for n in names | set(r.stdout.decode("utf-8", "replace").split())}


def lint(root, base=None, use_flow=True, roads_of=None):
    only = changed_files(root, base) if base else None
    if only is not None and SELF in only:   # the lint itself changed: every pair
        only = None
    claims = load_claims(root)
    fails, warns = [], []
    for c, why in dangling(claims):
        if only is None or c["file"] in only:
            fails.append(("claim %s [%s %s]: %s" % (c["file"], c["mark"], c["addr"], why),
                          ["fix: name the older note's path as its claims rows carry it (`note`), on a row about the same function as the claim it corrects"]))
    for same, a, b, why, keys in clashes(claims, only):
        line, extra = describe(same, a, b, why, use_flow)
        (fails if same in (True, "deny") and (a["mark"] == "C" or b["mark"] == "C") else warns).append((line, extra))
    if roads_of is not None:   # S111 ROADTAG: the ROAD pass (WARN only; tools\lint\claim_clash_roads.py)
        sys.path.insert(0, HERE)
        import claim_clash_roads as roadpass

        def skip(a, b):
            return (note_stem(a["note"]) == note_stem(b["note"]) or superseded(a, b) or arms(a, b)
                    or (only is not None and a["file"] not in only and b["file"] not in only))
        for a, b, shared, ra, rb in roadpass.road_clashes(claims, roads_of, skip, phrases, note_stem):
            warns.append(roadpass.describe(a, b, shared, ra, rb, lambda c: "[%s %s %s]" % (c["mark"], note_stem(c["note"]), c["addr"])))
    return len(claims), fails, warns


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--root", default=".")
    ap.add_argument("--base", default=None)
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--no-flow", action="store_true")
    ap.add_argument("--no-roads", action="store_true", help="skip the ROAD pass")
    ap.add_argument("--roads", default=None, help="a json {\"0xADDR\": [road, ..]} instead of the real roads (selftest)")
    a = ap.parse_args(argv)
    root = os.path.abspath(a.root)
    base = None if a.all else a.base
    roads_of = roads_loader(a.roads, a.no_roads)
    if roads_of is None and not a.no_roads:
        print("claim_clash: ROAD pass skipped (no road data: the index / tools\\q\\roads.toml is not readable here)")
    n, fails, warns = lint(root, base, not a.no_flow, roads_of)
    for tag, rows in (("FAIL", fails), ("WARN", warns)):
        for line, extra in rows:
            print("%s %s" % (tag, line))
            for x in extra:
                print("     " + x)
    print("claim_clash: %d claims, %d FAIL, %d WARN%s" % (n, len(fails), len(warns), "" if not base else " (pairs touching the diff's claims files)"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
