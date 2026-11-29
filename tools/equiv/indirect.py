"""S111 EQUIVINDIRECT: the equivalence tester's declared indirect calls (tools\\equiv\\equiv.py closure()).

A game function that calls through a register (bctrl: a vtable slot, a table word) or jumps to one (bctr without a jump table: an indirect
tail call, `tail *(` in q decomp) has no static callee. The tester used to refuse the whole target for a bctrl of the root and to see no
bctr at all. A test now DECLARES, per indirect call site (either kind), the guest functions the call may reach:
    equiv::Test::indirect = {{function, site offset, {target addresses}}, ...}     (equiv\\equiv_tests.cpp)
    list column 7: "0x8225E790+0x80=0x82000010,0x82000020;..."                   (function+site=targets;...)
A declared target is either a function the test STUBS (the coverage tier's OnEntry answers the indirect entry: src\\equiv\\equiv_cov.h) or a
game function the test lets run (it joins the allowlist with its own callees, whose own indirect calls need declaring in turn). A site the test
does not name stays a refusal, and so does a declaration that names no indirect call site of a function the closure reaches. A bctr that is
a jump table (`switch (` in q decomp: the SDK emits it as a switch over labels of the same function; every arm in generated\\default is a
goto) is no site.
Contains nothing from the game.
"""
import re

SECTION = re.compile(r'^== \[\d+/\d+\] q ', re.M)
COUNT = re.compile(r'^(sub_[0-9A-F]{8}): indirect calls \(bctrl\) (\d+), indirect jumps \(bctr\) (\d+)', re.M)
VCALL = re.compile(r'^\s*\+([0-9A-Fa-f]+)\s+vcall#[0-9A-Fa-f]+\b', re.M)
TAILJ = re.compile(r'^\s*\+([0-9A-Fa-f]+)\s+tail \*\(', re.M)      # an indirect tail jump (bctr, no table)
SWITCH = re.compile(r'^\s*\+([0-9A-Fa-f]+)\s+switch \(', re.M)     # a jump table (bctr over labels of the function)
WHERE = 'vcall#|tail [*][(]|switch [(]'
SUB = re.compile(r'^sub_[0-9A-F]{8}$')


def parse_decl(text, fname):
    """{(function name, site offset): [target addresses]} from the list column "0xFUNC+0xOFF=0xT1,0xT2;..." (empty = none)."""
    out = {}
    for item in filter(None, (text or '').split(';')):
        key, targets = item.rsplit('=', 1)
        f, off = key.split('+')
        out[(fname(int(f, 16)), int(off, 16))] = [int(t, 16) for t in targets.split(',') if t]
    return out


class Sites:
    """The indirect call sites of a function, from q: the counts (q callees: bctrl, bctr) and the offsets (q decomp: the vcall# rows for a
    bctrl, the `tail *(` rows for a bctr that is no jump table; its `switch (` rows are the jump tables). A site q's decomp does not place
    (more bctrl than distinct vcall# rows, more bctr than jump tables + indirect tail rows) is returned as None (it cannot be declared, so it
    is always a refusal)."""

    def __init__(self, qrun):
        self.qrun, self.cache, self.tails = qrun, {}, {}

    def load(self, names):
        names = [n for n in dict.fromkeys(names) if n not in self.cache and SUB.match(n)]
        if not names:
            return
        out = self.qrun('multi', *[f'callees {n} --depth 1' for n in names])
        counts = {m.group(1): (int(m.group(2)), int(m.group(3))) for m in COUNT.finditer(out)}
        lost = [n for n in names if n not in counts]
        if lost:
            raise SystemExit(f'equiv: q callees gave no indirect-call count for {", ".join(lost)}')
        need = [n for n in names if counts[n][0] or counts[n][1]]
        for n in names:
            self.cache[n] = []
        if need:
            out = self.qrun('multi', *[f'decomp {n} --where "{WHERE}"' for n in need])
            parts = SECTION.split(out)[1:]
            if len(parts) != len(need):
                raise SystemExit(f'equiv: q decomp answered {len(parts)} sections for {len(need)} functions')
            for n, text in zip(need, parts):
                calls = list(dict.fromkeys(int(m.group(1), 16) for m in VCALL.finditer(text)))   # distinct: a row printed twice is one site
                tails = list(dict.fromkeys(int(m.group(1), 16) for m in TAILJ.finditer(text)))
                tables = len(set(int(m.group(1), 16) for m in SWITCH.finditer(text)))
                nb, nj = counts[n]
                self.tails[n] = set(tails)
                self.cache[n] = (calls + [None] * max(0, nb - len(calls))
                                 + tails + [None] * max(0, nj - tables - len(tails)))

    def __call__(self, f):
        self.load([f])
        return self.cache.get(f, [])

    def kind(self, f, off):
        """'tail' for a bctr tail-jump site (its target is entered with the outer caller's lr), else 'call' (a bctrl: lr = site + 4)."""
        self.load([f])
        return 'tail' if off in self.tails.get(f, ()) else 'call'


HEAD = re.compile(r'^(\S+): indirect calls \(bctrl\)', re.M)


def real_names(qrun, addrs):
    """{sub_XXXXXXXX: q's own name} for declared target addresses (S111 EQUIVSAFE review): q callees names an import thunk's address by its
    import (__imp__XGetGameRegion), which the image's function table maps to the kernel function, not to a recompiled body."""
    names = [f'sub_{a:08X}' for a in dict.fromkeys(addrs)]
    if not names:
        return {}
    parts = SECTION.split(qrun('multi', *[f'callees {n} --depth 1' for n in names]))[1:]
    if len(parts) != len(names):
        raise SystemExit(f'equiv: q callees answered {len(parts)} sections for {len(names)} declared targets')
    out = {}
    for n, text in zip(names, parts):
        m = HEAD.search(text)
        out[n] = m.group(1) if m else n
    return out
