"""S111 EQUIVSAFE: the declared indirect targets against the indirect entries a coverage-tier run really saw (tools\\equiv\\equiv.py cmd_run).

The coverage tier (src\\equiv\\equiv_cov.h) writes one report line "entry 0xTARGET 0xLR" per distinct (entered guest function, the caller's lr).
A bctrl sets lr = its site + 4, so an entry whose lr is a declared site's return address is that site's indirect call:
    undeclared   the entry's target is not among the targets the test declared for that site   -> the declaration is wrong (NOT-ISOLABLE)
    unseen       a declared target no run entered from that site (lr = site + 4)                -> an arm of the indirect call no input reached
                 (tools\\equiv\\equiv.py verdict: PROVEN becomes AGREES-UNCOVERED; S111 EQUIVSAFE review)
A bctr tail jump leaves lr at the outer caller's return address, so it cannot be attributed to its site: its targets (`tails`) count as reached
by any entry. A function entered from a declared bctrl site that tail-jumps (a direct `b` or a bctr) enters the next one with that site's lr
too: it reads as reached there (undeclared when the test did not name it: a false alarm, never a miss). A report with no entry line (an exe
without the entry log) is not compared here (verdict refuses it). Contains nothing from the game.
"""
import os
import re

PLANT = os.environ.get('EQUIV_PLANT', '')   # tools\equiv\equiv_selftest.py's planted fault: compare() sees no entry
ENTRY = re.compile(r'^entry 0x([0-9A-Fa-f]{8}) 0x([0-9A-Fa-f]{8})\s*$', re.M)
SUBADDR = re.compile(r'^sub_([0-9A-F]{8})$')


def parse_entries(text):
    """{(target, lr)} from a report text."""
    return {(int(m.group(1), 16), int(m.group(2), 16)) for m in ENTRY.finditer(text)}


def compare(declared, entries, tails=()):
    """declared = {(function name, site offset): [target addresses]} (Test::indirect); entries = the union of the runs' (target, lr); tails =
    the declared sites that are bctr tail jumps. Returns (undeclared, unseen): lists of finding texts; both empty when `entries` is empty."""
    if not entries or not declared or PLANT == 'seen_ignores_entries':
        return [], []
    by_ret = {}
    for (f, off) in declared:
        m = SUBADDR.match(f)
        if m:
            by_ret[int(m.group(1), 16) + off + 4] = (f, off)
    undeclared = []
    for target, lr in sorted(entries):
        key = by_ret.get(lr)
        if key and target not in declared[key]:
            undeclared.append(f'{key[0]}+{key[1]:X} really reached 0x{target:08X}, which the test did not declare there '
                              f'(declared: {", ".join(f"0x{t:08X}" for t in declared[key]) or "none"})')
    seen = {t for t, _ in entries}
    unseen = []
    for (f, off), ts in sorted(declared.items()):
        m = SUBADDR.match(f)
        ret = int(m.group(1), 16) + off + 4 if m else None
        tail = (f, off) in tails or ret is None
        for t in ts:
            if (t not in seen) if tail else ((t, ret) not in entries):
                unseen.append(f'{f}+{off:X}: declared target 0x{t:08X} never ran ' + ('(a tail jump: no entry of it at all)' if tail else 'at this site'))
    return undeclared, unseen
