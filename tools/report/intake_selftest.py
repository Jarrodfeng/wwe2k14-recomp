#!/usr/bin/env python3
"""intake_selftest.py - plants two report zips (a phone report with a PROBLEM, two non-default settings and a cancelled precompile; its clean
twin) and checks the page tools\\report\\intake.py makes. Writes only under out\\selftest_intake\\ (deleted at the end)."""
# entry: main
import json
import os
import shutil
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import intake  # noqa: E402

LOG_CLEAN = """[2026-11-28 10:00:00.000] [info] [wwe2k14] version 0.4.7 test
[2026-11-28 10:00:01.000] [info] [rdr] device: Adreno (TM) 830, Vulkan 1.3.128, driver 0000ABCD, unified memory 1
[2026-11-28 10:00:02.000] [info] [wwe2k14][match] card (x)
"""
LOG_BAD = LOG_CLEAN + "[2026-11-28 10:00:03.000] [error] [rdr][PROBLEM] pipeline_refused: the driver refused a listed pipeline\n"
# S111 EVENTID: the planted twin: a msgbox bus line with the id keys, and one without (an older build) that must still parse
BOX_ID = ('[2026-11-28 10:00:04.000] [info] [core] [t1] [wwe2k14][event] {"f": 700, "t": 9.5, "kind": "msgbox", "state": 1, "from": 5, "post_f": 699, '
          '"poster": "0x82801D34", "text_id": 50017, "title_id": 99999, "b_allowed": 0, "box_kind": 2, "box_text_id": 50017, "box_kind_now": 2, "body": "Continue without saving?"}\n')
BOX_OLD = '[2026-11-28 10:00:05.000] [info] [core] [t1] [wwe2k14][event] {"f": 800, "t": 10.5, "kind": "msgbox", "state": 1, "from": 5}\n'
LOG_BOX = LOG_CLEAN + BOX_OLD + BOX_ID


def make_zip(path, bad):
    s = {"shadows": not bad, "quality_tier": 2 if bad else 0, "vsync": True, "page": 3 if bad else 0}
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("report.txt", "WWE 2K14 phone report\n=====================\nLauncher: 0.4.7\nGame log: wwe2k14_001.log (game 0.4.7)\n"
                                 "Phone: OPPO Find X8 Ultra, Android 15\nKernel: 6.1\nGPU driver loaded: the phone's own\nAndroid's exit reason: none recorded\n")
        z.writestr("wwe2k14_001.log", LOG_BAD + BOX_OLD + BOX_ID if bad else LOG_CLEAN)
        z.writestr("launcher_settings.json", json.dumps(s))
        z.writestr("launcher.log", 'precompile: ended with "%s" (match 0)\n' % ("cancelled" if bad else "done"))
        z.writestr("note.txt", "black screen after the shaders\n" if bad else "")
        z.writestr("../evil.txt", "x")  # an unsafe name: must be skipped


def main():
    base = os.path.join(ROOT, "out", "selftest_intake")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(base)
    fails = []

    def check(cond, what):
        if not cond:
            fails.append(what)

    try:
        make_zip(os.path.join(base, "planted.zip"), True)
        make_zip(os.path.join(base, "clean.zip"), False)
        for nm in ("planted", "clean"):
            rc = intake.main([os.path.join(base, nm + ".zip"), "--out", os.path.join(base, "o_" + nm)])
            check(rc == 0, nm + ": exit 0")
        bad = open(os.path.join(base, "o_planted", "intake.md"), encoding="utf-8").read()
        clean = open(os.path.join(base, "o_clean", "intake.md"), encoding="utf-8").read()
        check("Platform: **phone**" in bad, "platform phone")
        check("Device / GPU (the game log's `[rdr] device:` line): Adreno (TM) 830" in bad, "device line")
        check("PROBLEM in wwe2k14_001.log line 4 (x1)" in bad, "PROBLEM lead with its line")
        check("| shadows | true | false |" in bad and "| quality_tier | 0 | 2 |" in bad, "the two non-default keys")
        with zipfile.ZipFile(os.path.join(base, "pc.zip"), "w") as z:
            z.writestr("about.txt", "WWE 2K14 recomp problem report\nVersion: 0.4.7\nMade: 2026-11-28 10:00 (local time)\n\nGraphics drivers:\n"
                                    "  Intel(R) UHD Graphics 620: driver 27.20 (1-1-2020)\nLast game exit: crashed (code 0xC0000005) at 2026-11-28 09:00\n"
                                    "\nGames in this report (newest first):\n")
            z.writestr("launcher_settings.json", json.dumps({"window_w": 999, "vsync": False}))
        intake.main([os.path.join(base, "pc.zip"), "--out", os.path.join(base, "o_pc")])
        pc = open(os.path.join(base, "o_pc", "intake.md"), encoding="utf-8").read()
        check("Platform: **PC**" in pc and "Intel(R) UHD Graphics 620" in pc, "PC about.txt facts")
        check("| vsync | true | false |" in pc and "| window_w |" not in pc and "(+1 path / window / UI-state keys differ" in pc, "UI key counted, not listed")
        check("about.txt `Last game exit`" in pc, "bad last exit lead")
        check("precompile ended `cancelled`" in bad and "the player left the app" in bad, "cancelled precompile lead")
        check("KNOWN_ISSUES row" in bad, "a KNOWN_ISSUES row for the black screen symptom")
        check("skipped entry with an unsafe name" in bad, "unsafe zip name skipped")
        check(not os.path.exists(os.path.join(base, "evil.txt")) and not os.path.exists(os.path.join(base, "o_planted", "evil.txt")), "nothing written outside")
        check("- none: no PROBLEM" in clean, "clean twin lists no leads")
        # S111 EVENTID: the id line prints the box (text id, poster, body); the older line without ids is listed and said to carry none
        check("text id 50017" in bad and "poster 0x82801D34" in bad and "Continue without saving?" in bad, "msgbox event with ids: the id, the poster and the body are printed")
        check("no id keys" in bad and "frame 800: state 1 (from 5)" in bad, "msgbox event without ids still parses and is listed")
        check("message boxes" not in clean, "clean twin: no message box section")
        check("End state: **done**" in clean and "settings that differ" not in clean, "clean twin: precompile done, no settings lead")
    finally:
        if "--keep" not in sys.argv:
            shutil.rmtree(base, ignore_errors=True)
    for f in fails:
        print("FAIL: " + f)
    print("intake_selftest: %s" % ("FAILED %d" % len(fails) if fails else "ok"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
