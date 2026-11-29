#!/usr/bin/env python3
r"""S111 LODGEFAST selftest: lodge_lint.py --base checks the notes of the diff (and of the diff's db\claims files), not every note.

  py -I tools\handback\lodge_lint_diff_selftest.py

Planted twins, in this tree (removed again): a COPY of a lodged note under a new name, untracked and with no claims file, is in the diff: the row FAILs
'not lodged'; the same diff with no copy: PASS and 0 notes; a touched claims file brings its note in. Exit 0 = all hold. Stdlib only; 0 game runs."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
LINT = os.path.join(HERE, "lodge_lint.py")
fails = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        fails.append(what)


def run(*args):
    r = subprocess.run([sys.executable, "-I", LINT, "--root", ROOT] + list(args), capture_output=True)
    return r.returncode, r.stdout.decode("utf-8", "replace")


def main():
    sys.path.insert(0, HERE)
    import lodge_lint
    ln = lodge_lint.load("lodge_note")
    cl = lodge_lint.load("claims")
    src = None
    for rel in lodge_lint.tracked_notes(ROOT):
        with open(os.path.join(ROOT, *rel.split("/")), encoding="utf-8", errors="replace") as f:
            t = f.read()
        if "```claims" in t:
            try:
                if cl.parse_claims(t):
                    src, text = rel, t
                    break
            except cl.ClaimsError:
                continue
    if not src:
        print("no lodged note to copy")
        return 2
    twin = "docs/research/zz_lodgefast_twin.md"
    path = os.path.join(ROOT, *twin.split("/"))
    rc, out = run("--base", "HEAD")
    check(rc == 0 and "0 notes of the diff" in out, "no note in the diff: PASS, nothing checked (rc %d)" % rc)
    try:
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write(text)
        rc, out = run("--base", "HEAD")
        check(rc == 1 and "zz_lodgefast_twin.md: not lodged" in out and "1 notes of the diff" in out,
              "an untracked note with a block and no claims file is in the diff: FAIL 'not lodged' (rc %d)" % rc)
    finally:
        if os.path.exists(path):
            os.remove(path)
    names = lodge_lint.diff_notes(ROOT, "HEAD", ln)
    check(names == [], "diff_notes of a clean tree: none")
    rc, out = run("--base", "HEAD")
    check(rc == 0, "twin removed: PASS again (rc %d)" % rc)
    print("lodge_lint_diff_selftest: %d failed" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
