r"""qflow_class_cases (S111 CONSRB lane C FLOWCLASS): the lane's planted cases and real acceptance cases, run by tools\q\qflow_selftest.py.

Planted (our own invented instruction sequences through qflow_pass.summary into qflow_selftest.Plant's in-memory indexes; each case FAILED on the walk as
lane B left it, or could not be asked there):
  must bit    MF passes phi(a0, a1) as r3 and OBJ as r4 to ST, which stores r4 into [r3 + 8]: an escape cut, not only a self hold
  byte read   a cell OBJ+16 that holds OBJ, read by lbz in BR and stored elsewhere: a cut (a byte-copy loop moves the pointer)
  frame copy  OBJ stored into an escaped stack slot whose address goes to FC, which block-copies 16 bytes from it: a cut
  copy alias  CP block-copies OBJ+8..+23 into another buffer and RDR reads the copy at +4 (= OBJ+12, listed 'in the copy') and +40 (outside: not listed)
  class       --class TC: the constructor's +68 store, the reads of +68 through the constructor's caller and the slot function; the derived class's slot
              function (constructor chain DC2 -> KC) too; an unrelated reader of +68 not listed
  field       --field 36 --from FL: the word loaded at +36 is the origin; its +8 read is listed
  value       --value: a U row (rlwinm of the value) is a consumer (rw U); without --value it is a cut
  lead class  a receiver call (icall open) on an --arg object whose class was seen without its birth: the cut stands and the stored table's slot
              target MB is entered as a LEAD (its +20 read marked lead)
  typed hold  OBJ stored into +12 of an object whose vptr store names table TT: TT's slot function MT reads +12 back: its +52 read of OBJ is a LEAD
  receiver    the return of slot function RF goes to the slot +4 sites that read r3: CA1 (its receiver born of class TY, slot +4 = OF) and CA2 (born TX,
              slot +4 = RF) both get it (FLOWCLASS review: the born-class exclusion that dropped CA1 is gone, qflow_class's docstring says why)
  class cuts  (FLOWCLASS review) --class TS: a static object of the class (a vptr store at a constant address) and a function that builds TS's address
              with no vptr row (a stack-built object) are cuts; --class TC --field 68 carries the class walk's cuts into the field walk
Real (--real): case 1 (MC_SAVEBYTES, block copies), case 4 (MC_REMAIN Q16.4, --class), case 5's re-entry and case 3's verdict / cuts.
"""
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qflow  # noqa: E402
import qflow_class  # noqa: E402


def lis_addi(reg, addr):
    hi, lo = addr >> 16, addr & 0xFFFF
    if lo >= 0x8000:
        hi += 1
        lo -= 0x10000
    return ['lis %s,%d' % (reg, hi - 0x10000 if hi >= 0x8000 else hi), 'addi %s,%s,%d' % (reg, reg, lo)]


MEMCPY = 0x82409F00


def build_plant(Plant):
    P = Plant()
    P.copiers = {MEMCPY: (4, 3, 5)}
    P.add(MEMCPY, ['blr'])
    f = {}
    # must bit
    f['MF'], f['ST'] = 0x82405000, 0x82405100
    P.add(f['ST'], ['stw r4,8(r3)', 'blr'])
    P.add(f['MF'], ['mr r30,r3', 'cmpwi cr6,r5,0', 'beq cr6,@L', 'mr r3,r4', 'L:', 'mr r4,r30', 'bl 0x%08x' % f['ST'], 'blr'])
    # byte read over a held cell
    f['SHB'], f['BR'] = 0x82405200, 0x82405300
    P.add(f['BR'], ['lbz r5,17(r3)', 'stb r5,0(r4)', 'blr'])
    P.add(f['SHB'], ['stw r3,16(r3)', 'bl 0x%08x' % f['BR'], 'blr'])
    # frame copy: OBJ in an escaped stack slot, block-copied by the callee
    f['FS'], f['FC'] = 0x82405400, 0x82405500
    P.add(f['FC'], ['mr r4,r3', 'lwz r3,0(r13)', 'li r5,16', 'bl 0x%08x' % MEMCPY, 'lwz r7,4(r3)', 'lwz r8,12(r7)', 'blr'])
    P.add(f['FS'], ['mr r30,r3', 'stwu r1,-64(r1)', 'stw r30,24(r1)', 'addi r3,r1,20', 'bl 0x%08x' % f['FC'], 'addi r1,r1,64', 'blr'])
    # copy alias
    f['CP'], f['RDR'] = 0x82405600, 0x82405700
    P.add(f['RDR'], ['lwz r5,4(r3)', 'lwz r6,40(r3)', 'blr'])
    P.add(f['CP'], ['mr r30,r3', 'lwz r31,0(r13)', 'mr r3,r31', 'addi r4,r30,8', 'li r5,16', 'bl 0x%08x' % MEMCPY, 'mr r3,r31', 'bl 0x%08x' % f['RDR'], 'blr'])
    # class: TC (ctor KC stores TC then +68), caller NEWC, slot function MC; derived TD2 (ctor DC2 calls KC then stores TD2), slot MD2; OTHER unrelated
    TC, TD2 = 0x82015000, 0x82015100
    f['TC'], f['TD2'] = TC, TD2
    f['KC'], f['NEWC'], f['USEC'], f['MC'], f['DC2'], f['MD2'], f['OTHER'], f['ALC'], f['DUMC'] = (
        0x82405800, 0x82405900, 0x82405A00, 0x82405B00, 0x82405C00, 0x82405D00, 0x82405E00, 0x82405F00, 0x82406000)
    P.add(f['DUMC'], ['blr'])
    P.add(f['MC'], ['lwz r4,68(r3)', 'blr'])
    P.add(f['MD2'], ['lwz r4,68(r3)', 'lwz r5,72(r3)', 'blr'])
    P.add(f['OTHER'], ['lwz r4,68(r3)', 'blr'])
    P.add(f['USEC'], ['lwz r4,68(r3)', 'blr'])
    P.add(f['ALC'], ['lwz r3,0(r13)', 'blr'])
    P.table(TC, [f['DUMC'], f['MC']])
    P.table(TD2, [f['DUMC'], f['MD2']])
    P.add(f['KC'], lis_addi('r11', TC) + ['stw r11,0(r3)', 'stw r5,68(r3)', 'blr'])
    P.add(f['NEWC'], ['bl 0x%08x' % f['ALC'], 'mr r31,r3', 'li r5,1', 'bl 0x%08x' % f['KC'], 'mr r3,r31', 'bl 0x%08x' % f['USEC'], 'blr'])
    P.add(f['DC2'], ['mr r31,r3', 'bl 0x%08x' % f['KC'], 'mr r3,r31'] + lis_addi('r11', TD2) + ['stw r11,0(r3)', 'blr'])
    # field
    f['FL'] = 0x82406100
    P.add(f['FL'], ['lwz r4,36(r3)', 'lwz r5,8(r4)', 'blr'])
    # value
    f['VU'] = 0x82406200
    P.add(f['VU'], ['rlwinm r4,r3,2,0,29', 'stw r4,0(r13)', 'blr'])
    # lead class: OL calls [[a0]+4] (icall open), then BL stores TB on a0
    TB = 0x82015200
    f['TB'], f['OL'], f['BL'], f['MB'], f['DUMB'] = TB, 0x82406300, 0x82406400, 0x82406500, 0x82406600
    P.add(f['DUMB'], ['blr'])
    P.add(f['MB'], ['lwz r4,20(r3)', 'blr'])
    P.table(TB, [f['DUMB'], f['MB']])
    P.add(f['BL'], lis_addi('r11', TB) + ['stw r11,0(r3)', 'blr'])
    P.add(f['OL'], ['mr r31,r3', 'lwz r10,0(r3)', 'lwz r10,4(r10)', 'mtctr r10', 'bctrl', 'mr r3,r31', 'bl 0x%08x' % f['BL'], 'blr'])
    P.icall.append((f['OL'] + 16, f['OL'], 'call', 'U', None, None, 'open', 0))
    # typed hold: TH stores table TT on a1 and OBJ into [a1 + 12]; TT's slot function MT reads +12 then +52 of what it loaded
    TT = 0x82015300
    f['TT'], f['TH'], f['MT'], f['DUMT'] = TT, 0x82406700, 0x82406800, 0x82406900
    P.add(f['DUMT'], ['blr'])
    P.add(f['MT'], ['lwz r5,12(r3)', 'lwz r6,52(r5)', 'blr'])
    P.table(TT, [f['DUMT'], f['MT']])
    P.add(f['TH'], lis_addi('r11', TT) + ['stw r11,0(r4)', 'stw r3,12(r4)', 'blr'])
    # receiver class: RF (slot +4 of TX) returns a word; CA1 calls slot +4 of a born TY object, CA2 of a born TX object; both read r3 + 60 after
    TX, TY = 0x82015400, 0x82015500
    f['TX'], f['TY'] = TX, TY
    f['RF'], f['OF'], f['KX'], f['KY'], f['FX'], f['FY'], f['CA1'], f['CA2'], f['ALR'], f['DUMR'] = (
        0x82406A00, 0x82406B00, 0x82406C00, 0x82406D00, 0x82406E00, 0x82406F00, 0x82407000, 0x82407100, 0x82407200, 0x82407300)
    P.add(f['DUMR'], ['blr'])
    P.add(f['RF'], ['lwz r3,4(r13)', 'blr'])
    P.add(f['OF'], ['li r3,0', 'blr'])
    P.table(TX, [f['DUMR'], f['RF']])
    P.table(TY, [f['DUMR'], f['OF']])
    P.add(f['ALR'], ['lwz r3,0(r13)', 'blr'])
    P.add(f['KX'], lis_addi('r11', TX) + ['stw r11,0(r3)', 'blr'])
    P.add(f['KY'], lis_addi('r11', TY) + ['stw r11,0(r3)', 'blr'])
    P.add(f['FX'], ['bl 0x%08x' % f['ALR'], 'mr r31,r3', 'bl 0x%08x' % f['KX'], 'mr r3,r31', 'blr'])
    P.add(f['FY'], ['bl 0x%08x' % f['ALR'], 'mr r31,r3', 'bl 0x%08x' % f['KY'], 'mr r3,r31', 'blr'])
    for k, fac in (('CA1', 'FY'), ('CA2', 'FX')):
        P.add(f[k], ['bl 0x%08x' % f[fac], 'lwz r10,0(r3)', 'lwz r10,4(r10)', 'mtctr r10', 'bctrl', 'lwz r4,60(r3)', 'blr'])
        P.icall.append((f[k] + 16, f[k], 'call', 'V_open', 4, 'ptr', 'offset', 2))
    return P, f


def planted(check, Plant, run_walk, hits_at, walk_cls=None):
    P, f = build_plant(Plant)
    src, tg = P.build(fan=24)
    r = run_walk(src, tg, qflow.origins_arg(f['MF'], 0))
    check('must bit: ST stores OBJ into [a0 + 8] where a0 = phi(OBJ, a1) upstream: an escape cut', any(c['func'] == f['ST'] and 'escape' in c['reason'] for c in r.cuts.values()),
          list(r.cuts.values()))
    check('must bit twin: the self hold is still followed (OBJ+8 holds OBJ)', bool(hits_at(r, 0, f['ST'])) or bool(hits_at(r, 8, f['ST'])), r.hits)
    r = run_walk(src, tg, qflow.origins_arg(f['SHB'], 0))
    check('byte read: BR\'s lbz over the cell OBJ+16 that holds OBJ is a cut', any(c['func'] == f['BR'] and c['atom'] == 'held' for c in r.cuts.values()), list(r.cuts.values()))
    check('byte read twin: BR\'s read is a hit at +17', bool(hits_at(r, 17, f['BR'])), r.hits)
    r = run_walk(src, tg, qflow.origins_arg(f['FS'], 0))
    check('frame copy: FC block-copies the escaped stack slot that holds OBJ: a cut', any(c['func'] == f['FC'] and 'block copy' in c['reason'] for c in r.cuts.values()),
          list(r.cuts.values()))
    r = run_walk(src, tg, qflow.origins_arg(f['CP'], 0))
    h = hits_at(r, 12, f['RDR'])
    check('copy alias: RDR reads +4 of the copy of OBJ+8..+23: listed as OBJ+12, in the copy', bool(h) and 'in the copy' in h[0]['how'], r.hits)
    check('copy alias twin: RDR\'s +40 of the copy lies outside the window: not listed', not hits_at(r, 48, f['RDR']), hits_at(r, 48))
    facts, info = qflow_class.origins_class(src, tg, f['TC'])
    r = run_walk(src, tg, facts)
    check('class: the constructor KC writes +68', any(h['rw'] == 'W' for h in hits_at(r, 68, f['KC'])), r.hits)
    check('class: the reads of +68 through the constructor\'s caller (USEC) and the slot function MC', bool(hits_at(r, 68, f['USEC'])) and bool(hits_at(r, 68, f['MC'])), r.hits)
    check('class: the derived class\'s slot function MD2 (constructor chain DC2 -> KC) reads +68', bool(hits_at(r, 68, f['MD2'])), (info, r.hits))
    check('class twin: OTHER\'s +68 read of an unrelated argument is not listed', not hits_at(r, 68, f['OTHER']))
    r = run_walk(src, tg, qflow_class.origins_field(src, 36, [f['FL']]))
    check('field: the word loaded at +36 in FL is the origin: its +8 read is listed', bool(hits_at(r, 8, f['FL'])), r.hits)
    r = run_walk(src, tg, qflow_class.origins_field(src, 36, [f['MB']]))
    check('field (review): --field 36 --from MB (no load at +36 there) is NO ORIGIN, not a NO READER [C]', qflow.verdict(r, 'field')[0].startswith('verdict: NO ORIGIN'),
          qflow.verdict(r, 'field')[:1])
    r = qflow.walk(src, tg, qflow.origins_arg(f['VU'], 0), value=True, walk_cls=walk_cls)
    check('value: the rlwinm of the value is a consumer (rw U)', any(h['rw'] == 'U' and h['func'] == f['VU'] for h in r.hits.values()), r.hits)
    r = run_walk(src, tg, qflow.origins_arg(f['VU'], 0))
    check('value twin: without --value it is a cut', any(c['func'] == f['VU'] for c in r.cuts.values()), list(r.cuts.values()))
    r = run_walk(src, tg, qflow.origins_arg(f['OL'], 0))
    h = hits_at(r, 20, f['MB'])
    check('lead class: the stored table\'s slot target MB is entered as a LEAD (+20 marked lead)', bool(h) and h[0]['mark'] == 'lead', r.hits)
    check('lead class twin: the open call stays a named cut', any(c['func'] == f['OL'] for c in r.cuts.values()), list(r.cuts.values()))
    r = run_walk(src, tg, qflow.origins_arg(f['TH'], 0))
    h = hits_at(r, 52, f['MT'])
    check('typed hold: TT\'s slot function MT reads +12 back: its +52 read is a LEAD', bool(h) and h[0]['mark'] == 'lead', r.hits)
    check('typed hold twin: the hold stays an escape row and a cut', any(e['func'] == f['TH'] for e in r.escapes.values()) and any(c['func'] == f['TH'] for c in r.cuts.values()))
    r = run_walk(src, tg, qflow.origins_ret(f['RF']))
    check('receiver: CA1 (born TY, slot +4 = OF) still receives RF\'s return (no born-class exclusion): its +60 read is listed', bool(hits_at(r, 60, f['CA1'])),
          hits_at(r, 60))
    check('receiver twin: CA2\'s receiver is born TX (slot +4 = RF): its +60 read is listed', bool(hits_at(r, 60, f['CA2'])), r.hits)
    # FLOWCLASS review: --class origins it cannot start are cuts
    TS = 0x82015800
    KS, BS, SB, DUMS = 0x82407800, 0x82407900, 0x82407A00, 0x82407B00
    P2, f2 = build_plant(Plant)
    P2.add(DUMS, ['blr'])
    P2.table(TS, [DUMS, DUMS])
    P2.add(KS, lis_addi('r11', TS) + ['stw r11,0(r3)', 'blr'])
    P2.add(BS, lis_addi('r11', TS) + lis_addi('r3', 0x83901000) + ['stw r11,0(r3)', 'blr'])
    P2.add(SB, lis_addi('r11', TS) + ['stwu r1,-64(r1)', 'stw r11,16(r1)', 'addi r1,r1,64', 'blr'])
    src2, tg2 = P2.build(fan=24)
    tg2.index_con.execute("INSERT INTO imms VALUES (?, ?, ?, 'lis+addi')", (SB, SB, TS))
    facts, info = qflow_class.origins_class(src2, tg2, TS)
    r = run_walk(src2, tg2, facts)
    check('class cuts: a static object of the class is a cut', any(c['func'] == BS and 'static object' in c['reason'] for c in r.cuts.values()), (info, list(r.cuts.values())))
    check('class cuts: a table builder with no vptr row (a stack-built object) is a cut', any(c['func'] == SB and 'no vptr-store row' in c['reason'] for c in r.cuts.values()),
          list(r.cuts.values()))
    check('class cuts twin: the heap object\'s constructor KS is an origin, not a cut', not any(c['func'] == KS for c in r.cuts.values()) and any(o[1] == KS for o in facts if o[0] == 'fact'))
    opts = type('O', (), {'depth': None, 'max_facts': qflow.MAX_FACTS, 'no_indirect': False})()
    org, _m, _t = qflow_class.origins_of(src2, tg2, '0x%08X' % TS, 0, None, opts)
    r = run_walk(src2, tg2, org)
    check('class cuts: --class --field carries the class walk\'s cuts (the static object) into the field walk', any('class walk' in c['reason'] for c in r.cuts.values()),
          list(r.cuts.values()))


def planted_walks():
    """the lane's rules, each broken by one wrong walk the planted suite must catch"""
    class MustIgnored(qflow.Walk):                 # every fact is a MUST (a phi-fed base is the object)
        def push(self, func, atom, d, ent, rank, parent, text, site=None, hops=0, may=False):
            return qflow.Walk.push(self, func, atom, d, ent, rank, parent, text, site, hops, False)

    class NarrowReadsIgnored(qflow.Walk):          # a byte / halfword read over a held cell is no cut (lane B)
        def wide_cut(self, func, site, d2, width, stride, cell, fid):
            if (width or 0) < 4:
                return None
            return qflow.Walk.wide_cut(self, func, site, d2, width, stride, cell, fid)

    class FrameCopiesIgnored(qflow.Walk):          # a block copy of an escaped stack slot is dropped (lane B)
        def cut(self, func, site, atom, reason, detail, parent):
            if 'block copy' in reason and 'stack slot' in reason:
                return None
            return qflow.Walk.cut(self, func, site, atom, reason, detail, parent)

    class CopiesNotWalked(qflow.Walk):             # a block copy FROM the object is a read only, its destination not walked (lane B)
        def __init__(self, *a):
            qflow.Walk.__init__(self, *a)
            self.copies = _NoList()

    class LeadsDropped(qflow.Walk):                # an unborn class gives no LEAD edge
        def enter(self, callee, k, d2, cont, rank, fid, text, site, hops):
            if rank == qflow.RANK[qflow.LEAD] and text.startswith('LEAD: virtual'):
                return None
            return qflow.Walk.enter(self, callee, k, d2, cont, rank, fid, text, site, hops)

    class TypedHoldsDropped(qflow.Walk):           # a hold into another object's field gives no typed readers
        def typed_holds(self):
            return False

    class CutOriginsDropped(qflow.Walk):           # FLOWCLASS review: a ('cut', ...) origin (a static object, a stack-built one) is no cut
        def cut(self, func, site, atom, reason, detail, parent):
            if 'static object' in reason or 'no vptr-store row' in reason:
                return None
            return qflow.Walk.cut(self, func, site, atom, reason, detail, parent)
    return {'phi-fed base taken as the object (no must bit)': (MustIgnored, None), 'byte reads over a held cell ignored': (NarrowReadsIgnored, None),
            'block copy of an escaped stack slot ignored': (FrameCopiesIgnored, None), 'block copy destinations not walked': (CopiesNotWalked, None),
            'unborn class gives no lead': (LeadsDropped, None), 'typed-field holds give no readers': (TypedHoldsDropped, None),
            'class origins it cannot start are no cut': (CutOriginsDropped, None)}


class _NoList(list):
    def append(self, x):
        return None


# ------------------------------------------------------------------ the real cases of lane C (the flow index of this checkout)
def real(check, src, tg, run_walk):
    for off in (525458, 525485, 525491):
        t0 = time.time()
        r = run_walk(src, tg, qflow.origins_ret(0x827D9440))
        dt = time.time() - t0
        hs = [h for h in r.hits.values() if qflow.wanted(h, off, 1)]
        print('case 1 --off %d: %d facts, %d hits at the offset (%d [C], %d through a copy), %d cuts, %d block copies walked, %.1f s' % (
            off, r.facts, len(hs), sum(1 for h in hs if h['mark'] == 'exact'), sum(1 for h in hs if 'in the copy' in (h['how'] or '')), len(r.cuts), r.copies, dt))
        for line in qflow.verdict(r, 'ret', off)[:2]:
            print('    ' + line[:240])
        if off == 525458:
            cs = {c[0] for c in getattr(r, 'copy_sites', ())}
            # CONSRB case 1 names six copiers; sub_822CA008's copies are FROM its a0 (+12 / +76 / +332 / +424), and the walk reaches it only with r4 =
            # OBJ+525496 / +525592 (from sub_822CA740 +0xC): its a0 is not tied to the object, so its copies are no hop of this origin (printed, not checked)
            named = (0x822CA9C0, 0x827F2DC8, 0x82922138, 0x827AD550, 0x82893748)
            check('case 1: the copies of the block are block-copy hops (%s)' % ', '.join('sub_%08X' % x for x in named), all(x in cs for x in named),
                  ['sub_%08X' % x for x in named if x not in cs])
            ca = sorted({p[1][:90] for p in r.parents.values() if p[2] == 0x822CA008})
            print('    case 1: sub_822CA008 (CONSRB\'s +0xDC copy) is %s; reached by: %s' % ('a block-copy hop' if 0x822CA008 in cs else 'no block-copy hop', '; '.join(ca[:3]) or 'nothing'))
            check('case 1: no depth cut (the walk has no depth)', not any(c['reason'].startswith('depth') for c in r.cuts.values()))
            check('case 1: wall time under 10 s', dt < 10, dt)
    r = run_walk(src, tg, qflow.origins_ret(0x827D9440))
    check('case 1 control: --off 525456 still finds the defaults store in sub_822CEBA8',
          any(h['func'] == 0x822CEBA8 and h['rw'] == 'W' for h in r.hits.values() if qflow.wanted(h, 525456, 1)))
    # case 4: MC_REMAIN Q16.4
    t0 = time.time()
    facts, info = qflow_class.origins_class(src, tg, 0x821B35A8)
    r4 = run_walk(src, tg, facts)
    dt = time.time() - t0
    w68 = [h for h in r4.hits.values() if qflow.wanted(h, 68, 1, 'W') and not h['stride'] and not h['d'][1]]
    r68 = [h for h in r4.hits.values() if qflow.wanted(h, 68, 1, 'R')]
    print('case 4 --class 0x821B35A8 --off 68: %d origin facts (%d tables, %d vptr stores, %d constructors, %d slot functions); %d facts, %d writes, %d reads, %d cuts, %.1f s' % (
        len(facts), len(info['tables']), info['vrows'], info['ctors'], info['slots'], r4.facts, len(w68), len(r68), len(r4.cuts), dt))
    for line in qflow.verdict(r4, 'class', 68, 0, 'W')[:2]:
        print('    ' + line[:240])
    check('case 4: the writer sub_83328D40 +0x38 is listed', any(h['site'] == 0x83328D78 for h in w68), sorted('0x%08X' % h['site'] for h in w68)[:12])
    check('case 4: the read at sub_83329160 0x8332918C is listed', any(h['site'] == 0x8332918C for h in r68), sorted('0x%08X' % h['site'] for h in r68)[:12])
    print('    case 4 writers of +68: %s' % ', '.join(sorted('sub_%08X+0x%X [%s]' % (h['func'], h['site'] - h['func'], 'C' if h['mark'] == 'exact' else 'L') for h in w68)[:12]))


def real_reentry(r5):
    """case 5's re-entry line (qflow_selftest.real prints it)"""
    sm = [h for h in r5.hits.values() if qflow.wanted(h, 11656, 1) and h['func'] == 0x82842868]
    return sm
