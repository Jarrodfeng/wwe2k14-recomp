"""Selftest of qreadrole_names (S112 lane ROLESHEET3): the page's NAME on a role sheet.

    py -I tools/q/qreadrole_names_selftest.py

Planted listings only (qdecomp.Insn-like tuples, no index, no image):
  factory   a compare (lis/addi r4,<name>; bl strcmp; cmpwi; bne; li; bl alloc; ...; bl CTOR) gives the name for the constructor call; the same call with NO compare before it
            gives nothing; a compare in the PREVIOUS block (a `b` between) gives nothing; the nearest of two compares wins; a bl to a non-compare function is not a compare.
  tables    a table of 3 consecutive text ids at an lis/addi base resolves; a lone id-looking word (33825 = 0x8421, a bit mask) does not; a run of one id then a non-id does not;
            a table of one repeated id does not; a table read through `lis` + a load with displacement resolves.
  compose   line 1 of the role sheet says the page's name is the subject; the two sections print `table 0xADDR` and `<- factory after comparing "name"`.
Every twin fails on the code before ROLESHEET3: qreadrole_names does not exist and the question has no page-name instruction.
"""
import collections
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qreadrole  # noqa: E402
import qreadrole_names as N  # noqa: E402

Insn = collections.namedtuple('Insn', 'addr mn ops')
fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


def listing(rows, base=0x82B12BB0):
    return [Insn(base + 4 * i, mn, ops) for i, (mn, ops) in enumerate(rows)]


STRCMP, ALLOC, CTOR = 0x82C34B88, 0x82250050, 0x82B1B0C0
STR = {0x82062314: 'Gameplay_Visual_Presentation', 0x82062300: 'Other_Page'}


def is_cmp(a):
    return a == STRCMP


def compare_block(hi, lo, call, lead=()):
    return list(lead) + [('lis', 'r11,%d' % hi), ('mr', 'r3,r30'), ('addi', 'r4,r11,%d' % lo), ('bl', '0x%08X' % STRCMP), ('cmpwi', 'cr6,r3,0'), ('bne', 'cr6,0x82b12c04'),
                         ('li', 'r3,168'), ('bl', '0x%08X' % ALLOC), ('cmplwi', 'cr6,r3,0'), ('beq', 'cr6,0x82b12e28'), ('mr', 'r4,r31'), ('bl', '0x%08X' % call), ('b', '0x82b12e2c')]


def sites_of(ins, callee):
    return [(0x82B127D0, i.addr, callee) for i in ins if i.mn == 'bl' and int(i.ops, 16) == callee]


def main():
    # ---- factory
    ins = listing(compare_block(-32250, 8980, CTOR))        # 0x82060000 + 8980 = 0x82062314
    got = N.named_builds(sites_of(ins, CTOR), lambda f: ins, is_cmp, STR.get)
    check(got == [(CTOR, 0x82B127D0, 'Gameplay_Visual_Presentation', 1)], 'factory: compare then call gives the page name (got %s)' % got)
    nocmp = listing([('li', 'r3,168'), ('bl', '0x%08X' % ALLOC), ('mr', 'r4,r31'), ('bl', '0x%08X' % CTOR), ('b', '0x82b12e2c')])
    check(N.named_builds(sites_of(nocmp, CTOR), lambda f: nocmp, is_cmp, STR.get) == [], 'factory: a call with no compare before it gives nothing')
    prev = listing(compare_block(-32250, 8980, 0x82B1BDC0) + [('mr', 'r4,r31'), ('bl', '0x%08X' % CTOR)])
    check(N.named_builds(sites_of(prev, CTOR), lambda f: prev, is_cmp, STR.get) == [], 'factory: a compare in the previous block (a `b` between) gives nothing')
    two = listing(compare_block(-32250, 8960, 0x82B1BDC0)[:-1] + compare_block(-32250, 8980, CTOR))
    got = N.named_builds(sites_of(two, CTOR), lambda f: two, is_cmp, STR.get)
    check([g[2] for g in got] == ['Gameplay_Visual_Presentation'], 'factory: the NEAREST compare names the call (got %s)' % got)
    other = listing(compare_block(-32250, 8980, CTOR))
    check(N.named_builds(sites_of(other, CTOR), lambda f: other, lambda a: False, STR.get) == [], 'factory: a bl to a function that is no string compare is not a compare')
    check(N.named_builds(sites_of(ins, CTOR), lambda f: ins, is_cmp, lambda a: None) == [], 'factory: an address that is no string gives nothing')
    far = listing(compare_block(-32250, 8980, CTOR, lead=()))
    far = far[:7] + [Insn(0, 'nop', '')] * 20 + far[7:]
    far = [Insn(0x82B12BB0 + 4 * i, x.mn, x.ops) for i, x in enumerate(far)]
    check(N.named_builds(sites_of(far, CTOR), lambda f: far, is_cmp, STR.get) == [], 'factory: a compare more than %d instructions before the call is not read' % N.MAX_BACK)

    # ---- tables
    texts = {2001: 'ON', 2002: 'OFF', 2003: 'AUTO', 33825: 'a stray id'}
    image = {0x82010000: [2001, 2002, 2003, 7], 0x82020000: [33825, 5, 6], 0x82030000: [2001, 99999], 0x82040000: [2001, 2001, 2001], 0x82050000: [2002, 2003, 0]}

    def words_at(a):
        for b, ws in image.items():
            if b <= a < b + 4 * len(ws):
                return ws[(a - b) // 4]
        return None
    fn = {0x1000: listing([('lis', 'r11,%d' % (0x8201 - 0x10000)), ('addi', 'r11,r11,0'), ('slwi', 'r10,r3,2'), ('lwzx', 'r3,r11,r10')]),
          0x2000: listing([('lis', 'r11,%d' % (0x8202 - 0x10000)), ('addi', 'r11,r11,0')]),
          0x3000: listing([('lis', 'r11,%d' % (0x8203 - 0x10000)), ('addi', 'r11,r11,0')]),
          0x4000: listing([('lis', 'r11,%d' % (0x8204 - 0x10000)), ('addi', 'r11,r11,0')]),
          0x5000: listing([('lis', 'r11,%d' % (0x8205 - 0x10000)), ('lwz', 'r3,0(r11)')])}
    tabs = N.id_tables(fn, words_at, texts)
    by = {a: r for a, r, _f in tabs}
    check(0x82010000 in by and [i for i, _t in by[0x82010000]] == [2001, 2002, 2003], 'tables: a table of 3 consecutive ids resolves with its texts (got %s)' % tabs)
    check(0x82020000 not in by, 'tables: a lone id-looking word (33825 = 0x8421) is not a table')
    check(0x82030000 not in by, 'tables: one id then a non-id is not a table')
    check(0x82040000 not in by, 'tables: one id repeated is not a table')
    check(0x82050000 in by and len(by[0x82050000]) == 2, 'tables: a table read through lis + a load with displacement resolves')
    check(N.addr_of(-32250, 8980) == 0x82062314 and N.addr_of(0x8200, -0x2070) == 0x81FFDF90, 'addr_of: lis + signed addi')

    # ---- compose
    check('NAME' in qreadrole.QUESTION and 'name the page, then its rows' in qreadrole.QUESTION, 'compose: line 1 says the page name is the subject')
    facts = {'nf': 1, 'pages': [], 'system': '', 'table': [(0x82B1B0C0, 29, 'logic')], 'labels': {CTOR: 'sub_82B1B0C0', 0x82B127D0: 'sub_82B127D0'}, 'strings': [], 'callers': [],
             'n_callers': 0, 'gpu_head': None, 'named_builds': [(CTOR, 0x82B127D0, 'Gameplay_Visual_Presentation', 1)], 'id_tables': tabs}
    text = qreadrole.compose(7, [], {}, facts)
    check('sub_82B1B0C0 <- sub_82B127D0 after comparing "Gameplay_Visual_Presentation"' in text and '== constructed by name' in text, 'compose: the factory line is printed')
    check('table 0x82010000' in text and '2001 "ON"' in text and '== text-id tables' in text, 'compose: the table section is printed with `table 0xADDR` and the texts')
    plain = qreadrole.compose(7, [], {}, {k: v for k, v in facts.items() if k not in ('named_builds', 'id_tables')})
    check('== constructed by name' not in plain and '== text-id tables' not in plain, 'compose: no facts, no sections')
    print('\n%s' % ('FAILED: %d' % len(fails) if fails else 'all ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
