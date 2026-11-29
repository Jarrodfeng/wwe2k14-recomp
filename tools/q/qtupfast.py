"""S111 QMISS7: the faster JSON-lists-to-tuples of the per-function facts (qslice.tup).

`q look g:ADDR` on a hub global (g:0x839294B4) took 17-27 s alone and 107 s while other q processes ran: its struct scan decodes ~6,000 cached
function facts, and qslice.tup (one Python call per list AND per leaf, 7.1 million calls = 6.3 s of 17 s) is the biggest single cost.

qslice.py itself cannot be edited for this: qslice.code_sha hashes it, and a changed hash starts the 74,000-file facts cache (out/harness/index/slice)
over for every checkout. This module keeps the same function (same result for every input) and swaps it in at import by the verbs that decode facts
in bulk (qstruct): `qtupfast.install()`. The leaf test is made inline (a leaf is not a call), which is the whole saving.
"""


def tup(x):
    """JSON lists back to tuples, recursively (an expression holds no list of its own)"""
    if x.__class__ is list:
        return tuple([tup(i) if i.__class__ is list else i for i in x])
    return x


def install():
    """swap qslice.tup for the faster one (idempotent; qslice's internal calls look the name up in its module dict at call time) -> True when swapped"""
    import qslice
    if qslice.tup is tup:
        return False
    qslice.tup = tup
    return True
