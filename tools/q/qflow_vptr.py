r"""qflow_vptr (S112 FLOWGAPS item 4): the class table pointer read out of an object of a --class walk.

An object of a class (q consumers --class VT) is an origin where code stores the table VT into it (a V row: qflow_class.origins_class). An object whose
table pointer was COPIED from another object (a copy constructor: `lwz r11,0(r30); stw r11,0(r31)`) or loaded and kept (a table pointer in a register
or a global word) has no V row: it is not an origin, and its accesses are not walked. The copy has to read the pointer out of an object the walk DOES
reach (or out of a data word / a global the cuts of origins_class name), so the read is where it is caught:

    check(w, func, site, d, width, stride, fid, atom)   a read (R hit) that overlaps the first word of the object (the table pointer is at +0 of every
                                                        object origins_class starts from): the loaded word l:SITE is followed in the function's rows. A
                                                        plain 4-byte load whose word is only loaded through (the slot read of a virtual call: R rows), compared
                                                        (U cmp) or not read again is nothing. A word that is stored (H), passed (A), returned (T), copied into a
                                                        phi (C) or consumed by an unmodelled instruction (U) leaves: a cut (an indexed / lattice 4-byte read
                                                        loads the same word l:SITE: the same test). A read of the first word that is not a 4-byte load (8
                                                        bytes, a byte, a vector) is a cut: the pointer is in a value the walk does not follow.
The cut is named 'the class table pointer ...': a class walk is NOT PROVEN while it stands (the objects the pointer was stored into were not origins).
"""
import qflow

LEAVES = ('H', 'A', 'T', 'C')


def check(w, func, site, d, width, stride, fid, atom):
    if not qflow.dmatch(d, max(width or 1, 1), stride or 0, 0, 4):
        return
    if width == 4:      # the loaded word is l:SITE however the address was formed (an indexed read that reaches +0 loads the pointer at that index)
        for y in w.src.by_atom(func, 'l:%X' % site):
            if y[1] in LEAVES or (y[1] == 'U' and y[4] != 'cmp'):
                w.cut(func, site, atom, 'the class table pointer read here leaves in a value (%s row): the objects it reaches (a copy of the class) are not origins, '
                      'not walked' % y[1], 'the word at OBJ%s read at sub_%08X+0x%X' % (qflow.dtext(d), func, site - func), fid)
                return
        return
    w.cut(func, site, atom, 'the class table pointer is read here inside a %d-byte%s value: the pointer is not followed' % (
        width or 0, ' indexed / lattice' if (stride or d[1]) else ''), 'a read at OBJ%s%s' % (qflow.dtext(d), ' stride %d' % stride if stride else ''), fid)
