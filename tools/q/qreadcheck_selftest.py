r"""Selftest of qreadcheck (S112 READCHECK): planted facts and planted readings, driven through qreadcheck.check_unit (the path `q read check`
takes: reading_of on a read store -> unit_facts -> check). No index, no store, no game.

    py -I tools\q\qreadcheck_selftest.py

Cases (each a wrong reading and its correct twin, on the same planted unit):
  loop      the code's loop compares with 22; "loops 0..3 and 16..19" is flagged, "loops 0..21 (< 22)" is not
  wordidx   `[((in_r4+2144 << 2) + in_r3)]`: "+2144 / +2191" as byte offsets is flagged, "+8576 / +8764 (word index 2144 / 2191)" is not
  foreign   a sub_ that is no member, callee or caller is flagged
  wrapper   a reading that cites the code of a callee it names (+28 at +3C of sub_82200000) is not flagged (named neighbours)
  allow     17 slots of 40 bytes = 680 (A3), slot 33 = +132 (A5), an instruction address inside a member, `unit 9227` / r29 / u64 not read
The planted twin PLANT='offset_as_const' (an +N offset looked up among every number of the code) must let the word-index reading through:
the selftest fails unless the twin is caught.
"""
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qreadbest  # noqa: E402
import qreadcheck  # noqa: E402

U = 500
F1, F2, CALLEE, CALLER = 0x82100000, 0x82100400, 0x82200000, 0x82300000

LISTING = {
    F1: ['@82100000  [listing :1]',
         '  +24  call#24 sub_82200000(r3=[in_r3])',
         'do {',
         '  @82100060  [listing :9]  (loop head; back edge from @82100060)',
         '    r29@82100060 = one of: @82100000 0, @82100060 r29@82100060+1 (previous iteration)',
         '} while (r29@82100060+1 < 22);   // +A8',
         '  +C4  call#C4 sub_82200000(r3=ret#24, r4=[((in_r4+2144 << 2) + in_r3)], r5=[((in_r4+2191 << 2) + in_r3)])',
         'constants:      22, 17'],
    F2: ['@82100400  [listing :1]',
         '  +10  vcall#10 *([[in_r3]+132])(r3=in_r3)',
         '  +20  store [in_r3+40] = 0 (u32)'],
    CALLEE: ['@82200000  [listing :1]',
             '  +3C  store [in_r3+28] = in_r4 (u32)'],
}
ROWS = {
    F1: {'rows': [{'at': '+24', 'kind': 'call', 'text': 'sub_82200000(r3=[in_r3])', 'when': None},
                  {'at': '+40', 'kind': 'store', 'text': '[in_r3+48] = 17 (u32)', 'when': None}], 'tables': []},
    F2: {'rows': [{'at': '+20', 'kind': 'store', 'text': '[in_r3+40] = 0 (u32)', 'when': None}], 'tables': []},
}


class Planted:
    def members(self, uid):
        return [F1, F2] if uid == U else []

    def rows(self, a):
        return ROWS.get(a)

    def listing(self, a):
        return LISTING.get(a)

    def size(self, a):
        return 0x200

    def field_offs(self, a):
        return {48} if a == F1 else set()

    def callees(self, a):
        return {CALLEE} if a == F1 else set()

    def callers(self, a):
        return {CALLER}

    def vtables(self, a):
        return {}

    def name(self, a):
        return 'store_word_10456_mark_dirty' if a == CALLEE else None


READINGS = [  # (case, purpose, because, flagged?)
    ('loop wrong', 'clears samplers: loops 0..3 and 16..19 calling sub_82200000', '+C4 call', True),
    ('loop right', 'clears samplers: loops 0..21 (r29 < 22) calling sub_82200000', '+A8 while r29+1 < 22; +C4 call', False),
    ('wordidx wrong', 'reads the +2144 / +2191 tables of this', '+C4 r4=[+2144] r5=[+2191]', True),
    ('wordidx right', 'reads two u32 tables at +8576 / +8764 (word index 2144 / 2191, 4*in_r4)', '+C4', False),
    ('foreign', 'calls sub_82200000 and sub_82999990', '+24', True),
    ('wrapper', 'runs sub_82200000, which stores r4 at +28', '+24 call; sub_82200000 +3C [in_r3+28]=in_r4', False),
    ('allow', 'unit 9227 owner: 17 slots of 40 bytes (680) from +48; vtable slot 33 (+132) at 0x82100410', 'r29 u64 +20 store +40 = 0; caller sub_82300000; word 10456',
     False),
]


def store(rows):
    c = sqlite3.connect(':memory:')
    c.execute('create table unit_read(%s)' % ','.join(qreadbest.COLS))
    for i, (case, p, b, _f) in enumerate(rows):
        c.execute('insert into unit_read(id, unit_id, purpose, because, confidence, model, batch, when_) values (?,?,?,?,?,?,?,?)',
                  (i + 1, U, p, b, 'high', 'opus', case.replace(' ', '_'), '2026-12-05 10:00:%02d' % i))
    return c


def run():
    c = store(READINGS)
    fails = 0
    for case, _p, _b, want in READINGS:
        r = qreadcheck.check_unit(Planted(), c, U, batch=case.replace(' ', '_'))
        ok = r['flagged'] == want
        fails += 0 if ok else 1
        print('%s %-14s flagged=%s (want %s) suspect=%s foreign=%s allowed=%s' % ('ok  ' if ok else 'FAIL', case, r['flagged'], want, r['suspect'],
                                                                                r['foreign'], r['allowed']))
    return fails


def main():
    fails = run()
    qreadcheck.PLANT = 'offset_as_const'
    try:
        c = store(READINGS)
        r = qreadcheck.check_unit(Planted(), c, U, batch='wordidx_wrong')
    finally:
        qreadcheck.PLANT = None
    caught = not r['flagged']
    print('%s twin offset_as_const: the word-index reading %s' % ('ok  ' if caught else 'FAIL', 'passes under the twin (caught: the case sees the rule)'
                                                                if caught else 'is still flagged (the case does not see the offset rule)'))
    fails += 0 if caught else 1
    print('qreadcheck selftest: %s (%d case(s) failed)' % ('PASS' if not fails else 'FAIL', fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
