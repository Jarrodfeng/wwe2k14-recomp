r"""qhitrate (S112 step 4): does the library hold the ANSWERS of the frozen held-back renderer notes, with those notes hidden?

    py -I tools\q\qhitrate.py [--set held|built] [--misses N] [--json OUT]

Question kind served: all of them; this is the hit-rate test the remap is judged by (SESSION112_PLAN step 4), the upgrade of
qbrief_coverage's "lookups held" to "answers held". Written before the remap so the baseline is on record.

Hidden while measuring (guard rail 1): WWE_QROUTE_EXCLUDE = every held stem (tools\q\heldback_s112.json), so q fact drops each note's own
file, its lodged claim rows, and (S112) every page / db / summary chunk that cites it (tools\q\qholdout.py chunk_excluded).
A claim (a [C] row of the note: its lodged rows, else its own [C] lines, tools\q\qkinds.py claims_of) is
  KEYABLE  when it names a game address (sub_X / 0x82..83......);
  HELD     when one library chunk that is not hidden names one of its addresses AND
             - when the claim names a field offset (+N): one of those offsets, else
             - one of its other numbers (2+ digits), or 3 of its content words (5+ letters).
A note is ANSWERED when 2 of its first 3 keyable claims are held (its first one when it has only one); with none it is UNMEASURED.
Limits: a page written from a held note without citing it still counts (the fact is in the library either way); offsets are matched as
numbers, so "+18" in a listing reference can match a field +18.
"""
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import qheldback  # noqa: E402

RX_OFF = re.compile(r'(?<![\w.])\+(0x[0-9A-Fa-f]+|\d+)\b')
RX_NUM = re.compile(r'(?<![\w+.])(\d{2,})(?![\w.])')
RX_WORD = re.compile(r'[A-Za-z][A-Za-z_]{4,}')
GENERIC = {'which', 'there', 'their', 'these', 'those', 'where', 'while', 'every', 'other', 'before', 'after', 'about', 'calls', 'called',
           'function', 'functions', 'field', 'fields', 'value', 'values', 'reads', 'writes', 'stores', 'object', 'returns', 'through',
           'decomp', 'listing', 'claim', 'since', 'never', 'always', 'still', 'first', 'second', 'third', 'pointer', 'table', 'being'}


def offs(text):
    out = set()
    for m in RX_OFF.finditer(text):
        try:
            out.add(int(m.group(1), 0))
        except ValueError:
            pass
    return out


def nums(text):
    return {int(n) for n in RX_NUM.findall(text)}


def words(text):
    return {w.lower() for w in RX_WORD.findall(text)} - GENERIC


def addrs(text):
    return {int(a or b, 16) for a, b in qheldback.RX_ADDR.findall(text)}


class Library:
    def __init__(self):
        import qfact
        self.qfact = qfact
        self.con = qfact.connect()[0]
        self.cache = {}

    def chunks(self, addr):
        if addr not in self.cache:
            rows = self.qfact._run(self.con, 'addr%08x' % addr, None)
            self.cache[addr] = [(r['file'], r['text']) for r in rows]
        return self.cache[addr]

    def held(self, claim):
        A = addrs(claim)
        if not A:
            return None, None
        O, rest = offs(claim), claim
        K = nums(RX_OFF.sub(' ', re.sub(r'(?:sub_|0x)?8[23][0-9A-Fa-f]{6}', ' ', rest)))
        W = words(claim)
        for a in sorted(A):
            for f, t in self.chunks(a):
                if O:
                    if O & offs(t):
                        return True, f
                elif (K and K & nums(t)) or len(W & words(t)) >= 3:
                    return True, f
        return False, None


class FieldIndex:
    """S112: the second column. A claim the text library misses can still be ONE index lookup away: `q field OFF --func sub_X` answers
    "who reads / writes +OFF in sub_X" from fields.s2.db in seconds. A keyed claim (address + offset) is INDEX-HELD when the field index has a
    row of the function containing one of its addresses at one of its offsets. Reported apart from the library column, never added to it."""
    def __init__(self):
        import bisect
        import sqlite3
        idx = os.path.join(ROOT, 'out', 'harness', 'index')
        u = sqlite3.connect('file:%s?mode=ro' % os.path.join(idx, 'units.s1.db'), uri=True)
        self.starts = sorted(f for (f,) in u.execute('select func from units'))
        self.bisect = bisect.bisect_right
        self.f = sqlite3.connect('file:%s?mode=ro' % os.path.join(idx, 'fields.s2.db'), uri=True)
        self.cache = {}

    def func_of(self, a):
        i = self.bisect(self.starts, a) - 1
        return self.starts[i] if i >= 0 else None

    def held(self, claim):
        O = offs(claim)
        if not O:
            return False
        for a in addrs(claim):
            fn = self.func_of(a)
            if fn is None:
                continue
            if fn not in self.cache:
                self.cache[fn] = {o for (o,) in self.f.execute('select distinct off from rows where func=?', (fn,))}
            if O & self.cache[fn]:
                return True
        return False


def run(which, misses_n, out_json):
    frozen = json.load(open(qheldback.OUT, encoding='utf-8'))
    held_stems = sorted(n['stem'] for n in frozen['notes'] if n['set'] == 'held')
    os.environ['WWE_QROUTE_EXCLUDE'] = ','.join(held_stems) if which == 'held' else ','.join(
        sorted(n['stem'] for n in frozen['notes'] if n['set'] == which))
    import qkinds
    lib = Library()
    fidx = FieldIndex()
    t0 = time.time()
    rows, misses = [], []
    for n in frozen['notes']:
        if n['set'] != which:
            continue
        rel = n['note']
        sess, f = rel.split('/')[2], rel.split('/')[3]
        text = open(os.path.join(ROOT, rel), encoding='utf-8', errors='replace').read()
        claims = qkinds.claims_of(sess, f[:-3], text)
        res = []
        for c in claims:
            h, src = lib.held(c)
            if h is not None:
                res.append((c, h, src))
        first = res[:3]
        need = 1 if len(first) == 1 else 2
        state = 'UNMEASURED' if not first else ('ANSWERED' if sum(1 for _c, h, _s in first if h) >= need else 'MISSED')
        if state == 'MISSED' and sum(1 for c, h, _s in first if h or fidx.held(c)) >= need:
            state_idx = 'INDEX'
        else:
            state_idx = state
        rows.append({'note': rel, 'state': state, 'with_index': state_idx, 'keyable': len(res), 'held': sum(1 for _c, h, _s in res if h),
                     'first': [{'claim': c[:300], 'held': h, 'by': s and os.path.relpath(s, ROOT)} for c, h, s in first]})
        if state == 'MISSED':
            misses.append(rows[-1])
    dt = time.time() - t0
    st = {k: sum(1 for r in rows if r['state'] == k) for k in ('ANSWERED', 'MISSED', 'UNMEASURED')}
    kc = sum(r['keyable'] for r in rows)
    hc = sum(r['held'] for r in rows)
    meas = st['ANSWERED'] + st['MISSED']
    print('hit rate (%s set, %d notes, their notes + citations hidden): ANSWERED %d of %d measured (%.1f%%), MISSED %d, UNMEASURED %d; '
          'claims held %d of %d keyable (%.1f%%); %.1f s' % (which, len(rows), st['ANSWERED'], meas, 100.0 * st['ANSWERED'] / max(1, meas),
                                                            st['MISSED'], st['UNMEASURED'], hc, kc, 100.0 * hc / max(1, kc), dt))
    ni = sum(1 for r in rows if r['with_index'] == 'INDEX')
    print('  + one field-index lookup away (q field OFF --func sub_X): %d more -> %d of %d (%.1f%%), a separate column' % (
        ni, st['ANSWERED'] + ni, meas, 100.0 * (st['ANSWERED'] + ni) / max(1, meas)))
    for r in misses[:misses_n]:
        print('  MISSED %s' % r['note'])
        for x in r['first']:
            print('     %s %s' % ('held' if x['held'] else 'MISS', x['claim'][:180]))
    if out_json:
        with open(out_json, 'w', encoding='utf-8') as fh:
            json.dump(rows, fh, indent=1)
    return 0


def main(argv):
    which = argv[argv.index('--set') + 1] if '--set' in argv else 'held'
    n = int(argv[argv.index('--misses') + 1]) if '--misses' in argv else 0
    out = argv[argv.index('--json') + 1] if '--json' in argv else None
    return run(which, n, out)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
