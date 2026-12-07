r"""q lifetime: the resource-lifetime view of OUR renderer (S115 RIGTOOLS, docs\research\s115\RIGTOOLS.md), read from the renderer's own compiled step lists
that the offline rig dumps (host_rig.exe --step-dump FILE; tools\scene\who.py and tools\scene\rig_tools_check.py write theirs under out\rig). Not a text read of our
source: which steps a render ran, which are persistent, which images each writes and reads are the renderer's own answers for that run.

    py tools\q\q.py lifetime [NAME|ID ...] [--dump FILE] [--lint] [--renders A-B] [--all-steps]
    py tools\q\q.py lifetime --selftest

NAME = an image name substring (live_screen_, color_ ...; rig_dump.h NameImage) or an image id: per render (serial, frame slot, tick, Full / DisplayOnly, HALFWAY) every step
that writes / reads / loads it. No NAME, or --lint: the HALFWAY-FEEDS-HISTORY lint (an image read as history whose last writer was a non-persistent step of a halfway
render). The dump is the newest *.jsonl under out\rig unless --dump names one; the dump's path is printed first. The whole logic is tools\scene\rig_lifetime.py.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.normpath(os.path.join(HERE, '..', 'scene')))

import rig_lifetime  # noqa: E402


class LifetimeError(Exception):
    pass


def main(argv=None):
    return rig_lifetime.main(list(argv or []))


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
