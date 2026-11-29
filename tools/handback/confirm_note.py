#!/usr/bin/env python3
r"""S111 FASTSETTLE: a confirm-only probe finishes with ONE call.

  py -I tools\handback\confirm_note.py NAME --claims ROW [ROW ..] --answer "<one line>" [--out PATH] [--dry]

When the pack's ALREADY SETTLED lines (tools\q\qsettled.py) answer the question and one look per claim confirmed them, this writes the minimal note
in the note_sites layout (the answer, the confirming claim rows citing the notes they confirm, `No sites: ...`), runs `note_sites.py --check` and
`lodge_note.py` on it and prints ONE line (a refusal prints the failing lines and exits 1). EGAP1 spent 26 s on writing + checking + lodging by hand.

ROW = ADDR or NOTE:ADDR: ADDR is the function / address of a live [C] lodged claim (0x82BB7EC0 or sub_82BB7EC0); NOTE (a note's name, E1DRAW or
docs/research/s111/E1DRAW.md) narrows it to that note's rows. Every live [C] row that matches becomes one row of the new note:
`ADDRESS | C | <the claim> (confirms NOTE) | evidence: ...`. A ROW that matches nothing refuses (nothing is written).
Default note: docs\research\s<newest session folder>\NAME.md (--out PATH). --dry: write the note, check it, lodge nothing.
Exit: 0 ok, 1 refused (a row matches nothing / the check or the lodge failed), 2 usage. Stdlib only; 0 game runs."""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "q"))

MAX_CLAIM = 300


def stem(note):
    return os.path.splitext(os.path.basename(str(note or "?").replace("\\", "/")))[0]


def parse_row(tok):
    """'E1DRAW:sub_834176A8' -> ('E1DRAW', 0x834176A8); '0x834176A8' -> (None, 0x834176A8); None when not a row"""
    note, _, addr = tok.rpartition(":")
    m = re.fullmatch(r"(?:sub_|0x)([0-9A-Fa-f]{8})", addr)
    return (stem(note) if note else None, int(m.group(1), 16)) if m else None


def pick(tokens, rows):
    """-> (picked live [C] rows in token order, tokens that matched nothing)"""
    import qclaimview as CV
    live, _n = CV.live([r for r in rows if r.get("mark") == "C"])
    picked, miss = [], []
    for tok in tokens:
        p = parse_row(tok)
        hit = [r for r in live if p and CV.addr_of(r) == p[1] and (p[0] is None or stem(r.get("note")) == p[0])] if p else []
        if not hit:
            miss.append(tok)
        picked.extend(r for r in hit if r not in picked)
    return picked, miss


def one(s):
    return " ".join(str(s).replace("|", "/").split())


def render(name, answer, picked):
    out = ["# %s: confirmed from lodged claims" % name, "", "**Answer:** %s" % one(answer), "",
           "Confirm-only probe (tools\\handback\\confirm_note.py): the pack's ALREADY SETTLED lines answered the question; each claim below was looked at once and "
           "stands. Nothing to change.", "", "## Sites the build will touch", "",
           "No sites: the question is answered by claims already lodged (%s); nothing to change." % ", ".join(sorted({stem(r.get("note")) for r in picked})), "",
           "```claims"]
    for r in picked:
        addr = str(r.get("address") or r.get("function"))
        tag = " (confirms %s)" % stem(r.get("note"))
        claim = one(r.get("claim"))
        claim = (claim[:MAX_CLAIM - len(tag) - 3] + "...") if len(claim) + len(tag) > MAX_CLAIM else claim
        out.append("%s | C | %s%s | evidence: the lodged claim of %s, read again for this note" % (addr, claim, tag, stem(r.get("note"))))
    out.append("```")
    return "\n".join(out) + "\n"


def default_out(name):
    base = os.path.join(REPO, "docs", "research")
    ses = sorted((d for d in os.listdir(base) if re.fullmatch(r"s\d+", d)), key=lambda d: int(d[1:]))
    return os.path.join(base, ses[-1] if ses else "s000", name + ".md")


def run(argv):
    p = subprocess.run([sys.executable, "-I"] + argv, cwd=REPO, capture_output=True, text=True, encoding="utf-8", errors="replace")
    return p.returncode, (p.stdout + p.stderr).strip()


def main(argv=None, rows=None):
    ap = argparse.ArgumentParser(description="write + check + lodge a confirm-only note in one call")
    ap.add_argument("name")
    ap.add_argument("--claims", nargs="+", required=True, metavar="ROW")
    ap.add_argument("--answer", required=True)
    ap.add_argument("--out", default=None)
    ap.add_argument("--dry", action="store_true")
    a = ap.parse_args(argv)
    if not re.fullmatch(r"[A-Za-z0-9_]+", a.name):
        print("confirm_note: NAME is a plain word (letters, digits, _): %r" % a.name)
        return 2
    if rows is None:
        import qclaimview as CV
        rows = CV.all_rows()
    picked, miss = pick(a.claims, rows)
    if miss:
        print("confirm_note: REFUSED: no live [C] lodged claim matches %s (py -I tools\\q\\qclaimview.py leads ADDR lists them): nothing written" % " ".join(miss))
        return 1
    path = os.path.abspath(a.out) if a.out else default_out(a.name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(render(a.name, a.answer, picked))
    rc, txt = run([os.path.join("tools", "handback", "note_sites.py"), "--check", path, "--root", REPO])
    if rc:
        print("confirm_note: note_sites --check FAILED (%s written):\n%s" % (path, txt))
        return 1
    rc, txt = run([os.path.join("tools", "handback", "lodge_note.py"), path] + (["--dry"] if a.dry else []))
    first = next((ln for ln in txt.splitlines() if ln.startswith("lodge_note:")), txt.splitlines()[0] if txt else "")
    if rc:
        print("confirm_note: lodge_note FAILED (%s written):\n%s" % (path, txt))
        return 1
    print("confirm_note: %s: %d rows confirming %s; check ok; %s" % (os.path.relpath(path, REPO), len(picked), ", ".join(sorted({stem(r.get("note")) for r in picked})), first))
    return 0


if __name__ == "__main__":
    sys.exit(main())
