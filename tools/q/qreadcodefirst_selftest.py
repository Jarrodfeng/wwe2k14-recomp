"""Selftest of qreadcodefirst (S112 lane DEEPSHEET2): the code-first deep sheet.

    py -I tools/q/qreadcodefirst_selftest.py

A. compose() on a planted build text: the question line first, then the decomp block, then the facts; no stored reading, no `game names:` / `db names:` / `shapes:`
   line; the `fld` / `shape:` lines of a function with a decomp block are dropped, those of another function kept; strings / callers / callees / page / footer kept.
B. qreadissued: the block of a code-first sheet is split out by its position (deep read .. facts line); a token only the block holds is decomp-only, one the facts
   also hold is not; the offsets the OLD layout would have shown above the block (the fld line) are not in the rest any more, so they are distinctive.
C. qbatches: the codefirst kind splits by CODEFIRST_BUDGET (and a plain write_lists by BUDGET).
D. the old kind is unchanged without the flag (needs the real index; skipped without one): the same unit's sheet with and without code_first; the old one still has
   its stored `read:` line and no code-first head, the new one has the block first and no `read:` line; deep_issued records the code-first token set.
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qbatches  # noqa: E402
import qread  # noqa: E402
import qreadcodefirst  # noqa: E402
import qreadissued  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


BUILD = '\n'.join([
    '# unit 7  82000000..82000100  2 funcs  1 with a name',
    'game names: GameName_one',
    'db names: db_name_one',
    'gpu: 3 D3D calls (3 direct, 0 observed indirect, 0 static indirect) from 1 funcs, 2 distinct D3D funcs called',
    'page: render100_a',
    'shapes: 0 of 2 mechanical; no shape line = logic',
    'read: stored purpose of seven (high, opus, b1)',
    '  system: render100_a | because: stored because at +1504',
    '  also read: an older purpose (low, haiku, b0)',
    '82000000 400B 100i db big_func ; game Big',
    ' shape: logic (planted)',
    ' str 1: "/the/string"',
    ' in unit 82000040; outside 2: CallerName x1',
    ' out outside 1: calleeA_name_here',
    ' fld base: reads +1504 +1508 | other: writes +20',
    '82000040 100B 30i',
    ' shape: leaf (planted)',
    ' fld base2: reads +9000',
    'cannot see: 2 wide indirect sites',
])
DEEP = ('\ndeep read (mechanical pre-run of the 3 biggest functions):\n-- sub_82000000 (400 B)\n  sub_82000000  0x82000000  size 400\n'
        '  db: big_func [other, high]: Stores a float at r3+7777 earlier purpose text\n      labels: A big_func_a; B big_func_b (agree)\n'
        '  fields read:    [r30@82000010+1504] f32\n  calls:          sub_82000020 (calleeA_name_here) x1\n  constants:      4660\n  body:\n    bl decomp_only_callee_fn\n')


def main():
    t = qreadcodefirst.compose(7, BUILD, DEEP, {0x82000000})
    ls = t.split('\n')
    check(ls[0].startswith(qreadissued.CF_HEAD) and 'cite those offsets' in ls[0], 'A: line 1 is the question (what the functions DO, cite offsets / constants in because:)')
    i_deep = next(i for i, l in enumerate(ls) if l.startswith('deep read'))
    i_fact = next(i for i, l in enumerate(ls) if l.startswith(qreadissued.CF_FACTS))
    i_h = next(i for i, l in enumerate(ls) if l.startswith('82000000 400B'))
    check(i_deep < i_fact < i_h and i_deep <= 5, 'A: the decomp block comes first (line %d), then the facts line, then the function header lines' % i_deep)
    check(not any(l.startswith(('read: ', '  system:', '  also read:', 'game names:', 'db names:', 'shapes:')) for l in ls), 'A: no stored reading, no names / shapes summary line')
    check('stored because' not in t and 'stored purpose' not in t, 'A: no earlier reading text anywhere')
    check('earlier purpose text' not in t and 'labels:' not in t and '  fields read:' in t, "A: the decomp header's db: purpose line and its labels: continuation are dropped, the fields line stays")
    check(' fld base: reads +1504 +1508 | other: writes +20' not in t and ' shape: logic (planted)' not in t, 'A: fld / shape lines of the function WITH a decomp block are dropped')
    check(' fld base2: reads +9000' in t and ' shape: leaf (planted)' in t, 'A: fld / shape lines of a function without a block are kept (the decomp does not hold them)')
    check(' str 1: "/the/string"' in t and ' in unit 82000040; outside 2: CallerName x1' in t and ' out outside 1: calleeA_name_here' in t, 'A: strings, callers and callees by name are kept')
    check('page: render100_a' in ls and any(l.startswith('gpu: 3 D3D') for l in ls) and ls[-2].startswith('cannot see:'), 'A: page line, gpu line and the footer are kept (footer last)')
    toks = qreadissued.sheet_tokens(t)
    check('o:1504' in toks and 'n:decomp_only_callee_fn' in toks and 'c:4660' in toks, 'B: the block is found by position; its offset / callee / constant are decomp-only (got %s)' % toks)
    check('n:calleeA_name_here' not in toks, 'B: a callee name the facts repeat is not decomp-only')
    old = qreadissued.sheet_tokens(BUILD + DEEP)
    check('o:1504' not in old and 'o:1504' in toks, 'B: twin: in the old layout the fld line above the block hid +1504 (not decomp-only); code-first keeps it distinctive')
    mk = [('%d.txt\tunit %d' % (i, i), 10_000) for i in range(30)]
    with tempfile.TemporaryDirectory() as d:
        qbatches.write_lists(d, mk, say=False)
        a = len([n for n in os.listdir(d) if n.startswith('batch_list_')])
        qbatches.write_lists(d, mk, say=False, kind='codefirst')
        b = len([n for n in os.listdir(d) if n.startswith('batch_list_')])
    per = qbatches.CODEFIRST_BUDGET // 10_000
    check(a == 2 and b == -(-30 // per) and qbatches.CODEFIRST_BUDGET < qbatches.BUDGET, 'C: 30 sheets of 10 KB: %d batches by BUDGET, %d by CODEFIRST_BUDGET (%d a batch)' % (a, b, per))
    from qnames import INDEX_DB
    if not os.path.exists(INDEX_DB):
        print('SKIP  D (no index)')
    else:
        import qreadweak
        import qsheet
        import qunits
        tmp = tempfile.mkdtemp(prefix='qreadcf_t')
        db = os.path.join(tmp, 'read.s2.db')
        un = qunits.open_units()
        uid = un.execute('select unit_id from unit where n_funcs>2 order by unit_id limit 1').fetchone()[0]
        un.close()
        c = qread.open_rw(db)
        c.execute('insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) values (?,?,?,?,?,?,?,?,?,?,?)',
                  (uid, 'planted old purpose', 'high', 'planted old because', 'm', 0, 'x', 'opus-5.5', '2026-11-28 10:00:00', 'render100_a', ''))
        c.commit()
        c.close()
        oldrd = qread.READ_DB
        qread.READ_DB = db
        try:
            ctx = qsheet.Ctx()
            o1, o2 = os.path.join(tmp, 'old'), os.path.join(tmp, 'new')
            qreadweak.write([uid], o1, ctx, deep=2)
            qreadweak.write([uid], o2, ctx, deep=2, code_first=True)
            to = open(os.path.join(o1, '%d.txt' % uid), encoding='utf-8').read()
            tn = open(os.path.join(o2, '%d.txt' % uid), encoding='utf-8').read()
            c = qread.open_ro(db)
            iss = qreadissued.load(c)
            c.close()
        finally:
            qread.READ_DB = oldrd
        check(not to.startswith(qreadissued.CF_HEAD) and 'read: planted old purpose' in to and to.index('read: planted') < to.index('deep read'), 'D: without the flag the sheet is the old kind (stored reading above the block)')
        check(tn.startswith(qreadissued.CF_HEAD) and 'planted old' not in tn and tn.index('deep read') < tn.index(qreadissued.CF_FACTS), 'D: with the flag the block is first and the stored reading is not on the sheet')
        import qreadoutline     # S112 LISTINGTOPUP: the cut tails' branch outlines are new on the code-first sheet; the rest is compared
        import qsheetmap        # S112 SHEETFIX: so are the writes-by-condition, index and objects blocks
        core = qsheetmap.strip_blocks(qreadoutline.strip_outlines(tn))
        check(len(core) < len(to) + 1500, 'D: the code-first sheet (without its cut-tail outlines and SHEETFIX blocks) is not bigger than the old one by more than its question (%d vs %d bytes)'
              % (len(core), len(to)))
        check(uid in iss and any(tk == qreadissued.sheet_tokens(tn) for _at, tk in iss[uid]),'D: deep_issued holds the token set of the code-first block for the unit (%d tokens)' % len(iss.get(uid, [[0, []]])[0][1]))
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
