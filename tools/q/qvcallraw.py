r"""qvcallraw (S111 QMISS7): `q vcall OFF --class VT` when VT is a vtable with NO RTTI (the message box manager's 0x82047548): the call sites of slot OFF whose receiver is an
object of that vtable, as far as the code shows it, then the sites whose receiver is unknown. Called by qx7.vcall_main when no RTTI vtable / class matches --class.

The chain (each tier says how it knows):
  stores   the functions that store the vtable address (`lis+addi` / `lis+ori` rows of the code index with that value): the constructors (and the destructor that resets it)
  makers   the functions that call a constructor (call / tail edges) and the constructors themselves
  holders  the globals a maker stores a pointer to (`lis+stw` rows). `verified` = the maker's decomp stores the constructor call's RESULT there (`[0xG] = ret#K` with K the constructor call);
           `candidate` = stored in the function that builds the object, the value not shown to be the object: its sites are listed as unknown receiver, marked CANDIDATE
  sites    tier 1 SAME FUNCTION   the vtable was stored at +0 of the receiver in the calling function itself (vcall.cls)
           tier 2 HOLDER          the receiver is a global read (`global 0xG`) of a holder (verified; a candidate holder is marked)
           tier 3 THIS OF A SLOT  `this` of a function that sits in a slot of this vtable (the object may also be a derived class)
           tier 4 CLASS FLOW      the class flow (qclassflow) resolved the site to the slot's function (icall exact / narrow / cand) and the receiver is not named above: the vtable itself is not named
  other    every other site at that slot offset is listed as `unknown receiver` (any object, slot offset OFF); a site whose class is known to be ANOTHER vtable is counted, not listed.
A missing site is never "no caller": an object reached through a field, an argument or a call result is tier 4 or unknown.
"""
import json
import re
import sys

VT_RX = re.compile(r'(?:0x|sub_)?([0-9A-Fa-f]{8})$')


def parse(c):
    m = VT_RX.fullmatch(c.strip())
    return int(m.group(1), 16) if m else None


def is_raw_vtable(icon, img, addr):
    """a 4-aligned image address whose first word is a function start and which no RTTI vtable covers"""
    if addr is None or addr & 3:
        return False
    for vt, ns in icon.execute('SELECT vt, nslots FROM rtti_vtable WHERE vt <= ? ORDER BY vt DESC LIMIT 1', (addr,)):
        if addr < vt + 4 * max(ns, 1):
            return False
    w = img.word(addr)
    return w is not None and icon.execute('SELECT 1 FROM funcs WHERE addr = ?', (w,)).fetchone() is not None


def stores_of(icon, addr):
    return [(r[0], r[1], r[2]) for r in icon.execute("SELECT func, site, op FROM imms WHERE value = ? AND op LIKE 'lis+%' ORDER BY func, site", (addr,))]


def table_funcs(icon, img, addr):
    """the functions in the slots of the vtable at addr (the index's table length, else the run of function words)"""
    r = icon.execute('SELECT len FROM tables WHERE start = ?', (addr,)).fetchone()
    n = r[0] if r else None
    out, i = [], 0
    while n is None or i < n:
        w = img.word(addr + 4 * i)
        if w is None or icon.execute('SELECT 1 FROM funcs WHERE addr = ?', (w,)).fetchone() is None:
            break
        out.append(w)
        i += 1
    return out


def holders_of(icon, ctors, decomp=None):
    """-> {global: {'maker': function, 'via': ctor, 'verified': bool}} (see the module docstring)"""
    makers = {}
    for c in ctors:
        makers.setdefault(c, c)
        for (src,) in icon.execute("SELECT DISTINCT src FROM edges WHERE dst = ? AND kind IN ('call', 'tail')", (c,)):
            makers.setdefault(src, c)
    out = {}
    for m, via in sorted(makers.items()):
        for (g,) in icon.execute("SELECT DISTINCT value FROM imms WHERE func = ? AND op IN ('lis+stw', 'lis+std') AND value >= ? AND value < ?", (m, 0x82000000, 0x84000000)):
            if icon.execute('SELECT 1 FROM funcs WHERE addr = ?', (g,)).fetchone():
                continue
            ver = False
            if decomp is not None:
                try:
                    lines = decomp(m)
                except Exception:
                    lines = []
                calls = set()
                for l in lines:
                    cm = re.search(r'call#(\w+) (?:sub_)?%08X' % via, l) or re.search(r'call#(\w+) sub_%08X' % via, l)
                    if cm:
                        calls.add(cm.group(1))
                for l in lines:
                    sm = re.search(r'\[0x%08X\] = ret#(\w+)' % g, l)
                    if sm and sm.group(1) in calls:
                        ver = True
            prev = out.get(g)
            if prev is None or (ver and not prev['verified']):
                out[g] = {'maker': m, 'via': via, 'verified': ver}
    return out


def run(icon, v, img, addr, off, a, names, cnames, slot_of, hx, decomp=None):
    """the answer for `q vcall OFF --class <raw vtable>`; v = the vcall db, a = the parsed vcall arguments (.json, .limit, .all). -> exit code"""
    slot_t = img.word(addr + off)
    funcs_in = table_funcs(icon, img, addr)
    if slot_t is not None and icon.execute('SELECT 1 FROM funcs WHERE addr = ?', (slot_t,)).fetchone() is None:
        slot_t = None
    st = stores_of(icon, addr)
    ctors = sorted({f for f, _, _ in st})
    hold = holders_of(icon, ctors, decomp)
    rows = v.execute('SELECT * FROM vcall WHERE off = ? ORDER BY site', (off,)).fetchall()
    nonvt = sum(1 for r in rows if not r['via_vt'])
    if not a.all:
        rows = [r for r in rows if r['via_vt']]
    in_table = set(funcs_in)
    flow = {}
    if slot_t is not None:
        for site, shape, status, how in v.execute("SELECT i.site, i.shape, i.status, t.how FROM icall_target t JOIN icall i ON i.site = t.site WHERE t.target = ? AND i.off = ?", (slot_t, off)):
            flow[site] = (status, how)
    tiers = {1: [], 2: [], 3: [], 4: [], 5: []}
    other = 0
    named = set()
    for r in rows:
        site = r['site']
        recv = r['recv'] or ''
        gm = re.fullmatch(r'global 0x([0-9A-Fa-f]{8})', recv)
        t, note = 5, ''
        if r['cls'] == addr:
            t = 1
        elif r['cls']:
            other += 1
            continue
        elif gm and int(gm.group(1), 16) in hold and hold[int(gm.group(1), 16)]['verified']:
            h = hold[int(gm.group(1), 16)]
            t, note = 2, 'holder %s: verified, stored from the result of the constructor call in sub_%08X' % (hx(int(gm.group(1), 16)), h['maker'])
        elif gm and int(gm.group(1), 16) in hold:
            note = 'global %s is only a CANDIDATE holder (stored in sub_%08X, which builds the object; not shown to be the object)' % (hx(int(gm.group(1), 16)), hold[int(gm.group(1), 16)]['maker'])
        elif r['this_recv'] and r['func'] in in_table:
            t, note = 3, 'this of a slot function of this vtable'
        elif r['this_recv'] and any(vt != addr for vt, _ in slot_of.get(r['func'], [])):
            other += 1
            continue
        elif site in flow:
            t, note = 4, 'class flow: %s (%s) resolved the site to slot function sub_%08X' % (flow[site][0], flow[site][1], slot_t)
        if t == 5 and not note:
            note = 'unknown receiver (any object, slot offset 0x%X)' % off
        named.add(site)
        tiers[t].append({'site': hx(site), 'func': 'sub_%08X' % r['func'], 'name': names.get(r['func'], ''), 'kind': r['kind'], 'receiver': recv, 'note': note,
                         'r3_is_receiver': bool(r['r3ok'])})
    # a class-flow site the vcall table does not hold (a non-`lwz 0(rY)` shape) is still listed once
    if a.json:
        print(json.dumps({'vtable': hx(addr), 'rtti': False, 'offset': off, 'slot': off // 4, 'slot_function': slot_t and 'sub_%08X' % slot_t,
                          'stores': [{'func': 'sub_%08X' % f, 'site': hx(s), 'op': o} for f, s, o in st],
                          'holders': [{'global': hx(g), 'maker': 'sub_%08X' % h['maker'], 'via_ctor': 'sub_%08X' % h['via'], 'verified': h['verified']} for g, h in sorted(hold.items())],
                          'sites_at_offset': len(rows), 'other_class_omitted': other,
                          'tiers': {'same_function': tiers[1], 'holder': tiers[2], 'this_of_slot': tiers[3], 'class_flow': tiers[4], 'unknown_receiver': tiers[5]}}, indent=1))
        return 0
    print('q vcall 0x%X (slot %d) --class %s: %s is a vtable with no RTTI%s' % (off, off // 4, hx(addr), hx(addr),
          ('; slot %d = sub_%08X' % (off // 4, slot_t)) if slot_t else '; its slot at that offset is not a function'))
    print('  vtable stores (constructors / destructor): ' + (', '.join('sub_%08X %s' % (f, hx(s)) for f, s, _ in st[:6]) + (' ...' if len(st) > 6 else '') if st else 'none in the code index (the vtable is only data)'))
    if hold:
        print('  holders (globals the constructing functions store a pointer to): ' + ', '.join('%s %s' % (hx(g), 'verified' if h['verified'] else 'candidate') for g, h in sorted(hold.items())[:8]))
    else:
        print('  holders: none found (no maker stores a global)')
    titles = {1: 'receiver built in the same function (vtable stored at +0)', 2: 'receiver is a holder global', 3: 'receiver is `this` of a slot function of this vtable',
              4: 'class flow resolved the slot function (vtable not named)', 5: 'unknown receiver (any object, slot offset 0x%X)' % off}
    lim = a.limit
    for t in (1, 2, 3, 4, 5):
        rs = tiers[t]
        print('  [%d] %s: %d site(s)' % (t, titles[t], len(rs)))
        for x in rs[:lim]:
            print('      %s  %-13s %-30s %-4s recv: %s%s%s' % (x['site'], x['func'], x['name'][:30], x['kind'], x['receiver'], ('  -- ' + x['note']) if x['note'] and (t != 5 or 'CANDIDATE' in x['note']) else '',
                                                              '' if x['r3_is_receiver'] else '  [FLAG: r3 at the call is not the receiver]'))
        if len(rs) > lim:
            print('      ... %d more (--limit N)' % (len(rs) - lim))
    if other:
        print('  (%d site(s) of this offset have a receiver whose class is known to be ANOTHER vtable: not listed)' % other)
    if not a.all and nonvt:
        print('  (%d more site(s) read the pointer from a field that is not `lwz rY,0(rZ)`: --all)' % nonvt)
    print('  (tiers 1-3 name this vtable; tier 4 names only the slot function; tier 5 is every other call at that slot offset: the receiver may be of this class)')
    return 0
