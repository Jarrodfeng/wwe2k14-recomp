r"""S115 FASTTESTS-C: does the diff need rplay's `--bcastc-full` arm? (the way tools\harness\alone_changed.py picks alone_selftest -Full)

    py -I tools\renderer\bcastc_changed.py [--root DIR] [--base REF]                     prints `full: <why>` or `quick: <why>`; exit 0 (2 = bad arguments)
    py -I tools\renderer\bcastc_changed.py [--root DIR] [--base REF] --run [RPLAY ARGS]   the proof line: prints the choice, then runs
                         out\renderer\dev\rplay.exe --bcastc-selftest [--bcastc-full] RPLAY ARGS (e.g. --validation 1) and exits with rplay's code
    py -I tools\renderer\bcastc_changed.py --selftest

rplay --bcastc-selftest's quick form (FASTTESTS-B) does not build the frame past one dispatch's 64 MB, so it never checks RecordBcAstc's rounds (the
frame split across dispatches, kBcaRoundBytes) nor the slot's pairs trimmed after them; only --bcastc-full (~5 s) does. The answer is `full` when the
files changed since merge-base(HEAD, BASE) (default `main`; committed, staged, unstaged and untracked: route_changed.changed_files) hold BCASTC_CODE:
the CPU encoder the selftest compares against (src\renderer\bc_astc.h), the file that holds RecordBcAstc (renderer_parts\bc_astc_gpu.inc), the
selftest itself (player\bcastc_selftest.inc), the transcode shader (rdr_bc_astc.comp) and its compiled header, or this chooser; or when a changed line
of src\renderer\player\rplay.cpp names bcastc (the flag lines that set g_bcastc_selftest / g_bcastc_full / the plant). A diff that cannot be read is
`full` too (fails closed). Read-only; 0 game runs (rplay is our own player: a Vulkan device, no game).
"""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
BCASTC_CODE = ('src/renderer/bc_astc.h', 'src/renderer/renderer_parts/bc_astc_gpu.inc', 'src/renderer/player/bcastc_selftest.inc',
               'src/renderer/shaders/rdr_bc_astc.comp', 'src/renderer/shaders/spv/rdr_bc_astc_comp.h', 'tools/renderer/bcastc_changed.py')
RPLAY = 'src/renderer/player/rplay.cpp'
FLAG = re.compile(r'bcastc', re.I)
EXE = os.path.join('out', 'renderer', 'dev', 'rplay.exe')


def choose(files, rplay_lines=()):
    """files: repo-relative paths (any separator / case) or None (the diff could not be read); rplay_lines: the changed (+ / -) lines of rplay.cpp,
    or None (they could not be read) -> ('full' | 'quick', why)"""
    if files is None:
        return 'full', 'the diff could not be read'
    want = {p.lower() for p in BCASTC_CODE}
    norm = [f.replace('\\', '/') for f in files]
    hit = sorted(f for f in norm if f.lower() in want)
    if hit:
        return 'full', 'the diff touches ' + ', '.join(hit)
    if any(f.lower() == RPLAY.lower() for f in norm):
        if rplay_lines is None:
            return 'full', '%s changed and its lines could not be read' % RPLAY
        flags = [x.strip() for x in rplay_lines if FLAG.search(x)]
        if flags:
            return 'full', '%s: a changed line names bcastc (%s)' % (RPLAY, flags[0][:120])
    return 'quick', '%d changed file(s), none of them the BC -> ASTC path (%s)' % (len(files), ', '.join(os.path.basename(p) for p in BCASTC_CODE[:4]))


def changed(root, base):
    """(files or None, rplay changed lines or None, why)"""
    sys.path.insert(0, os.path.join(root, 'tools', 'bench'))
    import route_changed
    files, why = route_changed.changed_files(root, base)
    if files is None or RPLAY not in files:
        return files, (), why
    try:
        mb = subprocess.run(['git', '-C', root, 'merge-base', 'HEAD', base], capture_output=True, text=True, timeout=30).stdout.strip()
        d = subprocess.run(['git', '-C', root, 'diff', '-U0', mb, '--', RPLAY], capture_output=True, text=True, errors='replace', timeout=30)
    except (OSError, subprocess.SubprocessError) as e:
        return files, None, str(e)
    if d.returncode or not mb:
        return files, None, 'git diff of %s failed' % RPLAY
    return files, [x[1:] for x in d.stdout.splitlines() if x[:1] in '+-' and not x.startswith(('+++', '---'))], why


def selftest():
    cases = [
        (['src/renderer/bc_astc.h'], (), 'full'),
        (['src\\renderer\\renderer_parts\\bc_astc_gpu.inc'], (), 'full'),       # the file that holds RecordBcAstc, a backslash path
        (['SRC/renderer/player/bcastc_selftest.inc', 'docs/x.md'], (), 'full'),   # case
        (['src/renderer/shaders/rdr_bc_astc.comp'], (), 'full'),
        (['src/renderer/shaders/spv/rdr_bc_astc_comp.h'], (), 'full'),
        (['tools/renderer/bcastc_changed.py'], (), 'full'),                       # the chooser itself
        ([RPLAY], ['    else if (arg == "--bcastc-full") g_bcastc_full = true;'], 'full'),   # the flag line
        ([RPLAY], None, 'full'),                                                    # rplay.cpp changed, its lines unreadable: fails closed
        (None, (), 'full'),                                                       # the diff cannot be read: fails closed
        ([RPLAY], ['    else if (arg == "--movie-selftest") g_movie = true;'], 'quick'),   # another flag line of rplay.cpp
        (['src/renderer/bc_astc.h.orig'], (), 'quick'),                           # a name that only starts like one
        (['src/renderer/bc_decode.h', 'src/renderer/renderer_parts/uploads.inc'], (), 'quick'),
        ([], (), 'quick'),
    ]
    bad = 0
    for files, lines, want in cases:
        got, why = choose(files, lines)
        ok = got == want
        bad += 0 if ok else 1
        print('%s  %r %s -> %s (%s)' % ('PASS' if ok else 'FAIL', files, ('lines %r' % lines) if lines else '', got, why))
    print('bcastc_changed selftest: %s (%d cases)' % ('OK' if not bad else '%d FAIL' % bad, len(cases)))
    return 1 if bad else 0


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    rest = []
    if '--run' in argv:
        i = argv.index('--run')
        argv, rest = argv[:i + 1], argv[i + 1:]
    ap = argparse.ArgumentParser(prog='bcastc_changed.py')
    ap.add_argument('--root', default=ROOT)
    ap.add_argument('--base', default='main')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--run', action='store_true')
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    root = os.path.abspath(a.root)
    files, lines, why = changed(root, a.base)
    kind, reason = choose(files, lines)
    print('%s: %s' % (kind, reason if files is not None else '%s (%s)' % (reason, why)), flush=True)
    if not a.run:
        return 0
    exe = os.path.join(root, EXE)
    if not os.path.isfile(exe):
        print('bcastc_changed: no %s (build rplay first)' % EXE)
        return 2
    cmd = [exe, '--bcastc-selftest'] + (['--bcastc-full'] if kind == 'full' else []) + rest
    print('bcastc_changed: ' + ' '.join([EXE] + cmd[1:]), flush=True)
    return subprocess.run(cmd, cwd=root).returncode


if __name__ == '__main__':
    sys.exit(main())
