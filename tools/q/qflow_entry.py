r"""qflow_entry (S112 FLOWGAPS item 3): the registers a function reads at entry that the call rows do not carry.

The pass names a register nobody wrote in a function by its entry atom: a0 ... a7 (r3 ... r10: the A rows of every call site carry them), s (r1), and
e<n> for every other register (r0, r2, r11, r12, r13 ... r31). A call row exists for r3 ... r10 only, so a callee that READS r30 (or r12: this image's
LTCG code reads registers a caller leaves for it) is handed whatever the caller holds there without a row: the walk never enters it with the object in
that register. The walk cuts instead (qflow.Walk.entry_cuts: every direct / tail / cond / icall-named callee of a function the walk has a fact in).

r13 is NOT such a register. It is no small-data base (a constant with small displacements): the generated code's r13 is the thread's PCR / thread block
pointer (docs\native\mem_tier_e_kernel_objects.md: "the recompiled code's r13 is the PCR"; 2,280 of the 2,293 R rows through e13 are `[r13]` itself, the
thread block word, and the allocator of the planted shapes reads it the same way). It is one value per thread, the same in every function, never a
pointer the walk starts from (an origin is an argument r3 ... r10, a return, a global's word or a class object) and a store of the object through it is
an H row into a base that is not tracked (an escape cut). PCR_REG is therefore left out.

    entry_regs(src, func) -> [register numbers]   the registers (past r10, not r13) with a real use at entry: an R / W / A / T / V / B row, a U row that is
                                                   not a compare, an H row into a base that is not the frame (a spill into the frame is no flow), or a
                                                   C row into a phi atom that has one (followed 3 phis deep)
"""
USES = ('R', 'W', 'A', 'T', 'V', 'B')
PCR_REG = 13
PHI_DEPTH = 3


def _use(kind, x1):
    return kind in USES or (kind == 'U' and x1 != 'cmp') or (kind == 'H' and x1 != 's')


def entry_regs(src, func):
    memo = src.entry_memo
    r = memo.get(func)
    if r is not None:
        return r
    if src._cache.get(func) is None and src.con is not None:      # the flow index: two indexed probes, not the whole function's rows
        rows = [(x[0], x[1], x[2]) for x in src.con.execute("SELECT atom, kind, x1 FROM ev WHERE func = ? AND atom GLOB 'e[0-9]*'", (func,))]

        def of(atom):
            return [(x[0], x[1]) for x in src.con.execute('SELECT kind, x1 FROM ev WHERE func = ? AND atom = ?', (func, atom))]
    else:
        by = src.rows(func)[0]
        rows = [(a, x[1], x[4]) for a, ys in by.items() if a[:1] == 'e' and a[1:].isdigit() for x in ys]

        def of(atom):
            return [(x[1], x[4]) for x in by.get(atom, ())]
    regs = set()
    for atom, kind, x1 in rows:
        n = int(atom[1:])
        if n == PCR_REG or n in regs:
            continue
        if _use(kind, x1):
            regs.add(n)
        elif kind == 'C':
            todo, seen = [(x1, 0)], set()
            while todo:
                phi, lv = todo.pop()
                if phi in seen or lv >= PHI_DEPTH:
                    continue
                seen.add(phi)
                for k2, y1 in of(phi):
                    if _use(k2, y1):
                        regs.add(n)
                        todo = []
                        break
                    if k2 == 'C':
                        todo.append((y1, lv + 1))
    r = memo[func] = sorted(regs)
    return r
