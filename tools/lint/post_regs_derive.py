#!/usr/bin/env python3
r"""S111 POSTLINT: derives tools\lint\post_regs.json, the table "post pass, pixel-shader register -> the settings-block (S = [0x8392DD88]) offsets the GAME writes into it",
mechanically from the game's constant writers with q. No value in the table is typed by hand: the seeds below name only game FUNCTIONS (the post effects' constant writers,
from docs\research\s111\POSTDEFAULTS.md and q decomp's callee lists); everything else is read off q's own output.

  py -I tools\lint\post_regs_derive.py [--write] [--verify]

For each seed function it runs `q decomp FUNC` and takes every call of sub_82BB1CF8 (append_tag_28_record: the one that writes a pixel-shader constant by register id, r4 = the
register, r5 = the 16-byte source, r6 = the count) with a constant r4. The source is either
  * `[0x8392DD88]+N` (a pointer into S: the 4 components are S+N, +N+4, +N+8, +N+12: c29 / c30), or
  * `sp+K`, a stack block: `q slice --struct FUNC+0xOFF r5 --json` gives each field's reaching store: `[[0x8392DD88]+N]` = S+N, `x[0xADDR]` = an image constant (value x from the
    game's constant pool), anything else = not from S (kept as null, so the table says "no S source" instead of guessing).
A register written in a loop / at a count above 1 (the tap tables: r6 = 16 / 13 ...) is recorded with count N and no per-component source (a code table, proved by
post_proof --defaults, not a settings value).
--write stores the file; --verify re-derives and compares with the stored one (exit 1 on a difference: the table is stale against the db). 0 game runs.
"""
import argparse
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'tools', 'lint', 'post_regs.json')
S_GLOBAL = '0x8392DD88'
REG_WRITER = 'sub_82BB1CF8'
# pass -> the game functions that write its constants (names only: where a post effect's constants are written; POSTDEFAULTS.md "Constants by register")
SEEDS = [
    ('combine', ['sub_82C1C768', 'sub_82C1C1A0', 'sub_82C1B668']),   # T_Final: DoF pair (sub_82C1C1A0), haze c27 / c29 / c30 (sub_82C1B668), c31 / c32 / c33 (sub_82C1C768)
    ('dof_down', ['sub_82C2B8A8']),                                  # yDownScale_dof
    ('bright', ['sub_82C1CC30']),                                    # yDownScale_box4_down
    ('film', ['sub_82C2A6E0']),                                      # yMonotone
]
CALL = re.compile(r'call#([0-9A-Fa-f]+)\s+' + REG_WRITER + r'\s*\([^)]*\)\((?P<args>.*)$')
ARG = re.compile(r'\b([rf]\d+)=(?P<v>[^,]+?)(?=,\s*[rf]\d+=|\)\s*$|\)\s*\?|$)')
SFIELD = re.compile(r'\[\[' + S_GLOBAL + r'\]\+(\d+)\]')
CONST = re.compile(r'^([-0-9.eE+]+)\[(0x[0-9A-Fa-f]+)\]$')


def q(*args):
    r = subprocess.run([sys.executable, '-I', os.path.join(ROOT, 'tools', 'q', 'q.py')] + list(args), capture_output=True, text=True, cwd=ROOT, encoding='utf-8', errors='replace')
    if r.returncode != 0:
        raise SystemExit('q %s failed (%d): %s' % (' '.join(args), r.returncode, (r.stdout + r.stderr)[-400:]))
    return r.stdout


STORE = re.compile(r'^\s*\+([0-9A-Fa-f]+)\s+local\[sp\+(\d+)\] = \[\[' + S_GLOBAL + r'\]\+(\d+)\]')


def calls(func):
    """([(call offset hex, {reg: arg text})], [(store offset, sp slot, S offset)]) of the function's decomp: every REG_WRITER call, and every `local[sp+K] = [[S]+N]` store."""
    out, stores = [], []
    for line in q('decomp', func).splitlines():
        s = STORE.match(line)
        if s:
            stores.append((int(s.group(1), 16), int(s.group(2)), int(s.group(3))))
        m = CALL.search(line)
        if not m:
            continue
        a = {k: v.strip() for k, v in ARG.findall(m.group('args'))}
        # the S offsets the call's own argument FORMULAS read (c20.x = 1 / (S24 - S12): the computed comps); a bare `f13=[S+192]` is a leftover register, not a formula
        a['arg_s'] = sorted({int(n) for k, v in ARG.findall(m.group('args')) if k.startswith('f') and re.search(r'[-/*+]\s', v) for n in SFIELD.findall(v)})
        out.append((m.group(1).upper(), a))
    return out, stores


def comp_of(v):
    """One stack field's reaching stores -> {s: N} | {const: [value, addr]} | None."""
    for st in v:
        t = st['v']
        m = SFIELD.fullmatch(t)
        if m:
            return {'s': int(m.group(1))}
        c = CONST.match(t)
        if c:
            return {'const': [float(c.group(1)), c.group(2)]}
    return None


def row(func, off, a, stores, bases):
    reg, src, cnt = a.get('r4', ''), a.get('r5', ''), a.get('r6', '')
    if not re.fullmatch(r'\d+', reg):
        return None   # a computed register id: not a constant-register write
    r = {'reg': int(reg), 'fn': func, 'call': '+0x' + off, 'count': int(cnt) if cnt.isdigit() else None, 'comps': [None, None, None, None], 'src': src, 'arg_s': a['arg_s']}
    m = re.fullmatch(r'\[' + S_GLOBAL + r'\]\+(\d+)', src)
    if m:
        r['comps'] = [{'s': int(m.group(1)) + 4 * j} for j in range(4)]
        return r
    if src.startswith('sp+') and r['count'] == 1:
        js = json.loads(q('slice', '--struct', '%s+0x%s' % (func, off), 'r5', '--json'))
        flds = js[0]['fields'] if js else {}
        base = int(src[3:])
        for j in range(4):
            # a count-1 record is one vec4 on a stack slot the next record's slot may overlap: comp j > 0 whose slot is another record's base is that record's x, not ours
            if j and base + 4 * j in bases:
                r['comps'][j] = {'overlap': True}
                continue
            if str(4 * j) in flds:
                r['comps'][j] = comp_of(flds[str(4 * j)])
            if r['comps'][j] is None:   # the slice says "filled by" (an earlier 16-byte call covers the slot): the last straight-line store to the slot before the call
                prior = [s for s in stores if s[1] == base + 4 * j and s[0] < int(off, 16)]
                if prior:
                    r['comps'][j] = {'s': max(prior)[2]}
    return r


def derive():
    passes = {}
    for name, funcs in SEEDS:
        regs = []
        for f in funcs:
            cl, stores = calls(f)
            bases = {int(a['r5'][3:]) for _o, a in cl if a.get('r5', '').startswith('sp+') and a.get('r6') == '1'}
            for off, a in cl:
                r = row(f, off, a, stores, bases)
                if r:
                    regs.append(r)
        passes[name] = regs
    return {'s_global': S_GLOBAL, 'writer': REG_WRITER, 'derived_by': 'tools/lint/post_regs_derive.py (q decomp + q slice --struct; no hand-typed value)', 'passes': passes}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--write', action='store_true')
    ap.add_argument('--verify', action='store_true')
    a = ap.parse_args()
    d = derive()
    txt = json.dumps(d, indent=1, sort_keys=True) + '\n'
    if a.write:
        with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
            f.write(txt)
        print('wrote %s' % OUT)
    elif a.verify:
        with open(OUT, encoding='utf-8') as f:
            old = f.read()
        if old.replace('\r\n', '\n') != txt:
            print('post_regs_derive: %s is stale against the db (re-run with --write)' % OUT)
            return 1
        print('post_regs_derive: the table is what q derives now')
    else:
        sys.stdout.write(txt)
    return 0


if __name__ == '__main__':
    sys.exit(main())
