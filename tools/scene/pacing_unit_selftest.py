"""Lane G (S103) check: builds the pacing unit, runs it clean (must exit 0) and with each planted fault (each must exit 1 with its message).
   py -I tools/scene/pacing_unit_selftest.py            exit 0 = all good
   py -I tools/scene/pacing_unit_selftest.py --build    only build (prints the exe; tools/scene/build_pacing_unit.ps1 calls this)
S115 FASTTESTS-A: built through tools/compile/unit_cache.py (out/tools/unit_cache/pacing_unit.exe), compiled only when a source, a header it reads,
the flags or clang changed. S115 FASTTESTS-B: SRCS / FLAGS here are the ONE list of the unit's sources and flags: build() is what this test,
tools/scene/lists_check.py (imports it) and build_pacing_unit.ps1 (calls --build) all build with.
"""
import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
EXE = os.path.join(ROOT, "out", "tools", "unit_cache", "pacing_unit.exe")
SRCS = [os.path.join(ROOT, "tools", "scene", "pacing_unit.cpp"), os.path.join(ROOT, "src", "renderer_scene", "draw_lists.cpp")]
FLAGS = ["-O1", "-g", "-std=c++20", "-DNOMINMAX", "-DWIN32_LEAN_AND_MEAN", "-D_CRT_SECURE_NO_WARNINGS", "-Wall", "-Wno-unused-command-line-argument"]

PLANTS = [  # (flag, a substring the failure must print)
    ("--plant-queue", "the newest at its take"),
    ("--plant-nofree", "live draws"),
    ("--plant-stale", "differ from the oracle"),
    ("--plant-barrier", "barrier"),
    ("--plant-specmask", "SpecularCol"),   # S103 SL: pixel-free; the mask without the light fails the table check and the light-change stale check
    ("--plant-fieldkey", "names a different field"),   # S112 FIELDID: an effect field keyed with another field's id
]


def run(args):
    p = subprocess.run([EXE] + args, capture_output=True, text=True, timeout=300)
    return p.returncode, p.stdout + p.stderr


def build():
    """the unit through unit_cache from SRCS / FLAGS (the one list) -> unit_cache's result (.ok, .log); the exe is EXE"""
    sys.path.insert(0, os.path.join(ROOT, "tools", "compile"))
    import unit_cache
    return unit_cache.build(EXE, SRCS, FLAGS)


def main():
    b = build()
    if "--build" in sys.argv[1:]:
        print(b.log if not b.ok else "built " + EXE)
        return 0 if b.ok else 2
    if not b.ok:
        print(b.log)
        print("pacing_unit_selftest: BUILD FAILED")
        return 2
    rc, out = run([])
    print(out)
    if rc != 0:
        print("pacing_unit_selftest: the clean run FAILED")
        return 1
    bad = 0
    for flag, needle in PLANTS:
        rc, out = run([flag])
        ok = rc == 1 and needle in out
        print("plant %-16s %s (exit %d)" % (flag, "caught" if ok else "NOT CAUGHT", rc))
        bad += 0 if ok else 1
    print("pacing_unit_selftest: %s" % ("PASS" if not bad else "FAIL"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
