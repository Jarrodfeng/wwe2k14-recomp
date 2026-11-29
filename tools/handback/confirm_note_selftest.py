"""Selftest of confirm_note.py (S111 FASTSETTLE): a temp note from lodged [C] rows is written in the note_sites layout, passes `note_sites --check` and a
dry lodge; a token that matches nothing (and an [L] row) refuses and writes nothing. Uses the real code index for the rows' addresses; writes only to a temp folder."""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import confirm_note as CN  # noqa: E402

ROW = {"address": "0x834176A8", "function": "0x834176A8", "offset": "0x0", "mark": "C", "claim": "draws one quad | pipes in the claim are cut",
       "note": "docs/research/s111/E1DRAW.md", "file": "claims/s111_E1DRAW.json", "_date": "2026-11-28 10:00:00"}


def main():
    fails = []

    def check(name, ok, info=""):
        if not ok:
            fails.append(name)
            print("FAIL %s %s" % (name, info))
    pick, miss = CN.pick(["E1DRAW:sub_834176A8", "0x834176A8", "E1DEVICE:0x834176A8", "0x82000000"], [ROW, dict(ROW, mark="L", claim="likely")])
    check("pick: by note+addr and by addr, once", len(pick) == 1 and pick[0]["claim"].startswith("draws"), pick)
    check("pick: a wrong note and an unknown address match nothing", miss == ["E1DEVICE:0x834176A8", "0x82000000"], miss)
    text = CN.render("PLANT", "the quad draw is settled | yes", [ROW])
    check("render: no pipe inside a field, the cited note, the No sites line", "draws one quad / pipes" in text and "(confirms E1DRAW)" in text and "\nNo sites: " in text, text)
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "PLANT.md")
        env = [sys.executable, "-I", os.path.join(HERE, "confirm_note.py")]
        # the real call, on the real lodged rows (E1DRAW lodges sub_834176A8): the note passes the check and a dry lodge
        p = subprocess.run(env + ["PLANT", "--claims", "E1DRAW:0x834176A8", "--answer", "the quad draw is E1DRAW's", "--out", out, "--dry"], capture_output=True, text=True)
        check("real: exit 0 and one line", p.returncode == 0 and len(p.stdout.strip().splitlines()) == 1 and "check ok" in p.stdout, p.stdout + p.stderr)
        check("real: the note is written", os.path.isfile(out))
        out2 = os.path.join(d, "NONE.md")
        p = subprocess.run(env + ["NONE", "--claims", "E1DRAW:0x82000000", "--answer", "x", "--out", out2, "--dry"], capture_output=True, text=True)
        check("twin: a row that matches nothing refuses and writes nothing", p.returncode == 1 and "REFUSED" in p.stdout and not os.path.exists(out2), p.stdout)
    print("confirm_note selftest: %s" % ("FAIL %d" % len(fails) if fails else "ok"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
