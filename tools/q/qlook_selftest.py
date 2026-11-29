"""qlook_selftest: `q look` (S111 QLOOK; tools/q/qlook.py). 0 game runs.
PLANTED parts: a canned runner answers each part's q question (no index): every part of the function plan is asked with the right argv; a part with nothing to show
(no vtable word, no dispatch table, no render-state call, no fact, no constant call argument) is left out and named in the header, and its TWIN (the same question
with a real answer) is shown; callargs waits for callers and is skipped past CAP_CALLARGS_SITES callers (never asked); a twin plan without the decomp part prints
no decomp; the field forms (g: / vt: / OFF@ROOT / OFF@type: / +OFF) map to the right `field` flags, the object forms to obj / struct + class; the parts run on
different threads at once and their text never mixes; every part's verb is in COVERED_VERBS, which q_sequences.py imports. A bad target exits 2.
REAL (skipped with a line when the local index is absent): `q look sub_825CCFE0` (the post draw: decomp, callers, the no-colour claim) and a field's writers
through the real q.py, `--where` narrowing the whole output, and the serial run printing what the parallel run prints. Exit 1 = a check failed."""
import io
import os
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'harness'))
import qlook  # noqa: E402

Q = os.path.join(HERE, 'q.py')
fails = []


def check(what, ok, detail=''):
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '  ' + str(detail)[:500]))
    if not ok:
        fails.append(what)


class QErr(Exception):
    pass


def resolve(con, s, allow_inside=True, allow_data=False):
    if s in ('sub_82000010', '0x82000010'):
        return 0x82000010, None
    if s == '0x82000020':
        return 0x82000010, '0x82000020 is inside sub_82000010 (+0x10)'
    raise QErr(f'{s}: unknown function')


F = 'sub_82000010'
CALLS = []
THREADS = set()
ACTIVE = [0, 0]


def canned(over=None, delay=0.0):
    """a runner answering every plan question with a planted text; `over` replaces the text of one verb"""
    base = {
        'fn': 'sub_82000010  0x82000010  size 96\n  claim: [C] PLANTED-CLAIM the post colour is not written here',
        'decomp': 'sub_82000010 PLANTED-DECOMP\nfields read: [in_r3+8] u32',
        'callers': 'sub_82000010: 2 call sites in 2 functions\n  sub_82000100  0x82000110 call',
        'callargs': 'q callargs sub_82000010 r3 r4 r5 r6: 2 direct call sites in 2 functions\n'
                    '  0x82000110 sub_82000100+0x10  r3=? = in_r3  r4=7  r5=? = ?\n      guards: in_r4 != 0\n'
                    '  0x82000210 sub_82000200+0x10  r3=? = in_r3  r4=? = in_r4  r5=? = ?\nby r3:\n  r3 = ?: x',
        'vtable': 'sub_82000010 0x82000010  [x]: 0 data word(s) point at it',
        'tables': 'q tables sub_82000010  0x82000010: 0 dispatch structures\n  none found',
        'gstate': 'q gstate sub_82000010 (0x82000010): 0 set, 0 restore, 0 saved by a getter\n  no setter call',
        'fact': 'fact: 0 matching sections',
        'field': '-- 1 accesses in 1 functions\nsub_82000300  0x82000304  W w4 +8  root a0  val 1',
        'struct': 'PLANTED-STRUCT rows', 'class': 'PLANTED-CLASS slots', 'obj': 'PLANTED-OBJ', 'asm': 'PLANTED-ASM window',
        'callees': 'PLANTED-CALLEES tree', 'pach': 'q pach: 0 tables\n  no row matches',
    }
    base.update(over or {})

    def run(argv):
        CALLS.append(tuple(argv))
        THREADS.add(threading.get_ident())
        ACTIVE[0] += 1
        ACTIVE[1] = max(ACTIVE[1], ACTIVE[0])
        time.sleep(delay)
        ACTIVE[0] -= 1
        v = argv[0]
        txt = base.get(v, '')
        if v == 'field':
            txt = base['field'] + ' ' + ' '.join(argv[1:])
        return 0, txt
    return run


def look(args, runner, **kw):
    qlook.RUNNER[0] = runner
    CALLS.clear()
    buf = io.StringIO()
    try:
        rc = qlook.look(args, None, resolve, out=buf, **kw)
    except qlook.LookError as e:
        return 2, 'LookError: %s' % e
    return rc, buf.getvalue()


# 1. the plan of a function
rc, out = look([F, '--plan'], canned())
names = [ln.split()[0] for ln in out.split('\n')[1:] if ln.strip()]
check('function plan: parts in order', names == ['fn', 'decomp', 'callers', 'callargs', 'vtable', 'tables', 'gstate', 'fact', 'ours'], names)
check('function plan: decomp asks fields + callers', 'q decomp sub_82000010 --fields --callers 3' in out, out)
check('function plan: callargs asks r3-r6, after callers', 'callargs sub_82000010 r3 r4 r5 r6   (after callers' in out, out)
check('--plan runs nothing', not CALLS, CALLS)

# 2. nothing-to-show parts are left out and named; the shown ones carry their own text
rc, out = look([F], canned())
head = out.split('\n')[0]
check('header lists the shown parts', 'parts: fn decomp callers callargs' in head, head)
check('vtable / tables / gstate / fact left out and named', all(x in head for x in ('vtable (nothing)', 'tables (nothing)', 'gstate (nothing)', 'fact (nothing)')), head)
check('claim text reaches the output (the no-colour finding)', 'PLANTED-CLAIM' in out and 'PLANTED-DECOMP' in out, out)
check('callargs keeps only the constant-passing site', '0x82000110' in out and '0x82000210' not in out and 'by r3' not in out, out)
check('exit 0', rc == 0, rc)

# 2b. twins: each part with a real answer is shown
rc, out = look([F], canned({
    'vtable': 'sub_82000010 0x82000010  [x]: 2 data word(s) point at it\n  vtable 0x82032830 slot 1',
    'tables': 'q tables sub_82000010  0x82000010: 1 dispatch structures\n  jump table 5 cases',
    'gstate': 'q gstate sub_82000010 (0x82000010): 2 set, 2 restore, 0 saved by a getter\n  +338 set blend_enable = 1',
    'fact': '1. docs\\systems\\ring.md:62  [system]  planted page'}))
head = out.split('\n')[0]
check('twin: vtable / tables / gstate / fact shown', all(('look: ' + p) in out for p in ('vtable', 'tables', 'gstate', 'fact')) and 'left out: ours (nothing)' in head and head.count('(nothing)') == 1, head)
check('twin: their text is there', 'slot 1' in out and 'jump table 5 cases' in out and 'set blend_enable' in out and 'planted page' in out, out)

# 2b2. the `ours` part (OURSFOR): shown when q ours for found sites, left out on `0 sites` (and the planted default answer '')
rc, out = look([F], canned({'ours': 'ours for sub_82000010: 2 sites (hook 1, cited 1)\n  hook     src/x.h  PlantedHook  -> sub_82000010   [WATCHES, code]'}))
check('ours part: shown with its site line', 'look: ours' in out and 'PlantedHook' in out and ('ours', 'for', F, '--per-unit', '10') in CALLS, out)
rc, out = look([F], canned({'ours': 'ours for sub_82000010: 0 sites (no hook, replacement, read, follows or citation of ours ties to it)'}))
check('ours part: 0 sites is left out and named', 'ours (nothing)' in out.split('\n')[0] and 'look: ours' not in out, out.split('\n')[0])

# 2c. callargs twins: no constant -> left out; many callers -> never asked
rc, out = look([F], canned({'callargs': 'q callargs sub_82000010 r3 r4 r5 r6: 2 direct call sites in 2 functions\n  0x82000110 sub_82000100+0x10  r3=? = in_r3  r4=? = ?\n'}))
check('callargs without a constant is left out', 'callargs (nothing)' in out.split('\n')[0], out.split('\n')[0])
rc, out = look([F], canned({'callers': 'sub_82000010: 30 call sites in 9 functions\n  x'}))
check('callargs past the site cap is never asked', not any(c[0] == 'callargs' for c in CALLS) and 'callargs (30 call sites > 12' in out.split('\n')[0], (CALLS, out.split('\n')[0]))

# 3. twin plan without a part
base = qlook.function_sections(F, 1)
rc, out = look([F], canned(), base=[s for s in base if s.name != 'decomp'])
check('twin plan without decomp prints none', 'look: decomp' not in out and 'PLANTED-DECOMP' not in out and 'look: callers' in out, out)

# 4. the other targets
rc, out = look(['sub_82000010+0x40'], canned())
check('site adds the asm window', 'look: asm' in out and ('asm', 'sub_82000010+0x40') in CALLS, CALLS)
rc, out = look(['0x82000020', '--plan'], canned())
check('an address inside a function is that function', 'q fn sub_82000010' in out and 'inside sub_82000010' in out, out)
for tgt, want in (('g:0x839295C4+8', ['field', '8', '--global', '0x839295C4', '--writes', '--values', '--limit', '40']),
                  ('vt:0x82032830+12', ['field', '12', '--vtable', '0x82032830', '--writes', '--values', '--limit', '40']),
                  ('8@g:83930050', ['field', '8', '--root-name', 'g:83930050', '--writes', '--values', '--limit', '40']),
                  ('16@type:Foo', ['field', '16', '--type', 'Foo', '--writes', '--values', '--limit', '40']),
                  ('+8', ['field', '8', '--writes', '--values', '--limit', '40'])):
    look([tgt], canned())
    check('field target %s' % tgt, tuple(want) in CALLS, CALLS)
look(['g:0x839295C4+8'], canned())
check('field readers drop the stride rows', ('field', '8', '--global', '0x839295C4', '--reads', '--no-strides', '--limit', '40') in CALLS, CALLS)
look(['g:0x839295C4+8', '--limit', '5', '--depth', '2'], canned())
check('--limit and --depth 2 (stores)', ('field', '8', '--global', '0x839295C4', '--stores', '--limit', '5') in CALLS, CALLS)
look(['vt:0x82032830'], canned(), obj_verb=False)
check('object without q obj: struct + class', [c[0] for c in CALLS] == ['struct', 'class'] or sorted(c[0] for c in CALLS) == ['class', 'struct'], CALLS)
look(['vt:0x82032830'], canned(), obj_verb=True)
check('object with q obj: delegates', [c[0] for c in CALLS] == ['obj'], CALLS)
look(['g:0x839295C4'], canned(), obj_verb=False)
check('a global object: struct + the pach rows that fill it + its slots (S111 QMISS6; class takes a vtable)', sorted(c[0] for c in CALLS) == ['pach', 'slots', 'struct'], CALLS)
look([F, '--depth', '2'], canned())
check('--depth 2 adds callees and field fn', ('callees', F, '--depth', '2') in CALLS and ('field', 'fn', F) in CALLS, CALLS)

# 4b. S111 QMISS5: g:ADDR+OFF with no row rooted at the global (the object is the global's own address / a return value): the same offset on every root, and the
# absolute address, are asked too; a hit at the global itself keeps the plain two parts
def rooted_runner(rooted):
    def run(argv):
        CALLS.append(tuple(argv))
        if argv[0] == 'field' and '--global' in argv:
            return 0, ('-- 1 accesses in 1 functions\nsub_82000300  0x82000304  R w4 +8  root g:839295C4' if rooted else '-- 0 accesses in 0 functions')
        return 0, '-- 1 accesses in 1 functions\nsub_82000400  0x82000404  R w1 +8  root r:82000410'
    return run


rc, out = look(['g:0x839295C4+8'], rooted_runner(False))
# review S111 QMISS5: the fallback parts ask --no-strides (the writers part already printed the class stride rows: on +8 they came out twice, ~75 lines each)
check('g:ADDR+OFF with no row at the global: the any-root rows are shown (the old code printed 0 accesses only), without a second stride block',
      ('field', '8', '--no-strides', '--limit', '40') in CALLS and '== look: any-root' in out and 'root r:82000410' in out
      and ('field', str(0x839295C4 + 8), '--no-strides', '--limit', '40') in CALLS, (CALLS, out))
rc, out = look(['g:0x839295C4+8'], rooted_runner(True))
check('twin: a row at the global keeps the plain parts, no fallback asked', 'any-root' not in out and ('field', '8', '--no-strides', '--limit', '40') not in CALLS, (CALLS, out))
rc, out = look(['g:0x839295C4+8', '--plan'], rooted_runner(False))
check('--plan names the fallback parts', 'any-root' in out and 'absolute' in out, out)

# 5. errors
rc, out = look(['nosuchthing'], canned())
check('a target that is nothing: error, no part asked', rc == 2 and 'is not a function, field or object' in out and not CALLS, (rc, out))
for bad in (['--depth'], [F, '--json'], [F, '--bogus'], []):
    rc, out = look(bad, canned())
    check('bad arguments %s exit 2' % bad, rc == 2, (rc, out))
out_e, err_e = io.StringIO(), io.StringIO()
real_err, sys.stderr = sys.stderr, err_e
try:
    rc = qlook.main(['--depth'], None, resolve)
finally:
    sys.stderr = real_err
check('main prints q: MESSAGE on stderr, exit 2', rc == 2 and err_e.getvalue().startswith('q: '), err_e.getvalue())

# 6. the parts run at once, in print order, text never mixed
ACTIVE[:] = [0, 0]
THREADS.clear()
rc, out = look([F], canned(delay=0.15))
check('parts ran on several threads at once', len(THREADS) >= 4 and ACTIVE[1] >= 3, (len(THREADS), ACTIVE))
order = [ln.split(':')[1].split()[0] for ln in out.split('\n') if ln.startswith('== look: ')]
check('print order = plan order', order == ['fn', 'decomp', 'callers', 'callargs'], order)
rc2, out2 = look([F, '--serial'], canned())
check('--serial prints what the parallel run prints', rc2 == 0 and out2 == look([F], canned())[1], '')

# 7. one list of covered verbs
plans = []
for t in (F, 'sub_82000010+0x40', 'g:0x839295C4+8', 'vt:0x82032830', 'g:0x839295C4', '8@g:83930050'):
    plans.append(qlook.sections_for(qlook.classify(t, None, resolve), 3, None, obj_verb=True))
    plans.append(qlook.sections_for(qlook.classify(t, None, resolve), 3, None, obj_verb=False))
verbs = {s.argv[0] for p in plans for s in p}
check('every part verb is in COVERED_VERBS', verbs <= set(qlook.COVERED_VERBS), verbs - set(qlook.COVERED_VERBS))
import q_sequences  # noqa: E402
check('q_sequences counts exactly those verbs as covered', q_sequences.LOOK_COVERS == set(qlook.COVERED_VERBS) and q_sequences.covered('callers')
      and q_sequences.covered('vtable --of') and not q_sequences.covered('vtable --dump') and not q_sequences.covered('ours text') and q_sequences.covered('ours for sub_82000010')
      and q_sequences.covered('pach --holder') and not q_sequences.covered('pach --pac') and not q_sequences.covered('pach --shape'), '')
qlook.RUNNER[0] = qlook.real_runner


# 8. REAL
def realq(*args):
    r = subprocess.run([sys.executable, '-I', Q] + list(args), capture_output=True, text=True, encoding='utf-8', errors='replace', stdin=subprocess.DEVNULL, timeout=900)
    return r.returncode, r.stdout, r.stderr


rc, so, se = realq('look', 'sub_825CCFE0', '--where', r'^== look|no-colour|rope colour writer|callers: ')
if 'no index' in se or rc == 2 and 'index' in se:
    print('skip  real re-finds: no local index (%s)' % se.strip()[:100])
else:
    check('real: look sub_825CCFE0 exit 0 and its parts', rc == 0 and 'parts: fn decomp callers' in so, (rc, so[:300], se[:200]))
    check('real: the post draw\'s no-colour claim', 'rope colour writer sub_822A7F48 is not among its calls' in so, so[:600])
    check('real: the decomp part and the callers part', '== look: decomp  (q decomp sub_825CCFE0 --fields --callers 3)' in so and '== look: callers' in so, so[:600])
    check('real: --where line names the rest', 'the rest: q look sub_825CCFE0' in so, so[-200:])
    rc, so, se = realq('look', 'g:0x839295C4+8', '--where', r'^== look|sub_828AD5F8')
    check('real: a field\'s writer through the real q (G+8 = [0x839295C4]+8: set_word_8_to_1)', rc == 0 and 'sub_828AD5F8' in so and '== look: writers' in so, (rc, so[:300]))
    rc, so, se = realq('look', 'nosuchthing')
    check('real: a bad target exits 2 with q: on stderr', rc == 2 and se.startswith('q: '), (rc, se))
    rc1, s1, _ = realq('look', 'sub_825CCFE0', '--where', 'zzzzzzzz_nothing')
    rc2, s2, _ = realq('look', 'sub_825CCFE0', '--serial', '--where', 'zzzzzzzz_nothing')
    check('real: serial and parallel keep the same header lines', rc1 == 0 and s1.split('\n')[0] == s2.split('\n')[0] and 'parts: fn decomp' in s1, (s1[:200], s2[:200]))

print('qlook_selftest: %d failed' % len(fails) if fails else 'qlook_selftest: all ok')
sys.exit(1 if fails else 0)
