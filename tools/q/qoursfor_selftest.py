"""qoursfor_selftest: `q ours for` (S111 OURSFOR; tools/q/qoursfor.py). 0 game runs, no index: a PLANTED fixture checkout (a temp folder) holds one planted site of each
kind on a planted game function, and the answer must carry exactly that site with its kind:
  hook      a REX_HOOK_RAW(sub_82000110) body in src, and a config\\*.toml [[midasm_hook]] whose address lies inside sub_82000140
  replaces  a WWE2K14_NATIVE_FN(sub_82000130, ..) and a `T(5, Call, sub_82000150, ..)` row of src\\nf\\replay_native.h
  cited     a comment naming sub_82000120 above an our function (and the `Fall` row of the table, a TWIN: not a replacement)
  reads     a planted feed row (reads_fn) whose game writer is sub_82000160;   follows  a planted stored answer naming sub_82000170
A unit / function with none of them (sub_82009000) prints `0 sites`; `--kind` keeps one kind; two targets of one unit print once; a bad target is an error. The
real run (skipped when the local index is absent) asks `q ours for` of a real crowd function through q.py. Exit 1 = a check failed."""
import io
import contextlib
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'split'))
import qoursfor  # noqa: E402

fails = []


def check(what, ok, detail=''):
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '  ' + str(detail)[:700]))
    if not ok:
        fails.append(what)


FILES = {
    'src/planted_hooks.h': (
        '// planted: the hook runs where sub_82000110 builds its test.\n'
        'REX_HOOK_RAW(sub_82000110) {\n'
        '  (void)ctx;\n'
        '}\n'
        '\n'
        'WWE2K14_NATIVE_FN(sub_82000130, ns::Spec)\n'),
    'src/planted_cite.h': (
        '#pragma once\n'
        '// Reimplements sub_82000120: the planted scale of the radius.\n'
        'inline float PlantedScale(float a) { return a * 2.0f; }\n'),
    'src/nf/replay_native.h': (
        '#pragma once\n'
        '  T(5, Call, sub_82000150, 0x10)\n'
        '  T(6, Fall, sub_82000180, 0)\n'),
    'config/planted_hooks.toml': (
        '[[midasm_hook]]\n'
        'address = 0x82000144\n'
        'name = "planted_midasm_hook"\n'
        'registers = ["r1"]\n'),
}


def owner(a):
    return a & ~0xF if 0x82000100 <= a < 0x82001000 or a == 0x82009000 else None


def plant(root):
    for rel, text in FILES.items():
        p = os.path.join(root, rel.replace('/', os.sep))
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)


def target(*members):
    return {'label': 'planted', 'uid': None, 'members': list(members), 'lo': min(members), 'hi': max(members)}


def reads_fn():
    return {0x82000160: [{'file': 'src/planted_feed.h', 'func': 'ReadPlanted', 'off': '8', 'addr': '0x83001234', 'reader': 'ReadWord', 'status': 'K'}]}


def follows_fn(root, members):
    return [{'kind': 'follows', 'file': 'src/planted_follow.h', 'func': 'PlantedFollow', 'game': f, 'off': '', 'note': 'stored reading, planted'}
            for f in members if f == 0x82000170]


tmp = tempfile.mkdtemp(prefix='oursfor_')
try:
    plant(tmp)

    FIVE = tuple(k for k in qoursfor.KINDS if k != 'fields')      # the `fields` kind is tested in qfieldjoin_selftest.py (a planted join)

    def sites(*members, kinds=FIVE):
        return qoursfor.collect(tmp, target(*members), owner, reads_fn, follows_fn, kinds, fields_fn=lambda m: [])

    def has(ss, kind, file, func, game):
        return any(x['kind'] == kind and x['file'] == file and x['func'] == func and x['game'] == game for x in ss)

    s = sites(0x82000110)
    check('hook: REX_HOOK_RAW body is a hook site', any(x['kind'] == 'hook' and x['file'] == 'src/planted_hooks.h' for x in s), s)
    s = sites(0x82000140)
    check('hook: midasm toml entry names the hook function and the offset', has(s, 'hook', 'config/planted_hooks.toml', 'planted_midasm_hook', 0x82000140)
          and any(x['off'] == '4' for x in s), s)
    s = sites(0x82000130)
    check('replaces: WWE2K14_NATIVE_FN', any(x['kind'] == 'replaces' and x['file'] == 'src/planted_hooks.h' for x in s), s)
    s = sites(0x82000150)
    check('replaces: a Call row of the replay table', has(s, 'replaces', 'src/nf/replay_native.h', 'replay dispatch table op 5', 0x82000150), s)
    s = sites(0x82000180)
    check('twin: a Fall row of the replay table is a citation, no replacement', s and all(x['kind'] == 'cited' for x in s), s)
    s = sites(0x82000120)
    check('cited: the comment above PlantedScale', has(s, 'cited', 'src/planted_cite.h', 'PlantedScale', 0x82000120), s)
    s = sites(0x82000160)
    check('reads: the feed row whose writer is the member', has(s, 'reads', 'src/planted_feed.h', 'ReadPlanted', 0x82000160) and 'ReadWord' in s[0]['note'], s)
    s = sites(0x82000170)
    check('follows: the stored answer', has(s, 'follows', 'src/planted_follow.h', 'PlantedFollow', 0x82000170), s)

    # a unit of several members: every kind once, ranked hook > replaces > reads > follows > cited
    allm = (0x82000110, 0x82000120, 0x82000130, 0x82000140, 0x82000150, 0x82000160, 0x82000170)
    s = sites(*allm)
    kinds = [x['kind'] for x in s]
    check('unit: all five kinds found', set(kinds) == set(FIVE), kinds)
    check('unit: ranked by kind order', kinds == sorted(kinds, key=qoursfor.KINDS.index), kinds)
    check('--kind keeps one kind', {x['kind'] for x in sites(*allm, kinds=('cited',))} == {'cited'}, '')

    # the twin: a unit nothing of ours ties to prints none
    s = sites(0x82009000)
    check('unit with no site: no sites', not s, s)
    lines = qoursfor.render('unit 9', s, 10, 'q ours for unit:9 --all')
    check('unit with no site prints `0 sites`', len(lines) == 1 and ': 0 sites' in lines[0], lines)
    lines = qoursfor.render('unit 1', sites(*allm), 3, 'q ours for unit:1 --all')
    check('render: header counts by kind, limit cut names the call', lines[0].startswith('ours for unit 1: ') and 'hook 2' in lines[0] and len(lines) == 5
          and 'q ours for unit:1 --all' in lines[-1], lines)
    check('render: a line has file, function, kind and the game function, no line number', all(' -> sub_8200' in ln for ln in lines[1:4]) and not any(
        ':' in ln.split('  ')[2] for ln in lines[1:4] if len(ln.split('  ')) > 2), lines)

    # the CLI path: two targets of one unit print once; a bad target is an error
    qoursfor.resolve = lambda arg: ({'label': 'unit 7', 'uid': 7, 'members': [0x82000120], 'lo': 0x82000120, 'hi': 0x82000120}
                                    if arg in ('unit:7', 'sub_82000120') else (_ for _ in ()).throw(qoursfor.OursForError('bad target %s' % arg)))
    qoursfor.owner_fn = lambda: owner
    qoursfor.follows_sites = follows_fn
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = qoursfor.main(['unit:7', 'sub_82000120', '--kind', 'cited'], tmp)
    out = buf.getvalue()
    check('main: the same unit twice prints one block', rc == 0 and out.count('ours for unit 7') == 1 and 'PlantedScale' in out, out)
    try:
        qoursfor.main(['sub_bad'], tmp)
        check('main: a bad target is an error', False, '')
    except qoursfor.OursForError:
        check('main: a bad target is an error', True)
    try:
        qoursfor.main(['unit:7', '--kind', 'nonsense'], tmp)
        check('main: a bad --kind is an error', False, '')
    except qoursfor.OursForError:
        check('main: a bad --kind is an error', True)
finally:
    shutil.rmtree(tmp, ignore_errors=True)

# REAL: the crowd unit (skipped when the local index is absent)
import qnames  # noqa: E402
if os.path.exists(qnames.INDEX_DB):
    r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'ours', 'for', 'sub_8250E110'], capture_output=True, text=True, encoding='utf-8', errors='replace')
    check('real: q ours for sub_8250E110 names the midasm hook and the native copy', r.returncode == 0 and 'planted' not in r.stdout and 'hook ' in r.stdout
          and 'wwe2k14_crowd_wide_member' in r.stdout and 'replaces' in r.stdout, r.stdout + r.stderr)
    r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'ours', 'for', 'sub_825D6AE8'], capture_output=True, text=True, encoding='utf-8', errors='replace')
    check('real: a function with no site exits 0 and prints something', r.returncode == 0 and 'ours for' in r.stdout, r.stdout + r.stderr)
else:
    print('skip real: no index at %s' % qnames.INDEX_DB)
print('qoursfor_selftest: %s' % ('%d failed' % len(fails) if fails else 'all ok'))
sys.exit(1 if fails else 0)
