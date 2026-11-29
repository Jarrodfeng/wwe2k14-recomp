"""Self-test of the layout layer (S111 LAYOUTLAYER): `py -I tools/q/qlayout_selftest.py [--no-real]`   (0 game runs)

A. The spec grammar: valid specs parse to the right kind, invalid ones are refused (each refusal is a planted twin of a valid form).
B. The claims form: a ```claims block with a `layout` TYPE column parses through tools/handback/claims.py (kind layout, the spec in the
   typed dict); a bad spec is refused; an embedded row marked C is refused by qfactkey.check_typed when no constructor stores the vptr,
   accepted when one does (a stub index with and without the store).
C. Loading: typed rows -> settled facts; the reviewed overrides file (a row without a reviewer / a reason is refused).
D. The overlay on planted recovered rows (the dicts qstruct.build_rows makes): a claim with an offset becomes an overlay row on the right
   class only (a twin class with the same offset is not shown); a subobject's vtable fact lands at the outer offset; a member of a record
   array matches only the row with that stride; a recovered access that CONTRADICTS the settled kind is flagged (width, float-ness, a
   vptr stored in a settled value / pointer, a non-vtable constant in an embedded object's first word, the slot address handed on for a
   settled pointer); a clean access is not; a fact no row reaches is listed "settled, not seen". Each flag check has its twin: the
   same planted row against a WRONG settled kind must show a different answer.
E. The real lookups on the local tree (db/claims/s111_LAYOUTLAYER.json lodged): HMCl +300 shows EMBEDDED (the legend), the SmartMenu list
   record +1576 (record +188) shows the position map, the pause widget +76 shows the press word; q struct prints the overlay under the
   recovered row. SKIPs with --no-real or without the claims file.
Exit 0 = all pass, 1 = a check failed, 2 = a planted twin was NOT caught.
"""
import importlib.util
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import qlayout  # noqa: E402

FAILS, TWINS_MISSED = [], []


def check(name, cond, detail=''):
    if not cond:
        FAILS.append(f'{name}: {detail}')
        print(f'FAIL {name} {detail}')
    else:
        print(f'ok   {name}')


def twin(name, cond):
    """a planted wrong expectation: `cond` is the check run against it; it must be False"""
    if cond:
        TWINS_MISSED.append(name)
        print(f'TWIN NOT CAUGHT {name}')
    else:
        print(f'ok   twin {name} (the wrong expectation fails)')


def refused(fn, *a):
    try:
        fn(*a)
    except qlayout.LayoutError:
        return True
    return False


class T:
    """a stand-in for qstruct.Target"""
    def __init__(self, vt, subs=(), globs=(), ctor_fn=None):
        self.vt, self.subs, self.globals, self.ctor_fn = vt, list(subs), set(globs), ctor_fn
        self.label = f'class 0x{vt:08X}'


def row(off, widths=(4,), kinds=('u32',), reads=1, writes=0, passed=0, values=(), stride=(), subobject=None, name='f'):
    return {'off': off, 'stride': list(stride), 'widths': list(widths), 'kinds': list(kinds), 'reads': reads, 'writes': writes,
            'passed': passed, 'values': list(values), 'name': name, 'subobject': subobject}


def trow(key, spec_label, mark='C', note='docs/research/s111/PLANT.md', ev='planted'):
    return {'kind': 'layout', 'key': key, 'name': spec_label, 'mark': mark, 'note': note, 'claim': 'planted', 'evidence': ev, 'file': 'plant.json'}


def part_a():
    p = qlayout.parse_spec
    check('A value', p('value')['kind'] == 'value' and p('value:u16')['type'] == 'u16')
    check('A ptr', p('ptr:0x82048738')['vt'] == 0x82048738 and p('ptr')['vt'] is None)
    e = p('embedded:0x820486E8:64')
    check('A embedded', e['kind'] == 'embedded' and e['vt'] == 0x820486E8 and e['size'] == 64)
    a = p('array:4x?:value*5292')
    check('A array member of a record', a['stride'] == 4 and a['count'] is None and a['outer'] == 5292 and a['elem'] == 'value')
    check('A array of embedded objects', p('array:20x3:0x82000100')['elem'] == '0x82000100')
    for bad in ('', 'embedded', 'embedded:0x1', 'value:u99', 'array:4', 'array:0x3', 'ptr:xyz', 'blob', 'value u16', 'value*2'):
        twin('A bad spec %r refused' % bad, not refused(p, bad))


def part_b():
    spec = importlib.util.spec_from_file_location('claims', os.path.join(REPO, 'tools', 'handback', 'claims.py'))
    cl = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(cl)
    good = ('```claims\n0x82331BC0 | C | the legend sits inside the object | evidence: planted | layout vt:0x82046C28+300 embedded:0x820486E8 legend\n```\n')
    rows = cl.parse_claims(good)
    check('B layout row parses', len(rows) == 1 and rows[0]['kind'] == 'layout' and rows[0]['typed']['spec']['kind'] == 'embedded'
          and rows[0]['key'] == 'vt:0x82046C28+300', rows and rows[0].get('typed'))
    bad = good.replace('embedded:0x820486E8', 'embedded')
    try:
        cl.parse_claims(bad)
        ok = False
    except cl.ClaimsError:
        ok = True
    check('B a bad spec is refused at parse', ok)
    twin('B a bad spec parsed', not ok)
    fk = cl.load_factkey()

    class Ix:
        def __init__(self, stores):
            self.stores = stores
            self.icon = None

        def known_vt(self, v):
            return True

        def embed_ok(self, o, k, i):
            return self.stores

    class Res:
        def __init__(self, stores):
            self.ix = Ix(stores)

        def resolve(self, a):
            return ('func', a)
    t = rows[0]['typed']
    errs_no = fk.check_typed(t, 0x82331BC0, 'C', Res(False))
    errs_yes = fk.check_typed(t, 0x82331BC0, 'C', Res(True))
    errs_l = fk.check_typed(t, 0x82331BC0, 'L', Res(False))
    check('B embedded C refused when no constructor stores the vptr', any('EMBEDDED' in e for e in errs_no), errs_no)
    check('B embedded C accepted when a constructor stores it', not errs_yes, errs_yes)
    check('B embedded L accepted without a store', not errs_l, errs_l)
    twin('B embedded C with no store passes', not errs_no)


def part_c():
    facts = qlayout.load_facts([trow('vt:0x82200000+300', 'embedded:0x82200200 legend'), {'kind': 'field', 'key': 'vt:0x82200000+4'}], overrides_path='')
    check('C one layout row -> one fact', len(facts) == 1 and facts[0]['label'] == 'legend' and facts[0]['off'] == 300 and facts[0]['note'] == 'PLANT')
    with tempfile.TemporaryDirectory() as td:
        p = os.path.join(td, 'ov.json')
        with open(p, 'w', encoding='utf-8') as f:
            json.dump({'rows': [{'key': 'g:0x83010200+8', 'spec': 'value:u32', 'label': 'reviewed word', 'mark': 'C', 'why': 'no claim states it',
                                 'reviewed': 'S111 test'}]}, f)
        fo = qlayout.load_facts([], overrides_path=p)
        check('C an override row loads, marked as an override', len(fo) == 1 and fo[0]['src'] == 'override' and 'override' in qlayout.fact_text(fo[0]))
        with open(p, 'w', encoding='utf-8') as f:
            json.dump({'rows': [{'key': 'g:0x83010200+8', 'spec': 'value:u32', 'label': 'x', 'mark': 'C'}]}, f)
        twin('C an override without a reviewer / reason loads', not refused(qlayout.load_facts, [], p))
    real = qlayout.load_facts([], overrides_path=qlayout.OVERRIDES)
    check('C the shipped overrides file parses', isinstance(real, list))


def part_d():
    A, B = 0x82200000, 0x82300000
    sub = 0x82200100
    facts = qlayout.load_facts([
        trow(f'vt:0x{A:08X}+300', 'embedded:0x82200200 legend'),
        trow(f'vt:0x{A:08X}+364', 'value:u16 small id'),
        trow(f'vt:0x{A:08X}+40', 'ptr:0x82200300 owner'),
        trow(f'vt:0x{A:08X}+48', 'value:f32 scale'),
        trow(f'vt:0x{A:08X}+1408', 'value:u32*5292 count'),
        trow(f'vt:0x{A:08X}+9999', 'value gone'),
        trow(f'vt:0x{sub:08X}+4', 'value:u32 sub word'),
        trow('g:0x83010200+20', 'value from global'),
        trow(f'vt:0x{B:08X}+300', 'value:u32 TWIN class word'),
    ], overrides_path='')
    t = T(A, subs=[(32, sub, 1)], globs=[0x83010200])
    rows = [row(300, values=('0x82200200',), passed=2, reads=1, writes=1, name='f_0x12C_u32'),
            row(364, widths=(4,)),                                    # settled u16, accessed as 4 bytes
            row(40, subobject='0x82200300'),                          # settled ptr, a ctor stores a vptr there
            row(48, kinds=('u32',)),                                  # settled f32, only integer accesses
            row(1408, stride=(5292,)),                                # member of the 5292 record: matches this stride
            row(36),                                                  # sub word at 32 + 4
            row(20),                                                  # the global's fact
            row(1408)]                                                # no stride: not the record member
    head, unseen = qlayout.annotate(t, rows, facts)
    by = {(r['off'], tuple(r['stride'])): r for r in rows}
    r300, r364, r40, r48 = by[(300, ())], by[(364, ())], by[(40, ())], by[(48, ())]
    check('D claim with an offset -> overlay on its row', r300['settled'] and 'EMBEDDED 0x82200200' in r300['settled'][0] and r300['name'] == '[C] legend', r300)
    check('D a clean embedded row has no flag, the hand-off is confirmed', not r300['flags'] and any(x.startswith('ok ') for x in r300['layout_text']), r300['layout_text'])
    twin('D the twin class word shows on this class', any('TWIN' in s for r in rows for s in r['settled']))
    check('D width contradiction flagged', any('width' in x for x in r364['flags']), r364['flags'])
    check('D a vptr stored in a settled pointer flagged', any('embedded object' in x for x in r40['flags']), r40['flags'])
    check('D settled f32 accessed as integer flagged', any('f32' in x for x in r48['flags']), r48['flags'])
    check('D a subobject vtable fact lands at the outer offset', by[(36, ())]['settled'] and 'sub word' in by[(36, ())]['settled'][0])
    check('D a global fact lands on the class holding it', by[(20, ())]['settled'] and 'from global' in by[(20, ())]['settled'][0])
    check('D a record member matches only the row with that stride', by[(1408, (5292,))]['settled'] and not by[(1408, ())]['settled'])
    check('D a fact no row reaches is listed settled-not-seen', any(u['off'] == 9999 for u in unseen) and any('not seen' in h for h in head), (unseen, head))
    # the twins: the same recovered row against a WRONG settled kind must answer differently
    wrong = qlayout.load_facts([trow(f'vt:0x{A:08X}+364', 'value:u32 small id')], overrides_path='')
    r2 = [row(364, widths=(4,))]
    qlayout.annotate(T(A), r2, wrong)
    twin('D the width flag fires when the settled width MATCHES', bool(r2[0]['flags']))
    wrong = qlayout.load_facts([trow(f'vt:0x{A:08X}+40', 'embedded:0x82200300 inner')], overrides_path='')
    r3 = [row(40, subobject='0x82200300', values=('0x82200300',))]
    qlayout.annotate(T(A), r3, wrong)
    twin('D a vptr store flags an EMBEDDED settled word', bool(r3[0]['flags']))
    # an embedded first word written with a non-vtable constant, and a P hand-off of a settled pointer slot
    f_emb = qlayout.load_facts([trow(f'vt:0x{A:08X}+300', 'embedded:0x82200200 legend')], overrides_path='')
    r4 = [row(300, values=('0', '0x82200200'), writes=2)]
    qlayout.annotate(T(A), r4, f_emb)
    check('D a non-vtable constant at an embedded first word flagged', any('not a vtable' in x for x in r4[0]['flags']), r4[0]['flags'])
    f_ptr = qlayout.load_facts([trow(f'vt:0x{A:08X}+300', 'ptr:0x82200200 pointer')], overrides_path='')
    r5 = [row(300, passed=3)]
    qlayout.annotate(T(A), r5, f_ptr)
    check('D the address of a settled pointer slot handed on is flagged', any('handed to a callee' in x for x in r5[0]['flags']), r5[0]['flags'])
    r6 = [row(300, passed=3)]
    qlayout.annotate(T(A), r6, f_emb)
    twin('D a P hand-off flags an EMBEDDED word', bool(r6[0]['flags']))
    # inside an embedded object's size
    f_sz = qlayout.load_facts([trow(f'vt:0x{A:08X}+300', 'embedded:0x82200200:64 legend')], overrides_path='')
    r7 = [row(300), row(340)]
    qlayout.annotate(T(A), r7, f_sz)
    check('D an offset inside the embedded size is marked inside it', any('inside the embedded' in x for x in r7[1]['layout_text']), r7[1]['layout_text'])
    r8 = [row(300), row(464)]
    qlayout.annotate(T(A), r8, f_sz)
    twin('D an offset past the embedded size is marked inside it', any('inside the embedded' in x for x in r8[1]['layout_text']))
    lines = qlayout.settled_lines(T(A, subs=[(32, sub, 1)], globs=[0x83010200]), facts)
    check('D --settled lists the facts by offset', lines[0].endswith('%d settled facts' % len(qlayout.target_facts(T(A, subs=[(32, sub, 1)], globs=[0x83010200]), facts))) and len(lines) > 5)
    check('D --settled of an unkeyed class says so', 'none' in qlayout.settled_lines(T(0x82999999), facts)[1])


def q(args, timeout=280):
    r = subprocess.run([sys.executable, os.path.join(HERE, 'q.py')] + args, cwd=REPO, capture_output=True, text=True, timeout=timeout)
    return r.stdout + r.stderr


def part_e():
    cf = os.path.join(REPO, 'db', 'claims', 's111_LAYOUTLAYER.json')
    if not os.path.exists(cf):
        print('SKIP E: db/claims/s111_LAYOUTLAYER.json not lodged')
        return
    with open(cf, encoding='utf-8') as f:
        rows = json.load(f)
    lay = [r for r in rows if r.get('kind') == 'layout']
    objs = {r['key'].rsplit('+', 1)[0].rsplit('-', 1)[0] for r in lay}
    check('E lodged layout rows', len(lay) >= 60, len(lay))
    print(f'     {len(lay)} layout rows on {len(objs)} object keys')
    o = q(['struct', '--settled', '0x82046C28'])
    check('E HMCl +300 is EMBEDDED (the legend)', any(l.strip().startswith('+300') and 'EMBEDDED 0x820486E8' in l and 'legend' in l for l in o.splitlines()), o[:400])
    twin('E HMCl +300 is a POINTER', any(l.strip().startswith('+300') and 'POINTER' in l for l in o.splitlines()))
    o = q(['struct', '--settled', '0x82037A74'])
    check('E SmartMenu list record +1576 (record +188) is the position map',
          any(l.strip().startswith('+1576') and 'position map' in l and '5292' in l for l in o.splitlines()), o[:600])
    o = q(['struct', '0x8201120C', '--range', '70-82'])
    ok = False
    lns = o.splitlines()
    for i, l in enumerate(lns):
        if l.strip().startswith('+76') and i + 1 < len(lns) and 'press word' in l and 'settled: value u32' in lns[i + 1]:
            ok = True
    check('E the pause widget +76 shows the press word under the recovered row', ok, o[-900:])


def main():
    part_a()
    part_b()
    part_c()
    part_d()
    if '--no-real' not in sys.argv:
        part_e()
    print()
    if TWINS_MISSED:
        print('TWINS NOT CAUGHT: ' + ', '.join(TWINS_MISSED))
        return 2
    if FAILS:
        print(f'{len(FAILS)} FAILED')
        return 1
    print('qlayout_selftest: all passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
