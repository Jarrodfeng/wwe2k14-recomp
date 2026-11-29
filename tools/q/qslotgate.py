"""qslotgate (S111 SLOTLINTS, Jarrod's tooling plan item 4): `q slotgate SLOT [ARENA] [--look match|entrance|cutscene|all] [--writers]`.

For one stage / arena model slot: which rule of the game shows or hides it per look, evaluated from the slot's 50001 flag text and the words that decide
sub_824E7190 (the per-slot look gate: r28 byte [0x836F3A34] == 1, r30 = phase == 1 || [0x836F3934] || [stage+23112], r31 = phase == 4, [0x836F394C],
[0x836F3970], sub_822BC3C0, and for a created arena [stage+22116] / [stage+22120] / [stage+22124] and the 200..249 tail words), then what OUR side decides
for the same inputs. Ours is the REAL header (src\\renderer_scene\\stage_slot_vis.h SlotLookSkipped) compiled by tools\\q\\slotgate_ours.cpp (clang, cached under
out\\slotgate\\), run over every assignment of the unknown words; the game side is this file's branch-order twin of the listing, so a DIFF is a real departure.

    ARENA   a bgNN number (bg pac, from the asset index), or `caen` / `caen7` / `caen 7` (the created arena's part K of pac\\car\\parts_ent.pac, entry 50001; default
            caen0 = part 0). A created arena is arena id 200 here (sub_822A7240 true: 200..249).
    answer  per look: SHOWN / HIDDEN / DEPENDS (shown when ...: the words, with their writer and its condition) and `ours`, with DIFF when they differ.

The three looks fix the words their writers fix (the code that writes them is quoted with each look) and leave every other word unknown, so a verdict that
depends on none of them is SHOWN / HIDDEN outright. `--writers` also lists `q field OFF --stores` for the stage words that decide the slot.
The look inputs and the writer conditions are read from q decomp of the writers (CAALOGO, S111); the rule is the listing's (arena_slot_flags.md).
Not covered: the per-pass tests above 0x824E72A8 and the hide lists (stage+21216.., 22056: map data, read as empty on both sides).
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'wm30'))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'filecensus'))

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
CREATED_ARENA = 200


class SlotGateError(Exception):
    pass


# ---------------------------------------------------------------------------------------------------------------------------- the 50001 text

def caen_flags(k):
    """{slot: 'tok tok ..'} of part K of pac\\car\\parts_ent.pac (entry 50001), read from the player's file (read-only)."""
    import struct
    import pac
    import filecensus_flags
    path = os.path.join(pac.GAME, 'pac', 'car', 'parts_ent.pac')
    if not os.path.exists(path):
        raise SlotGateError('no %s' % path)
    data = pac.load(path)
    pos, idx = (0x4000 if data[:4] == b'EPAC' else 0), 0
    while pos + 8 <= len(data):
        if data[pos:pos + 4] != b'PACH':
            pos += 0x800
            continue
        count = struct.unpack_from('<I', data, pos + 4)[0]
        first = pos + 8 + 12 * count
        end = first
        for i in range(count):
            _, off, size = struct.unpack_from('<III', data, pos + 8 + 12 * i)
            end = max(end, first + off + size)
        if idx == k:
            for eid, raw in pac.pach(data, pos):
                if eid == 50001:
                    fl = filecensus_flags.parse_slot_flags(pac.decode(raw).decode('latin1'))
                    return {s: ' '.join(sorted(t)) for s, t in fl.items()}
            raise SlotGateError('parts_ent.pac PACH %d has no entry 50001' % k)
        idx += 1
        pos = (end + 0x7FF) & ~0x7FF
    raise SlotGateError('parts_ent.pac has %d PACH(es): no part %d' % (idx, k))


def parse_arena(args):
    """['caen', '7'] / ['caen7'] / ['12'] / [] -> ('caen', K) | ('bg', N) | (None, None), and the words left over."""
    if not args:
        return None, None, []
    w = args[0].lower()
    m = re.match(r'^caen(\d*)$', w)
    if m:
        if m.group(1):
            return 'caen', int(m.group(1)), args[1:]
        if len(args) > 1 and args[1].isdigit():
            return 'caen', int(args[1]), args[2:]
        return 'caen', 0, args[1:]
    if w.isdigit():
        return 'bg', int(w), args[1:]
    raise SlotGateError('ARENA is a bgNN number or caen[K], not %r' % args[0])


def asset_slot(con, args, cmd_slot):
    """`q asset slot ARENA [N]` with the created arena too (S111 SLOTLINTS; the q miss CAALOGO logged): caen[K] [N] reads parts_ent.pac entry 50001."""
    kind, num, rest = parse_arena(args)
    if kind != 'caen':
        return cmd_slot(con, int(args[0]), int(args[1]) if len(args) > 1 else None)
    try:
        fl = caen_flags(num)
    except SlotGateError as e:
        return {'error': str(e)}
    slot = int(rest[0]) if rest else None
    return dict(pac='pac/car/parts_ent.pac PACH %d (/CAEN/%04d)' % (num, num),
                flags=[dict(slot=s, tokens=t) for s, t in sorted(fl.items()) if slot is None or s == slot])


# ---------------------------------------------------------------------------------------------------------------------------- the words

# name -> (text when set, text when clear, offset for q field or None, writer / condition [C code, L reading])
WORDS = [
    ('w3934', '[0x836F3934] != 0', '[0x836F3934] == 0', None,
     'a global word, not written per look by the code read here [U] (q field 0x836F3934 --global ... lists its writers)'),
    ('r28', 'byte [0x836F3A34] == 1', 'byte [0x836F3A34] != 1', None, 'a global byte (r28 of sub_824E7190) [U]'),
    ('w394C', '[0x836F394C] != 0', '[0x836F394C] == 0', None, 'a global word [U]'),
    ('w3970', '[0x836F3970] != 0', '[0x836F3970] == 0', None, 'a global word [U]'),
    ('hide', 'sub_822BC3C0() != 0', 'sub_822BC3C0() == 0', None, 'G byte 25..31 or the arena record byte +37 (arena_slot_flags.md) [U per match]'),
    ('st22116', '[stage+22116] != 0', '[stage+22116] == 0', 22116,
     'sub_824EAA90 sets 1 when sub_824E43E0(0) returns 1 and its on argument (r4) != 0, else 0 (zeroed at stage setup sub_824E4F68 / sub_824E55B0); on: the match look '
     'sub_82337190 passes 1, the entrance pick sub_8234B180 +204 passes r26 [C]'),
    ('st22120', '[stage+22120] != 0', '[stage+22120] == 0', 22120,
     'sub_824EABC0 sets 1 when sub_824E43E0(0) returns 1 and its on argument (r4) != 0, else 0; on: the match look sub_82337190 +7C passes 1, the entrance pick '
     'sub_8234B180 +214 passes r27 (a bit of the entrance flags); sub_824E43E0(0) = the scene object is ready and its entrance-movie word is 0 [C test, L meaning] (CAALOGO)'),
    ('st22124', '[stage+22124] != 0', '[stage+22124] == 0', 22124,
     'sub_824EA980 sets 1 when sub_824E43E0(1) returns 1 and its on argument (r4) != 0, else 0; on: sub_82337190 +5C passes 1, sub_8234B180 +1B4 passes r28 [C]'),
    ('st21180', '[stage+21180] != 0', '[stage+21180] == 0', 21180, 'the ring-side variant word of the 200..249 tail (q field 21180 --stores)'),
    ('W0', '[stage+21200] != 0', '[stage+21200] == 0', 21200, 'pair word 0 of the tail: hides 243 when set, 242 when clear (q field 21200 --stores)'),
    ('W1', '[stage+21204] != 0', '[stage+21204] == 0', 21204, 'pair word 1 of the tail: hides 245 when set, 244 when clear (q field 21204 --stores)'),
    ('W2', '[stage+21208] != 0', '[stage+21208] == 0', 21208, 'pair word 2 of the tail: hides 247 when set, 246 when clear (q field 21208 --stores)'),
    ('W3', '[stage+21212] != 0', '[stage+21212] == 0', 21212, 'pair word 3 of the tail: hides 241 when set, 240 when clear (q field 21212 --stores)'),
]
NAMES = [w[0] for w in WORDS]
WORD = {w[0]: w for w in WORDS}

# look -> (phase, [stage+23112], what fixes them)
LOOKS = {
    'match': (1, 1, 'phase [0x836F3940] == 1; [stage+23112] = 1 written by sub_82337190 +A4 (the match look) [C code]'),
    'entrance': (4, 0, 'phase 4 (the entrance / editor value); [stage+23112] = 0 written by sub_8234B180 +25C (the entrance pick; sub_8231D4B8 +64 wrote 1 when the '
                       'scene started) [C code, L that the pick is the last writer]'),
    'cutscene': (4, 1, 'phase 4 (FLASHDEPTH [C]); [stage+23112] = 1 written by the play state sub_8231D4B8 +64 [C code, L that nothing resets it mid-match]'),
}


def tail_skipped(slot, v):
    if v['st21180'] == 0:
        if 40 <= slot <= 42 or 91 <= slot <= 94:
            return True
    elif 29 <= slot <= 35 or 81 <= slot <= 88:
        return True
    a, b = (243, 245, 247, 241), (242, 244, 246, 240)
    return any(slot == (a[i] if v['W%d' % i] else b[i]) for i in range(4))


def game_skipped(slot, fl, arena, phase, st23112, v):
    """The game's rule in the listing's branch order (sub_824E7190 0x824E72F8..0x824E765C). fl = record byte +6."""
    r28, r31 = bool(v['r28']), phase == 4
    r30 = phase == 1 or bool(v['w3934']) or bool(st23112)
    e, w, h, g = bool(fl & 1), bool(fl & 2), bool(fl & 4), bool(fl & 8)
    if not r31 and (r30 or not r28) and v['hide'] and (65 <= slot <= 70 or 110 <= slot <= 126 or 140 <= slot <= 156):
        return True
    if e and not r31:
        return True
    if w and r30 and not r28 and not v['w394C']:
        return True
    if h and not v['w3970']:
        return True
    created = 200 <= arena <= 249
    if g and not r30:
        if not created:
            return True
        ok = (v['st22120'] and slot in (240, 241)) or (v['st22116'] and 244 <= slot <= 247) or (v['st22124'] and slot in (242, 243))
        if not ok:
            return True
    return created and tail_skipped(slot, v)


# ---------------------------------------------------------------------------------------------------------------------------- ours (the compiled header)

def ours_exe():
    out = os.path.join(ROOT, 'out', 'slotgate')
    exe = os.path.join(out, 'slotgate_ours.exe')
    deps = [os.path.join(HERE, 'slotgate_ours.cpp')] + [os.path.join(ROOT, 'src', 'renderer_scene', n) for n in ('stage_slot_vis.h', 'stage_show.h', 'rows_stage_fx.h')]
    if os.path.exists(exe) and all(os.path.getmtime(exe) >= os.path.getmtime(d) for d in deps if os.path.exists(d)):
        return exe
    os.makedirs(out, exist_ok=True)
    r = subprocess.run([CLANG, '-std=c++20', '-D_CRT_SECURE_NO_WARNINGS', '-I', os.path.join(ROOT, 'src', 'renderer_scene'), deps[0], '-o', exe, '-fuse-ld=lld'],
                       capture_output=True, text=True)
    if r.returncode:
        raise SlotGateError('could not build slotgate_ours: ' + (r.stdout + r.stderr)[:600])
    return exe


def ours_run(cases):
    """cases: [(slot, fl, arena, phase, st23112, v)] -> [skipped bool] from the compiled SlotLookSkipped."""
    lines = []
    for slot, fl, arena, phase, st23112, v in cases:
        lines.append(' '.join(str(int(x)) for x in (slot, fl, arena, phase, v['w3934'], st23112, v['r28'], v['w394C'], v['w3970'], v['hide'],
                                                 v['st22116'], v['st22120'], v['st22124'], v['st21180'], v['W0'], v['W1'], v['W2'], v['W3'])))
    r = subprocess.run([ours_exe()], input='\n'.join(lines) + '\n', capture_output=True, text=True)
    out = r.stdout.split()
    if r.returncode or len(out) != len(cases):
        raise SlotGateError('slotgate_ours failed (exit %d, %d answers for %d cases)' % (r.returncode, len(out), len(cases)))
    return [x == '1' for x in out]


# ---------------------------------------------------------------------------------------------------------------------------- evaluation

def assignments():
    for mask in range(1 << len(NAMES)):
        yield mask, {n: (mask >> i) & 1 for i, n in enumerate(NAMES)}


def evaluate(slot, fl, arena, looks, ours=ours_run):
    """-> {look: dict(game=[shown bool per mask], ours=[...])}. shown = not skipped."""
    res = {}
    allv = list(assignments())
    for look in looks:
        phase, st = LOOKS[look][:2]
        g = [not game_skipped(slot, fl, arena, phase, st, v) for _, v in allv]
        o = [not s for s in ours([(slot, fl, arena, phase, st, v) for _, v in allv])]
        res[look] = dict(game=g, ours=o)
    return res


def relevant(*tables):
    """The word indexes whose flip changes some entry of any table."""
    rel = []
    for i in range(len(NAMES)):
        if any(t[m] != t[m ^ (1 << i)] for t in tables for m in range(len(t))):
            rel.append(i)
    return rel


def cubes(table, rel):
    """Prime implicants (cover of the shown set) over the relevant word indexes: tuples of 0 / 1 / None per index in `rel`."""
    k = len(rel)

    def val(assign):   # assign: tuple of 0/1 over rel
        m = 0
        for j, i in enumerate(rel):
            m |= assign[j] << i
        return table[m]
    ones = [a for a in _product(k) if val(a)]
    if not ones:
        return []
    inside = []
    for c in _cubes(k):
        if all(val(a) for a in _expand(c)):
            inside.append(c)
    primes = [c for c in inside if not any(d != c and _covers(d, c) for d in inside)]
    left, chosen = set(ones), []
    while left:
        best = max(primes, key=lambda c: len(left & set(_expand(c))))
        chosen.append(best)
        left -= set(_expand(best))
    return chosen


def _product(k):
    return [tuple((m >> j) & 1 for j in range(k)) for m in range(1 << k)]


def _cubes(k):
    out = [()]
    for _ in range(k):
        out = [c + (x,) for c in out for x in (0, 1, None)]
    return out


def _expand(c):
    out = [()]
    for x in c:
        out = [o + (y,) for o in out for y in ((0, 1) if x is None else (x,))]
    return out


def _covers(d, c):
    return all(x is None or x == y for x, y in zip(d, c))


def cond_text(c, rel):
    parts = []
    for x, i in zip(c, rel):
        if x is not None:
            parts.append(WORD[NAMES[i]][1 if x else 2])
    return ' and '.join(parts) or 'always'


def verdict(table, rel):
    """('SHOWN',) / ('HIDDEN',) / ('DEPENDS', [cube text ...])"""
    if all(table):
        return 'SHOWN', []
    if not any(table):
        return 'HIDDEN', []
    cs = cubes(table, rel) if len(rel) <= 8 else []
    return 'DEPENDS', [cond_text(c, rel) for c in cs] or ['%d unknown words matter (too many to list)' % len(rel)]


def verdict_line(v):
    return v[0] if not v[1] else 'DEPENDS: shown when ' + ' | '.join(v[1]) + ' (hidden otherwise)'


def explain(slot, fl, arena, phase):
    bits = [n for b, n in ((1, 'e'), (2, 'w'), (4, 'h'), (8, 'g')) if fl & b]
    notes = []
    if 'e' in bits:
        notes.append('e: skipped unless phase == 4')
    if 'w' in bits:
        notes.append('w: skipped when r30 and not r28 and [0x836F394C] == 0')
    if 'h' in bits:
        notes.append('h: skipped when [0x836F3970] == 0')
    if 'g' in bits:
        notes.append('g: drawn when r30 (phase == 1 || [0x836F3934] || [stage+23112]); else only on a created arena for 240 / 241 with [stage+22120], 244..247 with [stage+22116], 242 / 243 with [stage+22124]')
    if 200 <= arena <= 249 and (240 <= slot <= 247 or 29 <= slot <= 35 or 40 <= slot <= 42 or 81 <= slot <= 94):
        notes.append('the 200..249 tail then hides it by [stage+21180] / the pair words [stage+21200..21212]')
    return bits, notes


def run_slot(slot, flags_text, arena, looks, ours=ours_run):
    """-> dict(bits, notes, looks={look: dict(game=verdict, ours=verdict, diff=bool, diffs=[...])}, rel=[word names])."""
    toks = flags_text.split()
    fl = sum(b for b, t in ((1, 'e'), (2, 'w'), (4, 'h'), (8, 'g')) if t in toks)
    res = evaluate(slot, fl, arena, looks, ours)
    rel = relevant(*[t for r in res.values() for t in (r['game'], r['ours'])])
    out = {}
    for look, r in res.items():
        vg, vo = verdict(r['game'], rel), verdict(r['ours'], rel)
        bad = [m for m in range(len(r['game'])) if r['game'][m] != r['ours'][m]]
        out[look] = dict(game=vg, ours=vo, diff=bool(bad), nbad=len(bad), first=bad[0] if bad else None)
    bits, notes = explain(slot, fl, arena, LOOKS[looks[0]][0])
    return dict(bits=bits, notes=notes, looks=out, rel=[NAMES[i] for i in rel], flags=fl)


def word_assign_text(mask):
    return ', '.join('%s=%d' % (n, (mask >> i) & 1) for i, n in enumerate(NAMES) if (mask >> i) & 1) or 'all words 0'


# ---------------------------------------------------------------------------------------------------------------------------- the verb

def main(argv):
    import argparse
    ap = argparse.ArgumentParser(prog='q slotgate', description=__doc__.split('\n')[0])
    ap.add_argument('args', nargs='+', help='SLOT [ARENA]: ARENA = bgNN | caen[K] (default caen0)')
    ap.add_argument('--look', default='all', choices=['match', 'entrance', 'cutscene', 'all'])
    ap.add_argument('--writers', action='store_true', help='also list q field OFF --stores for the stage words that decide the slot')
    a = ap.parse_args(argv)
    if not a.args[0].isdigit():
        raise SlotGateError('SLOT is a number (0..398): q slotgate SLOT [ARENA]')
    slot = int(a.args[0])
    kind, num, rest = parse_arena(a.args[1:])
    if rest:
        raise SlotGateError('unexpected: %s' % ' '.join(rest))
    if kind is None:
        kind, num = 'caen', 0
    if kind == 'caen':
        fl = caen_flags(num)
        where, arena = 'created arena CAEN part %d (pac\\car\\parts_ent.pac, entry 50001)' % num, CREATED_ARENA
    else:
        import qasset
        r = qasset.cmd_slot(qasset.connect(), num, slot)
        if 'error' in r:
            raise SlotGateError(r['error'])
        fl = {f['slot']: f['tokens'] for f in r['flags']}
        where, arena = 'bg%02d.pac entry 50001' % num, num
    toks = fl.get(slot)
    looks = ['match', 'entrance', 'cutscene'] if a.look == 'all' else [a.look]
    r = run_slot(slot, toks or '', arena, looks)
    print('slotgate slot %d, %s: %s' % (slot, where, ('flags `%s`' % toks) if toks is not None else 'no row in the 50001 text (no e / w / h / g flag: the head tests and the tail only)'))
    print('  record flags: %s' % (' '.join(r['bits']) or 'none of e w h g'))
    for n in r['notes']:
        print('  rule: ' + n)
    for look in looks:
        x = r['looks'][look]
        print('  %-9s %s' % (look, verdict_line(x['game'])))
        print('  %-9s ours: %s%s' % ('', verdict_line(x['ours']),
                                      '   ** DIFF ** (%d of %d inputs differ, first: %s)' % (x['nbad'], 1 << len(NAMES), word_assign_text(x['first'])) if x['diff'] else '   (same)'))
        print('  %-9s inputs: %s' % ('', LOOKS[look][2]))
    if r['rel']:
        print('  the words that decide it:')
        for n in r['rel']:
            print('    %-8s %s' % (WORD[n][1], WORD[n][4]))
    if a.writers:
        for n in r['rel']:
            off = WORD[n][3]
            if off:
                p = subprocess.run([sys.executable, os.path.join(HERE, 'q.py'), 'field', str(off), '--stores'], capture_output=True, text=True)
                print('  q field %d --stores:' % off)
                for ln in p.stdout.splitlines():
                    if ln.startswith('-- ') and 'accesses' in ln:
                        break
                    print('    ' + ln)
    diffs = [look for look in looks if r['looks'][look]['diff']]
    return 1 if diffs else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
