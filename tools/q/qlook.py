"""q look TARGET [--depth N] [--limit N] [--serial] [--plan] [--where REGEX [--context N]]   (S111 QLOOK): the first call on any new function / field / object.

Probes asked a function's questions one reply at a time (decomp -> callers -> field writers -> vtable -> fact: tools\\harness\\q_sequences.py mined 4771 such
runs in the S110 / S111 transcripts; each reply costs ~13 s and a reasoning step). `q look` answers them in ONE call, every part the existing verb's own output
(no new reader), the independent parts in parallel (a thread per part, each running its own q.py process; a part that must wait for another, callargs after callers, waits on it).

TARGET
  sub_X | 0xADDR | a db / mapped name   a function: fn (db name, claims, docs, callers, callees), decomp --fields, callers (+ callargs of r3-r6 when
                                        there are few callers and some pass a constant), vtable --of, tables, gstate, fact.   A part with nothing to show
                                        (no vtable slot, no dispatch table, no render-state call, no fact) is left out and named in the header line.
  sub_X+OFF                             the same + the asm window at that offset
  g:ADDR+OFF | vt:ADDR+OFF | OFF@ROOT | OFF@type:T | +OFF     a field: its writers (with the stored values and the co-stored fields) and its readers,
                                        the stride rows (base + K + stride*index) the field index does not model.  g:ADDR = the object the global word ADDR
                                        points to; OFF@ROOT = a root as the field index prints it (a0, g:83930050, p(a0,8)); +OFF = any object (long!)
  vt:ADDR | 0xVTABLE | g:ADDR | ctor:sub_X   an object: `q obj` when the tip has it, else `struct` + `class`; g:ADDR also `q slots` when the global points at a table the code
                                        indexes by a constant: the slots, each with its writers (interrupt callbacks too) and readers (S111 QMISS6)
g:ADDR+OFF and OFF@g:ADDR also ask `q gfield` (the global-rooted part: r = [ADDR], then +OFF; the writers / readers of [[ADDR]+OFF] the field index cannot type, S111 QMISS7).
g:ADDR+OFF finding no row rooted at that global in writers AND readers also asks the same offset on every root (any-root) and the absolute address ADDR+OFF (absolute).
--depth 2 adds: callees --depth 2, field fn (a function); field --stores (a field); --depth 3 callees --depth 3.
--limit N caps the rows of the field parts (default 40; none under --where, the filter is the cut).  --serial runs the parts one after the other.
--plan prints the questions it would ask and runs none.  The output obeys --where like any verb (each part's `== look: NAME` header line is always kept).
Covers (the sequences it replaces, tools\\harness\\q_sequences.py): COVERED_VERBS below.
"""
import concurrent.futures
import os
import re
import subprocess
import sys

CAP_CALLARGS_SITES = 12          # callargs runs only when the callers are this few (it walks every site: 45 s cold at 17 sites)
FIELD_LIMIT = 40

# the verbs whose questions a look call answers (q_sequences.py counts a run of these as saved replies)
COVERED_VERBS = ('fn', 'db', 'decomp', 'callers', 'callees', 'callargs', 'vtable', 'tables', 'gstate', 'fact', 'field', 'gfield', 'struct', 'class', 'obj', 'asm', 'pach', 'slots', 'ours')


class LookError(Exception):
    pass


class Section:
    """one part of a look: name, the q question (argv) it asks, a keep() filter (text -> the text to print, or None = nothing to show), min depth"""

    def __init__(self, name, argv, keep=None, depth=1, after=None):
        self.name, self.argv, self.keep, self.depth, self.after = name, argv, keep, depth, after


# ---- keep filters: None = the part has nothing to show (left out, named in the header) -----------------------------------------------------------------

def keep_vtable(t):
    return None if re.search(r': 0 data word', t) else t


def keep_tables(t):
    return None if re.search(r': 0 dispatch structures', t) else t


def keep_gstate(t):
    return None if re.search(r': 0 set, 0 restore', t) else t


def keep_fact(t):
    return t if re.search(r'^\s*1\. ', t, re.M) else None


def keep_ours(t):
    """S111 OURSFOR: our code's sites on this function (q ours for); a function nothing of ours hooks, reads from, follows or cites has nothing to show"""
    return t if re.search(r'^ours for .*: [1-9]\d* sites', t, re.M) else None


CONST_ARG = re.compile(r'\br[3-6]=(?:0x[0-9A-Fa-f]+|-?\d+)(?=\s|$)')


def keep_callargs(t):
    """the call sites that pass a constant in r3-r6 (the part exists to show those); None when none does"""
    lines = t.split('\n')
    head = lines[0] if lines else ''
    rows = []
    i = 1
    while i < len(lines):
        ln = lines[i]
        if ln.startswith('  0x') and CONST_ARG.search(ln):
            rows.append(ln)
            if i + 1 < len(lines) and lines[i + 1].startswith('      guards:'):
                rows.append(lines[i + 1])
        i += 1
    if not rows:
        return None
    return head + '\n' + '\n'.join(rows) + '\n  (only the sites that pass a constant; all: q callargs ... r3 r4 r5 r6)'


# ---- the plans ------------------------------------------------------------------------------------------------------------------------------------

def function_sections(f, depth):
    s = [
        Section('fn', ['fn', f]),
        Section('decomp', ['decomp', f, '--fields', '--callers', '3']),
        Section('callers', ['callers', f]),
        Section('callargs', ['callargs', f, 'r3', 'r4', 'r5', 'r6'], keep_callargs, after='callers'),
        Section('vtable', ['vtable', '--of', f], keep_vtable),
        Section('tables', ['tables', f], keep_tables),
        Section('gstate', ['gstate', f], keep_gstate),
        Section('fact', ['fact', f, '--limit', '5'], keep_fact),
        Section('ours', ['ours', 'for', f, '--per-unit', '10'], keep_ours),
    ]
    return s


def function_deeper(f, depth):
    s = []
    if depth >= 2:
        s += [Section('callees', ['callees', f, '--depth', '3' if depth >= 3 else '2'], depth=2),
              Section('field-fn', ['field', 'fn', f], depth=2)]
    return s


def keep_gfield(t):
    return None if re.search(r'-- 0 accesses', t) else t


def field_sections(off, flt, depth, limit, gword=None):
    lim = ['--limit', str(limit)] if limit else []
    s = [Section('writers', ['field', str(off)] + flt + ['--writes', '--values'] + lim),
         Section('readers', ['field', str(off)] + flt + ['--reads', '--no-strides'] + lim)]
    if gword is not None:         # S111 QMISS7: the field of the object the global word POINTS TO, found by following the load (the field index types / merges it)
        s.append(Section('global-rooted', ['gfield', 'g:0x%08X' % gword, str(off)] + lim, keep_gfield))
    if depth >= 2:
        s.append(Section('stores', ['field', str(off)] + flt + ['--stores'] + lim, depth=2))
    return s


def keep_pach(t):
    return None if re.search(r'no row matches', t) else t


def keep_slots(t):
    """S111 QMISS6: the slot layout of a table pointer (q slots); a global that is no indexed table (or too many holders to walk) has nothing to show"""
    return None if re.search(r'no slot-indexed access|: skipped:', t) else t


def fallback_sections(tgt, limit):
    """S111 QMISS5: `g:ADDR+OFF` asks for the rows whose root is the pointer stored at the global word ADDR. An object that is the global's ADDRESS (a static block,
    `q field` root K) or arrives as a return value (r:SITE) / an argument has no such row: when both parts found nothing, the same offset on every root, and the absolute
    address ADDR+OFF (root K), are asked too."""
    if tgt.get('g') is None:
        return []
    lim = ['--limit', str(limit)] if limit else []
    return [Section('any-root', ['field', str(tgt['off']), '--no-strides'] + lim), Section('absolute', ['field', str(tgt['g'] + tgt['off']), '--no-strides'] + lim)]


def object_sections(spec, has_obj):
    if has_obj:
        s = [Section('obj', ['obj', spec])]
    else:
        s = [Section('struct', ['struct', spec])]
        if not spec.startswith('g:'):
            s.append(Section('class', ['class', spec]))
    if re.match(r'^(?:g:)?(?:0x)?[0-9A-Fa-f]{8}$', spec):      # S111 PACHTABLE: the pac leaf row whose handler fills this global
        s.append(Section('pach', ['pach', '--holder', spec], keep_pach))
    if re.match(r'^g:(?:0x)?[0-9A-Fa-f]{8}$', spec):          # S111 QMISS6: a table the callers index by a constant: its slots, each with writers and readers
        s.append(Section('slots', ['slots', spec], keep_slots))
    return s


# ---- the target ------------------------------------------------------------------------------------------------------------------------------------

HEX8 = r'(?:0x)?([0-9A-Fa-f]{8})'
RX_G_FIELD = re.compile(r'^g:' + HEX8 + r'\+(0x[0-9A-Fa-f]+|\d+)$')
RX_VT_FIELD = re.compile(r'^(?:vt|vtable):' + HEX8 + r'\+(0x[0-9A-Fa-f]+|\d+)$')
RX_ROOT_FIELD = re.compile(r'^(0x[0-9A-Fa-f]+|\d+)@(.+)$')
RX_BARE_FIELD = re.compile(r'^(?:\+|field:)(0x[0-9A-Fa-f]+|\d+)$')
RX_OBJECT = re.compile(r'^(?:(?:vt|vtable):' + HEX8 + r'|g:' + HEX8 + r'|ctor:sub_[0-9A-Fa-f]{8})$')
RX_SITE = re.compile(r'^((?:sub_|0x)?[0-9A-Fa-f]{8})\+(0x[0-9A-Fa-f]+)$')


def classify(arg, con, resolve):
    """-> dict(kind = 'field' | 'object' | 'function', ...); LookError on a target that is none of them"""
    m = RX_G_FIELD.match(arg)
    if m:
        return {'kind': 'field', 'off': int(m.group(2), 0), 'flt': ['--global', '0x' + m.group(1).upper()], 'label': 'g:0x%s+%d' % (m.group(1).upper(), int(m.group(2), 0)),
                'g': int(m.group(1), 16)}
    m = RX_VT_FIELD.match(arg)
    if m:
        return {'kind': 'field', 'off': int(m.group(2), 0), 'flt': ['--vtable', '0x' + m.group(1).upper()], 'label': 'vt:0x%s+%d' % (m.group(1).upper(), int(m.group(2), 0))}
    m = RX_ROOT_FIELD.match(arg)
    if m:
        root = m.group(2)
        gm = re.fullmatch(r'g:' + HEX8, root)
        if gm:       # the field index prints a global root as g:83930050 (no 0x); `g:0x...` named no root at all
            return {'kind': 'field', 'off': int(m.group(1), 0), 'flt': ['--root-name', 'g:' + gm.group(1).upper()], 'label': '%d@%s' % (int(m.group(1), 0), root),
                    'gword': int(gm.group(1), 16)}
        flt = ['--type', root[5:]] if root.startswith('type:') else ['--root-name', root]
        return {'kind': 'field', 'off': int(m.group(1), 0), 'flt': flt, 'label': '%d@%s' % (int(m.group(1), 0), root)}
    m = RX_BARE_FIELD.match(arg)
    if m:
        return {'kind': 'field', 'off': int(m.group(1), 0), 'flt': [], 'label': '+%d (any object)' % int(m.group(1), 0)}
    if RX_OBJECT.match(arg):
        return {'kind': 'object', 'spec': arg, 'label': arg}
    site = None
    m = RX_SITE.match(arg)
    if m:
        arg, site = m.group(1), m.group(2)
    try:
        a, note = resolve(con, arg)
    except Exception as e:                                  # QError
        if re.fullmatch(r'0x[0-9A-Fa-f]{8}', arg):          # not a function: a vtable / global data address = an object
            return {'kind': 'object', 'spec': arg, 'label': arg}
        raise LookError(f'{arg!r} is not a function, field or object: {e}. Targets: sub_X | 0xADDR | name | sub_X+OFF | g:ADDR+OFF | vt:ADDR+OFF | OFF@ROOT | vt:ADDR | g:ADDR | ctor:sub_X (q look -h)')
    f = 'sub_%08X' % a
    return {'kind': 'function', 'f': f, 'site': site, 'label': f + (' (%s)' % note if note else ''), 'note': note}


# ---- running ---------------------------------------------------------------------------------------------------------------------------------------

HERE = os.path.dirname(os.path.abspath(__file__))
Q_PY = os.path.join(HERE, 'q.py')


def real_runner(argv):
    """-> (exit code, text): one q question as its own `q.py` process, stdout + stderr merged. Not in-process threads: verbs swap sys.stdout
    (contextlib.redirect_stdout in qwhen / qreadsys / q.py's own find), which eats another thread's output (measured: `fn` came back empty)."""
    try:
        env = dict(os.environ)
        if where_active():      # S111 SILENTCUT: look's own --where is the cut: the part's process lifts its row caps too (q.py main reads WWE_Q_LIFT)
            env['WWE_Q_LIFT'] = '1'
        r = subprocess.run([sys.executable, '-I', Q_PY] + list(argv), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                           encoding='utf-8', errors='replace', env=env)
    except OSError as e:
        return 3, f'internal error: cannot start q: {e}\n'
    return r.returncode, r.stdout


RUNNER = [real_runner]            # the selftest plants its own


def run_sections(sections, serial=False):
    """-> {name: (rc, text)}"""
    out = {}

    import qblind

    def work(sec, futs):
        if qblind.on() and qblind.allowed(sec.argv) is not None:      # S115 QBLIND: under the blind switch only the allowed verbs' parts run (tools\q\qblind.py ALLOW)
            return (-1, '%s: skipped (blind: %s is not a game-code verb)' % (sec.name, sec.argv[0]))
        if sec.after and sec.after in futs:
            rc0, t0 = futs[sec.after].result()
            n = re.search(r':\s*(\d+) (?:direct )?call sites', t0)
            if rc0 != 0 or not n or int(n.group(1)) > CAP_CALLARGS_SITES:
                why = 'callers failed' if rc0 != 0 or not n else '%s call sites > %d: run q callargs %s r3 r4 r5 r6 yourself' % (n.group(1), CAP_CALLARGS_SITES, sec.argv[1])
                return (-1, '%s: skipped (%s)' % (sec.name, why))
        return RUNNER[0](sec.argv)

    class _Done:
        def __init__(self, v):
            self.v = v

        def result(self):
            return self.v

    if serial:
        futs = {}
        for sec in sections:
            futs[sec.name] = _Done(work(sec, futs))
        return {k: v.result() for k, v in futs.items()}
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(2, len(sections))) as ex:
        futs = {}
        for sec in sections:
            futs[sec.name] = ex.submit(work, sec, futs)
        for k, v in futs.items():
            out[k] = v.result()
    return out



def has_obj_verb():
    try:
        import qverbs
        return any(e['name'] == 'obj' for e in qverbs.load()[0])
    except Exception:
        return False


def where_active():
    try:
        import qwhere
        return qwhere.active()
    except Exception:
        return False


def qshow(argv):
    return 'q ' + ' '.join(argv)


def parse_args(argv):
    target, depth, limit, serial, plan = None, 1, None, False, False
    i = 0
    while i < len(argv):
        a = argv[i]
        if a in ('--depth', '--limit'):
            if i + 1 >= len(argv) or not argv[i + 1].isdigit():
                raise LookError(f'{a} wants a number')
            if a == '--depth':
                depth = int(argv[i + 1])
            else:
                limit = int(argv[i + 1])
            i += 2
        elif a == '--serial':
            serial = True
            i += 1
        elif a == '--plan':
            plan = True
            i += 1
        elif a == '--json':
            raise LookError('--json is not offered: the parts are different verbs; ask each with --json, or use --where')
        elif a.startswith('--'):
            raise LookError(f'unknown option {a} (q look -h)')
        elif target is None:
            target = a
            i += 1
        else:
            raise LookError(f'one target only, got {target!r} and {a!r}')
    if target is None:
        raise LookError('a target is needed: q look sub_X | g:ADDR+OFF | OFF@ROOT | vt:ADDR (q look -h)')
    return target, depth, limit, serial, plan


def sections_for(tgt, depth, limit, obj_verb=None, base=None):
    """the parts to run, in print order; `base` (the selftest's twin) replaces the function part list"""
    if tgt['kind'] == 'function':
        f = tgt['f']
        s = list(base) if base is not None else function_sections(f, depth)
        if tgt.get('site'):
            s.append(Section('asm', ['asm', f + '+' + tgt['site']]))
        s += function_deeper(f, depth)
        return s
    if tgt['kind'] == 'field':
        lim = limit if limit is not None else (0 if where_active() else FIELD_LIMIT)
        return field_sections(tgt['off'], tgt['flt'], depth, lim, tgt.get('g', tgt.get('gword')))
    return object_sections(tgt['spec'], has_obj_verb() if obj_verb is None else obj_verb)


def look(argv, con, resolve, base=None, obj_verb=None, out=None):
    out = out or sys.stdout
    target, depth, limit, serial, plan = parse_args(argv)
    tgt = classify(target, con, resolve)
    secs = sections_for(tgt, depth, limit, obj_verb, base)
    secs = [s for s in secs if s.depth <= max(depth, 1)]
    if plan:
        print('look %s: %s, depth %d; %d parts' % (tgt['label'], tgt['kind'], depth, len(secs)), file=out)
        for s in secs:
            print('  %-14s %s%s' % (s.name, qshow(s.argv), '   (after %s; only when few callers)' % s.after if s.after else ''), file=out)
        for s in fallback_sections(tgt, 0) if tgt['kind'] == 'field' else []:
            print('  %-14s %s   (only when writers and readers both found 0 accesses)' % (s.name, qshow(s.argv)), file=out)
        return 0
    res = run_sections(secs, serial)
    if tgt['kind'] == 'field' and tgt.get('g') is not None and all(res[n][0] == 0 and '-- 0 accesses' in res[n][1] for n in ('writers', 'readers') if n in res):
        lim = limit if limit is not None else (0 if where_active() else FIELD_LIMIT)
        extra = fallback_sections(tgt, lim)
        res.update(run_sections(extra, serial))
        secs = secs + extra
    shown, left, failed = [], [], []
    body = []
    for s in secs:
        rc, text = res[s.name]
        text = text.rstrip('\n')
        if rc == -1:
            left.append('%s (%s)' % (s.name, text.split('(', 1)[1].rstrip(')') if '(' in text else 'skipped'))
            continue
        if rc != 0:
            failed.append('%s (exit %d)' % (s.name, rc))
            body.append('== look: %s  (%s)  exit %d' % (s.name, qshow(s.argv), rc))
            body.append(text)
            continue
        kept = s.keep(text) if s.keep else text
        if s.name in ('any-root', 'absolute') and '-- 0 accesses' in text:
            kept = None
        elif s.name == 'any-root' and kept is not None:
            kept = ('(no row is rooted at the pointer stored at the global word: the same offset on EVERY root; the object may be the global\'s own address, '
                    'a return value r:SITE or an argument aN)\n' + kept)
        if kept is None:
            left.append('%s (nothing)' % s.name)
            continue
        shown.append(s.name)
        body.append('== look: %s  (%s)' % (s.name, qshow(s.argv)))
        body.append(kept.rstrip('\n'))
    head = '== look %s  [%s, depth %d]  parts: %s' % (tgt['label'], tgt['kind'], depth, ' '.join(shown) or 'none')
    if left:
        head += '; left out: ' + ', '.join(left)
    if failed:
        head += '; FAILED: ' + ', '.join(failed)
    print(head, file=out)
    for ln in body:
        print(ln, file=out)
    print('look: %d parts shown, %d left out%s; each part is one q verb: ask it alone for more (--where REGEX [--context N] narrows this whole output)'
          % (len(shown), len(left), ', %d failed' % len(failed) if failed else ''), file=out)
    return 0 if shown else 2


def main(argv, con, resolve):
    if argv and argv[0] in ('-h', '--help'):
        print(__doc__)
        return 0
    try:
        return look(argv, con, resolve)
    except LookError as e:
        print(f'q: {e}', file=sys.stderr)
        return 2
