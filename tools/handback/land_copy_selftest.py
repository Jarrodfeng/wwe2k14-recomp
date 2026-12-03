#!/usr/bin/env python3
r"""S111 LANDCOPY selftest: py -I tools\handback\land_copy_selftest.py

land_note.py refuses a note that carries copied game text (the game_copy lint over every block and the whole note), and note_sites.py's
```delete form removes lines WITHOUT quoting them (line range + sha1; a mismatch is refused). A scratch git repository in a temp folder; the quick
compile is stubbed; the player's table index is off (--no-copy-index: the listing check, which needs no game data, is the fake pattern here: 8 lines
shaped like a pasted disassembly, made up).
Planted twins (seen failing first): (a) COPY_PLANT = "off" (the old landing) lands the listing note: the refusal is the lint's doing; (b) the same
removal through a quoted ```current block is refused, through the ```delete form lands, with the lines gone and the note holding none of them;
(c) a wrong hash, a moved file, overlapping ranges and a bad row are refused. Last line: `land_copy_selftest: OK` or `FAIL (n)`."""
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
FAILS = []


def check(cond, what):
    print("%s  %s" % ("ok  " if cond else "FAIL", what))
    if not cond:
        FAILS.append(what)


def git(cwd, *a):
    r = subprocess.run(["git", *a], cwd=cwd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode:
        raise RuntimeError("git %s: %s" % (" ".join(a), r.stderr))
    return r.stdout


def w(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def rmtree(p):
    def onerr(fn, path, exc):
        os.chmod(path, stat.S_IWRITE)
        fn(path)
    shutil.rmtree(p, onerror=onerr)


def load(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, name + ".py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


# made-up lines shaped like a pasted disassembly (the lint's listing pattern); NOT game text
FAKE = ["0x82%06X: lwz r3,%d(r4)" % (0x1000 + 4 * i, 4 * i) for i in range(8)]
PROOF = "```proof\npy -I -c \"import sys; sys.exit(0)\"\n```\n"


def run_land(ln, repo, args):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = ln.main(args + ["--repo", repo])
    return rc, buf.getvalue()


def sha1_of(lines):
    return hashlib.sha1(("\n".join(lines) + "\n").encode()).hexdigest()


def branch_exists(repo, name):
    return subprocess.run(["git", "rev-parse", "-q", "--verify", "refs/heads/" + name], cwd=repo, capture_output=True).returncode == 0


def main():
    ln = load("land_note")
    ns = load("note_sites")
    tmp = tempfile.mkdtemp(prefix="land_copy_selftest_")
    try:
        repo = os.path.join(tmp, "repo")
        os.makedirs(repo)
        git(repo, "init", "-q", "-b", "main")
        git(repo, "config", "user.email", "t@example.invalid")
        git(repo, "config", "user.name", "t")
        w(os.path.join(repo, ".gitignore"), "out/\n")
        w(os.path.join(repo, "src", "a.h"), "// top\n" + "\n".join(FAKE) + "\n// bottom\n")
        w(os.path.join(repo, "src", "b.h"), "// top\nint keep = 1;\n")
        git(repo, "add", "-A")
        git(repo, "commit", "-q", "-m", "base")
        stub = os.path.join(tmp, "compile_stub.py")
        w(stub, "import sys\nsys.exit(0)\n")
        notes = os.path.join(repo, "docs")
        base = ["--compile-cmd", stub, "--no-copy-index", "--wait-proof"]   # S112 lever 7: a detached proof would hold the temp repo at cleanup
        quoted = "\n".join(FAKE)

        # --- 1. the quoted removal: the note's ```current block holds the pasted listing -> REFUSED, nothing created
        n1 = os.path.join(notes, "n1.md")
        t1 = "# Remove the table\n\n## Sites the build will touch\n\n### Site 1: src/a.h\n```current\n// top\n%s\n```\n```new\n// top\n```\n\n%s" % (quoted, PROOF)
        w(n1, t1)
        rc, out = run_land(ln, repo, [n1, "--branch", "s-quoted"] + base)
        check(rc == 8, "quoted listing in ```current: refused with exit 8 (got %d)" % rc)
        check("```current block" in out and "src/a.h" in out and "[listing]" in out, "the refusal names the site and the ```current block")
        check("lwz" not in out, "the refusal does not print the copied text")
        check(not branch_exists(repo, "s-quoted") and not os.path.exists(os.path.join(repo, "out", "wt", "land_s-quoted")), "refused: no branch, no worktree")
        # planted twin (a): the old landing (no lint) takes the same note
        ln.COPY_PLANT = "off"
        rc, out = run_land(ln, repo, [n1, "--branch", "s-old"] + base)
        ln.COPY_PLANT = ""
        check(rc == 0 and branch_exists(repo, "s-old"), "twin (a): without the lint the same note lands (the refusal above is the lint's) (rc %d)" % rc)
        check("lwz" in git(repo, "show", "s-old:docs/n1.md"), "twin (a): and the landed note holds the pasted lines (the leak this lane closes)")

        # --- 2. a `new` block / a `file` block with the listing: refused, the block named
        n2 = os.path.join(notes, "n2.md")
        w(n2, "# New side\n\n## Sites the build will touch\n\n### Site 1: src/b.h\n```current\nint keep = 1;\n```\n```new\n%s\n```\n\n%s" % (quoted, PROOF))
        rc, out = run_land(ln, repo, [n2, "--branch", "s-new"] + base)
        check(rc == 8 and "```new block" in out, "listing in ```new: refused naming the ```new block (rc %d)" % rc)
        n2b = os.path.join(notes, "n2b.md")
        w(n2b, "# New file\n\n## Sites the build will touch\n\n### Site 1: tools/fresh.txt\n```file\n%s\n```\n\n%s" % (quoted, PROOF))
        rc, out = run_land(ln, repo, [n2b, "--branch", "s-file"] + base)
        check(rc == 8 and "```file block" in out, "listing in ```file: refused naming the ```file block (rc %d)" % rc)

        # --- 3. the same removal through the deletion form: lands; the lines are gone; the note holds none of them
        n3 = os.path.join(notes, "n3.md")
        h = sha1_of(FAKE)
        w(n3, "# Remove the table\n\n## Sites the build will touch\n\n### Site 1: src/a.h\n```delete\nlines 2-9 sha1 %s\n```\n\n%s" % (h, PROOF))
        rc, out = run_land(ln, repo, [n3, "--branch", "s-delete"] + base)
        check(rc == 0, "deletion form: lands (rc %d)" % rc)
        if rc:
            print(out)
        landed = git(repo, "show", "s-delete:src/a.h")
        check(landed == "// top\n// bottom\n", "deletion form: the 8 lines are gone, the neighbours stay (%r)" % landed)
        check("lwz" not in git(repo, "show", "s-delete:docs/n3.md"), "deletion form: the committed note holds none of the removed text")
        check(set(git(repo, "show", "--name-only", "--format=", "s-delete").split()) == {"src/a.h", "docs/n3.md"}, "deletion form: the commit holds the file and the note only")

        # --- 4. refusals of the form: wrong hash (exit 2, nothing committed), moved file, overlap, bad row
        n4 = os.path.join(notes, "n4.md")
        w(n4, "# Wrong hash\n\n## Sites the build will touch\n\n### Site 1: src/a.h\n```delete\nlines 2-9 sha1 %s\n```\n\n%s" % ("0" * 40, PROOF))
        rc, out = run_land(ln, repo, [n4, "--branch", "s-hash"] + base)
        check(rc == 2 and "HASH MISMATCH" in out, "wrong hash: refused by the sha1 check, exit 2 (rc %d)" % rc)
        check(subprocess.run(["git", "rev-list", "--count", "main..s-hash"], cwd=repo, capture_output=True, text=True).stdout.strip() == "0", "wrong hash: nothing committed")
        n4b = os.path.join(notes, "n4b.md")   # a range one line off (the file moved on): the hash of the shifted lines differs
        w(n4b, "# Shifted\n\n## Sites the build will touch\n\n### Site 1: src/a.h\n```delete\nlines 3-10 sha1 %s\n```\n\n%s" % (h, PROOF))
        rc, out = run_land(ln, repo, [n4b, "--branch", "s-shift"] + base)
        check(rc == 2 and "HASH MISMATCH" in out, "shifted range: refused (rc %d)" % rc)
        for label, body in (("overlap", "lines 2-5 sha1 %s\nlines 5-9 sha1 %s" % ("1" * 40, "2" * 40)), ("bad row", "delete 2-5"), ("empty", "")):
            n = os.path.join(notes, "n5.md")
            w(n, "# X\n\n## Sites the build will touch\n\n### Site 1: src/a.h\n```delete\n%s\n```\n" % body)
            p = subprocess.run([sys.executable, "-I", os.path.join(HERE, "note_sites.py"), "--check", n, "--root", repo], capture_output=True, text=True)
            check(p.returncode != 0, "%s: note_sites --check fails (rc %d)" % (label, p.returncode))

        # --- 5. --sha1 prints the hash the form needs; delete + pair in one site
        p = subprocess.run([sys.executable, "-I", os.path.join(HERE, "note_sites.py"), "--sha1", os.path.join(repo, "src", "a.h"), "2-9"], capture_output=True, text=True)
        check(p.returncode == 0 and h in p.stdout and "10 lines" in p.stdout, "--sha1 prints the hash and the line count (%s)" % p.stdout.strip())
        text = "// top\n%s\n// bottom\n" % quoted
        new, msgs, ok = ns.apply_deletes(text, [(2, 3, sha1_of(FAKE[0:2])), (8, 9, sha1_of(FAKE[6:8]))])
        check(ok and new == "// top\n%s\n// bottom\n" % "\n".join(FAKE[2:6]), "two ranges in one site count on the original file")
        n6 = os.path.join(notes, "n6.md")
        w(n6, "# Both\n\n## Sites the build will touch\n\n### Site 1: src/a.h\n```delete\nlines 2-9 sha1 %s\n```\n```current\n// bottom\n```\n```new\n// bottom (kept)\n```\n\n%s" % (h, PROOF))
        rc, out = run_land(ln, repo, [n6, "--branch", "s-both"] + base)
        check(rc == 0 and git(repo, "show", "s-both:src/a.h") == "// top\n// bottom (kept)\n", "a site with a ```delete block and a pair: both applied (rc %d)" % rc)
    finally:
        rmtree(tmp)
    print("land_copy_selftest: %s" % ("OK" if not FAILS else "FAIL (%d)" % len(FAILS)))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
