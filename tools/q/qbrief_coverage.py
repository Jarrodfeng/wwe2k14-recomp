r"""Pack coverage of q brief (S111 BRIEFSCREEN, LEANDESIGN Question 4): the zero-token guard for a tool change.

    py -I tools\q\qbrief_selftest.py --coverage [NOTE.md | NAME ...]

For each probe note (default: the ten notes of 2026-11-29 in docs\research\s111) the question is its heading plus its `Question` paragraph; `q brief`
plans its calls for that text (the PLAN, nothing is run: no load); the note's `What I read` section is parsed into the q calls the probe made
(verb + target: decomp, asm, vtable, words, look, tables, callargs, callers, field, fn, obj, class, str, addr, unitfacts, read, screens, asset ...;
`show` file reads, doc paths and `py -I tools\...` helpers are not counted). A call is HELD when the plan has the same verb on the same target
(decomp sub_X --range ... is held by decomp sub_X; vtable ADDR --dump by vtable --dump ADDR; screens by the screen name). Printed per note: calls
in What I read, calls held, share; then the total. A tool change is kept only when the total goes up.
Limit: the follow-up calls the lead decomps ask for (QBRIEF3: a small callee, an indexed table) are known only after a real run, so they are not counted.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DEFAULT = ('CREATEINPUT', 'CREATEINARENA', 'CREATEINSTORY', 'CREATEIN_MOVES', 'CREATEIN_THREADS', 'CASTABS', 'COLORCURSOR', 'LAYOUTANCHOR', 'LBRBTABS', 'MOUSENATIVE')
NOTE_DIRS = (os.path.join(ROOT, 'docs', 'research', 's111'), r'C:\Users\Jarrod\wwe2k14-recomp\docs\research\s111')   # untracked notes live in the main checkout
VERBS = ('decomp', 'asm', 'vtable', 'words', 'look', 'tables', 'callargs', 'callers', 'field', 'fn', 'obj', 'class', 'str', 'addr', 'unitfacts', 'read',
         'screens', 'asset', 'when', 'consumers', 'struct', 'text', 'fact', 'find')
IGNORED = ('show', 'py', 'ours', 'docs', 'offline')
RE_TARGET = re.compile(r'sub_[0-9A-Fa-f]{8}|(?:vt:|g:)?0x[0-9A-Fa-f]+|\b\d+\b')


def find_note(name):
    if os.path.isfile(name):
        return name
    base = name if name.lower().endswith('.md') else name + '.md'
    for d in NOTE_DIRS:
        p = os.path.join(d, base)
        if os.path.isfile(p):
            return p
    raise SystemExit('coverage: no note %s' % name)


def question_of(text):
    """the heading + the `Question` paragraph (up to the blank line)"""
    lines = text.splitlines()
    out = [lines[0].lstrip('# ').strip()] if lines else []
    for i, ln in enumerate(lines):
        if re.match(r'(?:Lane \S+.*?)?Question\b', ln) or ' Question:' in ln or ln.startswith('Question'):
            j = i
            while j < len(lines) and lines[j].strip():
                out.append(lines[j])
                j += 1
            break
    return ' '.join(out)


def read_section(text):
    lines = text.splitlines()
    for i, ln in enumerate(lines):
        if ln.startswith('## What I read'):
            body = []
            for x in lines[i + 1:]:
                if x.startswith('## '):
                    break
                if not x.strip():
                    if body:
                        break
                    continue
                body.append(x)
            return body
    return []


def target_of(verb, el):
    if verb == 'screens':
        m = re.search(r'--(?:screen|input)\s+(\S+)', el)
        return m.group(1).lower() if m else None
    el = re.sub(r'--(?:range|slots|rows|hit|where)\s+\S+|--\S+', ' ', el)     # options (and the value of the ones that take one) are not targets
    m = RE_TARGET.search(el)
    return m.group(0).lower() if m else None


def calls_read(body):
    """-> [(verb, target)] of the q calls in the What I read lines"""
    segs = []
    for raw in body:
        ln = re.sub(r'^\s*[-*]\s+', '', raw) if raw.lstrip().startswith(('- ', '* ')) else raw
        cont = raw[:1].isspace() and not raw.lstrip().startswith(('- ', '* '))
        ln = ln.replace('`', '')
        if cont and segs:
            segs[-1] += ' ' + ln.strip()
        else:
            segs.append(ln.strip())
    out = []
    for seg in segs:
        seg = re.sub(r'"[^"]*"|\([^)]*\)', ' ', seg)
        verb = None
        for piece in seg.split(';'):
            piece = piece.strip()
            w = piece.split(None, 1)
            if w and (w[0] in VERBS or w[0] in IGNORED):
                verb = w[0]
            if verb is None or verb in IGNORED:
                continue
            for el in re.split(r',|\s/\s', piece):
                t = target_of(verb, el)
                if t and (verb, t) not in out:
                    out.append((verb, t))
    return out


def plan_keys(plan_calls):
    """-> set of (verb, target) the plan holds; plan_calls: argv lists of qbrief.plan"""
    keys = set()
    for _t, av in plan_calls:
        a = av[3:] if len(av) > 3 and av[2].endswith('q.py') else []
        if not a or a[0] not in VERBS:
            continue
        verb = a[0]
        t = target_of(verb, ' '.join(a[1:]))
        if t:
            keys.add((verb, t))
    return keys


def run(names, qbrief):
    held_all = read_all = 0
    print('pack coverage (plan only, nothing run): note -> What I read calls / held / share')
    for n in names:
        p = find_note(n)
        with open(p, encoding='utf-8', errors='replace') as f:
            text = f.read()
        want = calls_read(read_section(text))
        L, _unc = qbrief.extract(question_of(text))
        keys = plan_keys(qbrief.plan(L))
        got = [c for c in want if c in keys]
        read_all += len(want)
        held_all += len(got)
        print('  %-18s %3d read %3d held %5.1f%%' % (os.path.splitext(os.path.basename(p))[0], len(want), len(got), 100.0 * len(got) / len(want) if want else 0.0))
    print('total: %d calls in What I read, %d held by the pack, %.1f%%' % (read_all, held_all, 100.0 * held_all / read_all if read_all else 0.0))
    return 0
