r"""qcallgloss (S112 lane ALLOCGLOSS): what a call to one of the game's shared plumbing functions IS, written next to the call wherever q shows it to a reader.

Why: the game allocates as `if (sub_82C2E1E0()) sub_82C2DCD8(r3=N bytes) else sub_82C2F5A8(r3=(N+15)>>4 units)`. That is ONE allocation, but readers of
the code-first sheets took the two arms for two allocations and the units count (109) for a byte size (an Opus checker: 3 of 8 units of the RENDER100
deep pass, e.g. unit 5690, a 1744-byte block read as two). So every reader-facing text that names these functions gets the gloss:

    sub_82C2DCD8(r3=1744 [bytes allocator: 1744 B], ...)
    sub_82C2F5A8(r3=109 [units allocator: 109 x 16 = 1744 B], ...)
    sub_82C2DCD8(1088 [bytes allocator: 1088 B]) | sub_82C2F5A8(68 [units allocator: 68 x 16 = 1088 B])   [one allocation: ...]
    call#128 sub_82C2E1E0(...)   [sub_82C2E1E0 = the allocator pick ...]

The ONE table is ALLOCATORS / PICKS below, each row with the lodged claim it rests on (`q fn 0x82C2DCD8` prints them). gloss(text) is applied at the
points where q text goes to a reader, never inside the producers other tools parse:
  qreadcodefirst.compose     every code-first sheet (`q read pick ... --code-first`, the part sheets too): decomp body call lines, the branch outline of a
                             cut tail, the writes-by-condition lines (qsheetmap.cond_lines) and the objects block's `sub_A(sub_B(N))` size chains
  qreadtopup.compose         the top-up sheets (full decomp)
  qdecomp.main               `q decomp` (not --json)
  qbranches.main             `q branches` rows (not --json)
qdecomp.run, qbranches.row_line and the qsheetmap rows stay bare: several tools parse their `sub_X(r3=N` text (qslots, qenum, qfieldsdiff ...).
gloss is idempotent (a glossed line is left as it is), so a text that passes two hook points is glossed once.

Selftest: py -I tools\q\qcallgloss_selftest.py
"""
import re

# address -> (what it is, bytes per r3 count, the lodged claims it rests on)
ALLOCATORS = {
    0x82C2DCD8: ('bytes allocator', 1, 'claims/s113_CPUGROW.json (the bytes allocator: first fit in the calling thread\'s heap), s113_TOPEDGE.json'),
    0x82C2F5A8: ('units allocator', 16, 'claims/s113_CPUGROW.json (the units allocator works the same way in 16-byte units), s113_TOPEDGE.json'),
}
# the choice between the two: address -> (the allocator its nonzero return picks, the one its zero return picks, the claim)
PICKS = {
    0x82C2E1E0: (0x82C2DCD8, 0x82C2F5A8, 'claims/s113_LOGOSLOTS_D.json (the allocator choice reads the current thread id, not its r3)'),
}

PAIR = '[one allocation: the bytes / units allocator pair picked by sub_%08X]'
PICK_TEXT = ('[sub_%08X = the allocator pick from the current thread: != 0 -> the bytes allocator sub_%08X, else the units allocator sub_%08X; '
             'the two arms are ONE allocation]')
LOOSE = '[sub_%08X = the %s: r3 counts %s]'
NUM = r'(?:0x[0-9A-Fa-f]+|-?\d+)'


def _size_re(addr):
    """`sub_X(r3=N` / `sub_X (db name)(r3=N` / the objects chain's `sub_X(N` with a plain number N, not glossed yet"""
    return re.compile(r'\bsub_%08X(?: \([^()]*\))?\((?:r3=)?(%s)(?=[,)])(?! \[)' % (addr, NUM))


_SIZE = {a: _size_re(a) for a in ALLOCATORS}
_NAMED = {a: re.compile(r'\bsub_%08X\b' % a) for a in list(ALLOCATORS) + list(PICKS)}


def size_text(addr, n):
    """`bytes allocator: 1744 B` / `units allocator: 109 x 16 = 1744 B` for allocator addr asked for r3 = n"""
    what, unit, _c = ALLOCATORS[addr]
    if unit == 1:
        return '%s: %d B' % (what, n)
    return '%s: %d x %d = %d B' % (what, n, unit, n * unit)


def gloss_line(ln):
    """one line glossed: each allocator call with a numeric size gets its size in bytes; an allocator whose size is not a number gets one line-end tag; a
    line naming an allocator and its pick (or both allocators) gets the one-allocation marker; a pick call alone gets the pick text"""
    named = {a for a, rx in _NAMED.items() if rx.search(ln)}
    if not named or '[one allocation:' in ln or '= the allocator pick' in ln:
        return ln
    tags = []
    for a in sorted(named & set(ALLOCATORS)):
        n_inline = [0]

        def one(m, a=a, n_inline=n_inline):
            n_inline[0] += 1
            return m.group(0) + ' [%s]' % size_text(a, int(m.group(1), 0))
        ln = _SIZE[a].sub(one, ln)
        if not n_inline[0] and ' [%s:' % ALLOCATORS[a][0] not in ln:
            what, unit = ALLOCATORS[a][:2]
            tags.append(LOOSE % (a, what, 'bytes' if unit == 1 else '%d-byte units' % unit))
    allocs = named & set(ALLOCATORS)
    for p, (yes, no, _c) in sorted(PICKS.items()):
        pair = {yes, no}
        if allocs & pair and (p in named or pair <= allocs):
            tags.append(PAIR % p)
        elif p in named and re.search(r'\bsub_%08X(?: \([^()]*\))?\(' % p, ln):
            tags.append(PICK_TEXT % (p, yes, no))
    return ln + ('   ' + ' '.join(tags) if tags else '')


def gloss(text):
    """every line of text glossed (gloss_line); the line endings are kept"""
    if not any(('sub_%08X' % a) in text for a in _NAMED):
        return text
    return '\n'.join(gloss_line(ln) for ln in text.split('\n'))
