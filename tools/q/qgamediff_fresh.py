r"""qgamediff_fresh (S111 2026-11-29, OUTREAD): bring q gamediff's outputs (out\harness\gamediff.tsv, gamediff_leads.txt) up to date before a reader uses them.

out\ is scratch: the tidy clears out\harness\gamediff*.* at every session end, and a fresh checkout has none, so a reader that only opened the files
silently lost its rows. `refresh()` runs `q gamediff` once per process; q gamediff is cached on its import closure and its stores (tools\q\qcodeclosure.py),
so a warm call is about 1 s and a cold one rebuilds (about 30-110 s). A failed refresh is reported once and the reader goes on with what is there.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_DONE = {}


def refresh(quiet=True):
    """run q gamediff once in this process; -> True when it exited 0"""
    if 'ok' in _DONE:
        return _DONE['ok']
    try:
        r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'gamediff', '--read-only', '--where', '^$'],
                           capture_output=True, text=True, timeout=300)
        ok = r.returncode == 0
        if not ok and not quiet:
            print('qgamediff_fresh: q gamediff exit %d: %s' % (r.returncode, (r.stderr or r.stdout).strip()[-200:]), file=sys.stderr)
    except Exception as e:
        ok = False
        if not quiet:
            print('qgamediff_fresh: q gamediff not run (%s)' % e, file=sys.stderr)
    _DONE['ok'] = ok
    return ok
