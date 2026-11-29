"""Selftest of qreadgpu + the qreadparts hooks (S112 lane PICKD3D): a unit's D3D-calling functions come first on its code-first sheets, a function with no decomp
carries its asm listing, a constant-pool address a function reads prints its image value.

    py -I tools/q/qreadgpu_selftest.py

Planted (in-memory, no index): a unit of one big function, one mid one and a SMALL D3D function that an earlier reading already counted (the old plan never offers it).
Each twin is the pair: the old call (first=()) misses it, the new call has it first. Every twin fails on the code before PICKD3D: qreadgpu does not exist there and
choose() has no `first`.
"""
import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qreadcode  # noqa: E402
import qreadfunc  # noqa: E402
import qreadgpu  # noqa: E402
import qreadparts  # noqa: E402

fails = []


def check(cond, what):
    print('%s  %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


class Rows:
    def __init__(self, rows, sql):
        self.rows = rows
        self.sql = sql

    def fetchone(self):
        return self.rows[0]

    def __iter__(self):
        return iter(self.rows)


class Ctx:
    def __init__(self, funcs):
        self.units = _U(funcs)


class _U:
    def __init__(self, funcs):
        self.funcs = funcs

    def execute(self, sql, args=()):
        if 'lo,hi' in sql:
            return Rows([(min(self.funcs), max(self.funcs))], sql)
        return Rows([(a,) for a in self.funcs], sql)


def main():
    # ---------------------------------------------------------------- the plan: D3D functions first
    big, mid, small = 0x1000, 0x2000, 0x3000
    table = [(big, 200, 'logic'), (mid, 100, 'logic'), (small, 10, 'logic')]
    blocks = lambda a: (['  sub_%08X: block' % a, '  body:', '    x'], 1.0)
    read = {small: 1.0}                                         # an earlier reading counted the small D3D function (the 7 last units' state)
    old = qreadparts.choose(table, read, qreadcode.TRIVIAL, blocks, share=0.8)
    new = qreadparts.choose(table, read, qreadcode.TRIVIAL, blocks, share=0.8, first=[small])
    check(small not in old, 'twin: by size alone an already-read small D3D function is never offered (old plan %s)' % [hex(a) for a in old])
    check(new[0] == small and big in new, 'the D3D function is first on the plan, then size order (got %s)' % [hex(a) for a in new])
    cut = lambda a: (['x'], 0.0 if a == small else 1.0)
    check(small not in qreadparts.choose(table, {}, qreadcode.TRIVIAL, cut, first=[small]), 'a D3D function with no block at all (frac 0) is not offered')
    acc = [(big, 200, 'logic'), (small, 10, 'acc-get')]
    check(small not in qreadparts.choose(acc, {}, qreadcode.TRIVIAL, blocks, first=[small]), 'an accessor is still settled by tool, not offered')
    base = '# unit 7  3 funcs\npage: p\n00001000 800B 200i f_a\n fld r3+4\n00002000 400B 100i f_b\n fld r3+8\n00003000 40B 10i f_c\n fld r3+12\n'
    ps = qreadparts.unit_parts(7, table, read, qreadcode.TRIVIAL, blocks, base, per_part=1, share=0.8, gpu=[small])
    check(ps and ps[0][2] == [small] and '00003000 40B' in ps[0][1], 'unit_parts: sheet 1 is the D3D function (facts of its own too)')
    check(all(small not in p[2] for p in ps[1:]), 'the D3D function is on one sheet only')
    # ---------------------------------------------------------------- gpu_funcs: real calls, most sites first, members only
    ctx = Ctx([big, mid, small])
    calls = {mid: collections.Counter({(0x82CA0100, 'd'): 2}), small: collections.Counter({(0x82CA0200, 'd'): 6}), 0x9000: collections.Counter({(0x82CA0300, 'd'): 9})}
    check(qreadgpu.gpu_funcs(ctx, 7, calls) == [small, mid], 'gpu_funcs: members with D3D calls, most call sites first (a non-member is out)')
    # ---------------------------------------------------------------- asm for a function with no decomp
    nodec = ['  sub_00003000: no decomp (decomp failed: x)']
    asm = lambda a: 'sub_00003000  0x00003000..0x00003008\nwindow 0x3000..0x3008\n00003000  lis r11,-32247   [:1]\n00003004  blr   [:2]\n'
    out = qreadgpu.asm_fallback(nodec, small, asm)
    check(any('asm only' in ln for ln in out) and any('lis r11' in ln for ln in out) and 'no decomp (' not in '\n'.join(out), 'asm_fallback: the listing replaces `no decomp`, marked asm only')
    check(qreadfunc.block_frac(out) == 1.0 and qreadfunc.block_frac(nodec) == 0.0, 'the asm block counts as shown for the plan (frac 1), the bare failure as nothing (0)')
    check(qreadgpu.asm_fallback(nodec, small, lambda a: '') == nodec, 'asm_fallback: no listing either -> unchanged (still skipped)')
    ok = ['  sub_00001000  0x1000', '  body:', '    +0 x']
    check(qreadgpu.asm_fallback(ok, big, asm) == ok, 'asm_fallback: a function with a decomp is untouched')
    long_asm = lambda a: '\n'.join('0000%04X  nop   [:%d]' % (i * 4, i) for i in range(10))
    cutb = qreadgpu.asm_fallback(nodec, small, long_asm, limit=4)
    check(any('6 more body lines (10 in all)' in ln for ln in cutb) and abs(qreadfunc.block_frac(cutb) - 0.4) < 1e-9, 'a long listing is cut with the q cut line (frac 0.4)')
    # ---------------------------------------------------------------- image values
    img = bytearray(0x100)
    img[0x50:0x60] = struct.pack('>4f', 1.0, 0.5, 0.0, 255.0)
    img[0x60:0x64] = struct.pack('>I', 0x12345678)
    data = bytes(img)
    blk = ['  sub_82CFB0B8  0x82CFB0B8  size 172', '  fields read:    [0x82000060] u32, [0x82000050] vec', '  fields written: -', '  body:', '    +30 v = vec [0x82000050]']
    iv = qreadgpu.image_values(blk, data)
    line = [ln for ln in iv if 'image values' in ln]
    check(len(line) == 1 and '0x82000050 vec = 0x3F800000 (1) 0x3F000000 (0.5) 0x00000000 0x437F0000 (255)' in line[0] and '0x82000060 u32 = 0x12345678' in line[0],
          'image_values: a vec prints its 4 words with the float view, a u32 its word (got %s)' % line)
    check(iv.index(line[0]) < iv.index('  body:'), 'the values line sits above the body')
    check(qreadgpu.image_values(blk, b'') == blk and qreadgpu.image_values(['  fields read:    -', '  body:'], data) == ['  fields read:    -', '  body:'],
          'no image or no absolute read: the block is unchanged')
    print('%d failure(s)' % len(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
