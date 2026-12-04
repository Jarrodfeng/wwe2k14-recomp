"""Selftest of qreadpartfit (S112 lane PARTOUTLINE): the part sheets of `q read pick --unread --code-first` carry the branch outline of every cut function.

    py -I tools/q/qreadpartfit_selftest.py

Planted (plain-string decomp blocks; qreadoutline.fetch_rows is replaced by planted rows, so neither the branch store nor a live q run is touched; no read store):
  A  qreadparts.part_text of a cut function and a whole one: the outline sits under the cut line (rows after the last shown offset), the whole function gets none;
     the planted twin (the same sheet with its outline stripped) fails the same check. On the code before PARTOUTLINE part_text has no outline: A fails.
  B  over the budget once the outline is in: the cut body shrinks (cut line rewritten, the in-all count kept, block_frac lower), the outline stays, the text fits.
  C  a budget nothing can meet: every cut body at the floor (min_body), every outline kept, the whole function untouched.
  E  a part already over the budget before its outline (qreadparts.group's lone function, a FULL_BODY block): not shrunk, the outline added.
  D  unit_parts with qreadparts.PART_BYTES lowered: the part's deep block fits it and still carries the outline; the planned reach is the share the sheet shows.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qreadcode  # noqa: E402
import qreadfunc  # noqa: E402
import qreadissued  # noqa: E402
import qreadoutline  # noqa: E402
import qreadpartfit  # noqa: E402
import qreadparts  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


BIG, SMALL = 0x1000, 0x2000
FN = 'sub_%08X' % BIG
SHOWN = 40
BLOCKS = {
    BIG: ['  sub_00001000  0x00001000  size 400', '  fields read:    [in_r3+10464] u32', '  body:']
         + ['    +%X  r11 = u32 [in_r3+%d]   // padding padding padding padding' % (4 * i, 10000 + i) for i in range(SHOWN)]
         + ['    ... 60 more body lines (100 in all): py tools\\q\\q.py decomp sub_00001000'],
    SMALL: ['  sub_00002000  0x00002000  size 40', '  body:', '    +0  r11 = u32 [in_r3+20470]', '    +4  return'],
}
ROWS = {FN: [{'at': '+%X' % (4 * i), 'kind': 'call' if i % 3 else 'store', 'text': 'sub_8200%04X()' % i, 'when': 'r3 != %d' % i} for i in range(100)]}
TABLE = [(BIG, 100, 'logic'), (SMALL, 10, 'logic')]
BASE = '# unit 1  2 funcs\npage: p\n' + ''.join('%08X %dB %di f_%d\n fld r3+4\n' % (a, n * 4, n, a) for a, n, _c in TABLE)


def blocks(a):
    return (BLOCKS[a], qreadfunc.block_frac(BLOCKS[a]))


def has_outline(text, fn):
    """the line under fn's cut line opens its branch outline, and the outline lists a row of the cut tail"""
    ls = text.split('\n')
    for i, ln in enumerate(ls):
        if qreadoutline.CUT.match(ln) and fn in ln:
            return i + 2 < len(ls) and ls[i + 1].lstrip().startswith(qreadoutline.OUTLINE + ' (q branches %s' % fn) and ls[i + 2].strip().startswith('+')
    return False


def deep_of(text):
    return qreadissued.split_sheet(text)[1]


def cut_line(text, fn):
    return [ln for ln in text.split('\n') if qreadoutline.CUT.match(ln) and fn in ln]


def main():
    real = qreadoutline.fetch_rows
    calls = []
    qreadoutline.fetch_rows = lambda fns: calls.append(list(fns)) or {f: ROWS[f] for f in fns if f in ROWS}
    try:
        # A. the part sheet carries the outline
        text = qreadparts.part_text(1, 1, 1, BASE, [BIG, SMALL], blocks, {BIG: 400, SMALL: 40})
        check(has_outline(text, FN), 'A part_text: the cut function carries its branch outline under its cut line')
        check('rows after +%X' % (4 * (SHOWN - 1)) in text and 'sub_8200%04X()' % SHOWN in text and 'sub_8200%04X()' % (SHOWN - 1) not in text,
              'A the outline starts after the last shown offset (+%X)' % (4 * (SHOWN - 1)))
        check(text.count(qreadoutline.OUTLINE) == 1, 'A the whole function gets no outline')
        check(calls == [[FN]], 'A the rows are fetched once, for the cut function only (got %s)' % calls)
        check(not has_outline(qreadoutline.strip_outlines(text), FN), 'A planted twin: the same sheet with its outline stripped fails the check')
        dl = deep_of(text)
        check(abs(qreadfunc.sheet_func_tokens(text)[BIG][1] - 0.4) < 1e-9, 'A within budget the body is not shrunk (frac 0.4)')
        # B. over budget once the outline is in (the part fits without it, as qreadparts.group made it): the body shrinks, the outline stays
        plain = '\n'.join(['-- sub_%08X (%d B)' % (a, n) for a, n in ((BIG, 400),)] + BLOCKS[BIG] + ['-- sub_%08X (40 B)' % SMALL] + BLOCKS[SMALL])
        budget = len(plain.encode('utf-8'))
        got = qreadpartfit.fit(plain, budget)
        cl = cut_line(got, FN)
        check(len(got.encode('utf-8')) <= budget and has_outline(got, FN), 'B over budget: the text fits (%d <= %d B) and the outline stays' % (len(got.encode('utf-8')), budget))
        check(len(cl) == 1 and '(100 in all)' in cl[0] and qreadfunc.block_frac(cl) < 0.4, 'B the cut line is rewritten: more lines cut, the in-all count kept (%s)' % cl)
        n_more = int(qreadpartfit.COUNTS.search(cl[0]).group(1)) if cl else 0
        check(sum(1 for ln in got.split('\n') if ln.startswith('    +') and 'padding' in ln) == 100 - n_more, 'B the shown body lines match the rewritten cut line')
        # C. nothing can meet the budget: bodies at the floor (min_body 38 of the 40 shown lines frees less than the outline adds), outlines kept
        tiny = qreadpartfit.fit(plain, budget, min_body=38)
        body = [ln for ln in tiny.split('\n') if ln.startswith('    +') and 'padding' in ln]
        check(len(tiny.encode('utf-8')) > budget and len(body) == 38 and has_outline(tiny, FN) and '    +4  return' in tiny,
              'C an impossible budget: the body at the floor, the sheet over budget, the outline kept, the whole function untouched')
        # E. a part already over the budget before its outline (group's lone function: a FULL_BODY block cut at 4000 lines) keeps its body: the old rule sent it whole
        lone = '\n'.join(['-- %s (400 B)' % FN] + BLOCKS[BIG])
        got_e = qreadpartfit.fit(lone, len(lone.encode('utf-8')) - 100)
        check(cut_line(got_e, FN) == [BLOCKS[BIG][-1]] and has_outline(got_e, FN),
              'E a part already over the budget before its outline is not shrunk: its cut line kept, the outline added (%s)' % cut_line(got_e, FN))
        # D. unit_parts under the part budget
        old = qreadparts.PART_BYTES
        try:
            qreadparts.PART_BYTES = len(dl.encode('utf-8')) - 800
            info = {}
            ps = qreadparts.unit_parts(1, TABLE, {}, qreadcode.TRIVIAL, blocks, BASE, per_part=3, share=1.0, info=info)
            d = deep_of(ps[0][1]) if ps else ''
            check(ps and len(d.encode('utf-8')) <= qreadparts.PART_BYTES + 200 and has_outline(ps[0][1], FN),
                  'D unit_parts: the part deep block fits PART_BYTES (%d B, budget %d) with the outline' % (len(d.encode('utf-8')), qreadparts.PART_BYTES))
            fr = qreadfunc.sheet_func_tokens(ps[0][1]) if ps else {}
            want = (100 * fr[BIG][1] + 10 * fr[SMALL][1]) / 110.0 if BIG in fr and SMALL in fr else -1.0
            check(BIG in fr and fr[BIG][1] < 0.4 and abs(info.get('reach', -2.0) - want) < 1e-9,
                  'D the planned reach (info, write\'s `capped`) is the share the shrunk sheet shows (%s), not the unshrunk block\'s 0.4 (got %s)' % (want, info.get('reach')))
        finally:
            qreadparts.PART_BYTES = old
    finally:
        qreadoutline.fetch_rows = real
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
