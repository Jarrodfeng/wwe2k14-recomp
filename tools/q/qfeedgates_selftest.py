"""Selftest of tools\\q\\qfeedgates.py (S111 FEEDGATES). 0 game runs; planted fields / flow databases in a temp folder.

Planted reads (the production Resolver + classify_rows + boundary + gate_text, in the production order):
  A abs 0x83000100  written by 0x82000010 in the fields index (root K)           -> known [field-K]
  B abs 0x83000200  written only in the flow index (W at K) by 0x82000030        -> known [flow-W]
  C abs 0x83000400  the destination of a block copy in sub 0x82000040            -> known [flow-B]
  D key g:83001000 +12  written by 0x82000020 through the struct key             -> known [field-key]
  E abs 0x83000300  nobody writes it                                             -> `writer unknown`, listed, NOT in the gates
  F a local base with no key, offset 12                                          -> `writer unknown`, its candidates (the +12 writers on any base) counted apart
  G a hook register                                                              -> `argument`
  H abs 0x83000500 with no store, image word non-zero                            -> `image data`
  I an indexed abs read                                                          -> `writer unknown` (never counted as written)
  J a physical read                                                              -> `span`
No row is dropped: rows out == rows in. The planted twin (a classifier that drops the rows without a writer) must FAIL the same check.
"""
import os
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qfeedgates as G   # noqa: E402
import qfeedkey   # noqa: E402

FAILS = []


def check(ok, what):
    print(('PASS ' if ok else 'FAIL ') + what)
    if not ok:
        FAILS.append(what)


def plant(tmp):
    f = sqlite3.connect(os.path.join(tmp, 'fields.db'))
    f.executescript('create table roots(id integer primary key, text text);'
                    'create table rows(func int, off int, width int, rw text, root int);')
    f.executemany('insert into roots values(?,?)', [(1, 'K'), (2, 'g:83001000'), (3, 'a0')])
    f.executemany('insert into rows values(?,?,?,?,?)', [
        (0x82000010, 0x83000100, 4, 'W', 1),
        (0x82000020, 12, 4, 'W', 2),       # the key's writer
        (0x82000099, 12, 4, 'W', 3),       # another base, same offset: a candidate only
        (0x82000011, 0x83000100, 4, 'R', 1)])
    f.commit()
    w = sqlite3.connect(os.path.join(tmp, 'flow.db'))
    w.executescript('create table ev(func integer, site integer, kind text, atom text, delta integer, x1, x2, x3);')
    w.executemany('insert into ev values(?,?,?,?,?,?,?,?)', [
        (0x82000030, 1, 'W', 'K', 0x83000200, 4, 0, 0),
        (0x82000031, 2, 'W', 'K', 0x830002F8, 16, 8, 0),         # indexed store (stride 8) from another base, its width overlaps: must NOT count for 0x83000300
        (0x82000040, 3, 'B', 'a0', 0, 'K', 0x83000400, 64)])
    w.commit()
    return f, w


def row(**kw):
    r = dict(file='src/x.h', line=1, func='f', reader='ReadWord', kind='field', addr='', base='ABS', off='', width='4', family='arena',
             status='none', old_status='none', key='', route='K', writers='', cand='')
    r.update(kw)
    return r


def main():
    tmp = tempfile.mkdtemp(prefix='feedgates_')
    fcon, flow = plant(tmp)
    ix = qfeedkey.Index(fcon)
    res = G.Resolver(fcon, flow, ix)
    handles_of = {'g:83001000': [('g', 'g:83001000')]}
    rows = [row(addr='0x83000100', off=str(0x83000100)),
            row(addr='0x83000200', off=str(0x83000200)),
            row(addr='0x83000400', off=str(0x83000400)),
            row(addr='g+12', base='g', off='12', key='g:83001000', route='global'),
            row(addr='0x83000300', off=str(0x83000300)),
            row(addr='obj+12', base='obj', off='12', route='unresolved'),
            row(kind='reg', addr='hook sub_82000050', base='reg', off='', route=''),
            row(addr='0x83000500', off=str(0x83000500), old_status='image'),
            row(addr='0x83000100+idx', off=str(0x83000100)),
            row(kind='phys', reader='PhysRead', addr='x', base='p', off='', route='')]
    n_in = len(rows)
    G.classify_rows(rows, handles_of, res)
    got = [r['result'] for r in rows]
    want = ['known', 'known', 'known', 'known', 'writer unknown', 'writer unknown', 'argument', 'image data', 'writer unknown', 'span']
    check(got == want, 'every planted read has its result (%s)' % got)
    check([r['methods'] for r in rows[:4]] == ['field-K', 'flow-W', 'flow-B', 'field-key'], 'the method is recorded per row: %s' % [r['methods'] for r in rows[:4]])
    funcs, bym, byres = G.boundary(rows)
    check(funcs == [0x82000010, 0x82000020, 0x82000030, 0x82000040], 'the gates are the four known writers only: %s' % [hex(f) for f in funcs])
    check(len(rows) == n_in and byres.get('writer unknown') == 3, 'rows out == rows in; the unknown rows are listed (3): %s' % byres)
    check(rows[5]['cand'] == {0x82000020, 0x82000099}, 'the unresolved local base lists its +12 candidates apart: %s' % [hex(f) for f in rows[5]['cand']])
    check(0x82000099 not in funcs and 0x82000031 not in funcs, 'a candidate / an indexed store at another base is never a gate')
    text = G.gate_text(funcs, ['header'])
    p = os.path.join(tmp, 'g.txt')
    with open(p, 'w') as fh:
        fh.write(text)
    try:
        import qreadfrom
        ents = qreadfrom.parse_entries('@' + p)
        check(sorted(ents) == funcs, 'the gate file parses by `q read pick --callers-of @FILE` (parse_entries): %d addresses' % len(ents))
    except Exception as e:   # qxdk / the real index absent: the format is still the plain hex words
        words = [w for ln in text.splitlines() if not ln.startswith('#') for w in ln.split()]
        check(sorted(int(w, 16) for w in words) == funcs, 'the gate file is plain hex words (parse_entries unavailable: %s)' % type(e).__name__)

    def twin(rows_, handles, res_):          # the planted OLD behaviour: rows with no writer are dropped
        out = G.classify_rows(rows_, handles, res_)
        return [r for r in out if r['result'] != 'writer unknown']
    twin_rows = [row(addr='0x83000300', off=str(0x83000300)), row(addr='0x83000100', off=str(0x83000100))]
    n_twin = len(twin(twin_rows, handles_of, res))
    check(not (n_twin == len(twin_rows)), 'the check FAILS the dropping twin (it keeps %d of %d rows)' % (n_twin, len(twin_rows)))
    # QFEEDREAD: the shapes and the span rows are q feed's own (qfeed.collect over a planted file: the production scan), no run-time patch
    import qfeed
    plant_src = os.path.join(tmp, 'plant.h')
    with open(plant_src, 'w') as fh:
        fh.write('inline void Hook(uint8_t* base, uint32_t g, uint32_t a) {\n'
                 '  uint32_t v = 0, w = 0; float f = 0; uint8_t arr[16]; float mats[16];\n'
                 '  read_word(g + 4, v);\n'                                   # 1 shape: read_word
                 '  read_bytes(g + 8, arr, 16);\n'                            # 2 shape: read_bytes
                 '  read_mats(g + 12, 1, mats);\n'                            # 3 shape: read_mats
                 '  m.u32(g + 16, w);\n'                                      # 4 shape: the two-argument u32
                 '  m.f32(g + 20, f);\n'                                      # 5 shape: the two-argument f32
                 '  w = U32(mem, g + 24);\n'                                  # 6 shape: U32(mem, addr)
                 '  std::memcpy(arr, rex::memory::GuestPtr(base, g + 28), 16);\n'   # span: memcpy from a guest base, length 16
                 '  const uint8_t* p = rex::memory::GuestPtr(base, a);\n'     # span: GuestPtr, no length
                 '  std::memcpy(&v, Guest(0x83001000), n);\n'                 # span: memcpy of Guest(), length n
                 '  bool ok = wwe2k14::wrestlers::PhysRangeReadable(g, 64);\n'   # span: the range checked
                 '  const uint8_t* q = REX_KERNEL_MEMORY()->TranslatePhysical<const uint8_t*>(a + 4);\n'   # span: physical
                 '  uint8_t* m0 = GuestMem() + g;\n'                          # span: the base + g
                 '}\n'
                 'inline uint8_t* GuestPtr(uint8_t* base, uint32_t a) { return base + a; }\n')   # a definition: no row
    saved_scope = qfeed.scope_files
    qfeed.scope_files = lambda: [plant_src]
    try:
        class NoIndex:
            ok = False
        prow, _pf, _pp, _pw = qfeed.collect(NoIndex())
    finally:
        qfeed.scope_files = saved_scope
    got_shapes = sorted((r['reader'], r['line']) for r in prow if r['kind'] == 'field')
    check(got_shapes == [('U32', 8), ('f32', 7), ('read_bytes', 4), ('read_mats', 5), ('read_word', 3), ('u32', 6)],
          'qfeed.READERS has the six shapes (read_word, read_bytes, read_mats, u32 / f32 with 2 arguments, U32(mem, addr)): %s' % got_shapes)
    spans = sorted((r['line'], r['reader'], r['addr'], r['width']) for r in prow if r['kind'] == 'span')
    want_spans = [(9, 'memcpy', 'g+28', '16'), (10, 'GuestPtr', 'a', '?'), (11, 'memcpy', '0x83001000', 'n=n'),
                  (12, 'PhysRangeReadable', 'g', '64'), (13, 'TranslatePhysical', 'a+4', '?'), (14, 'GuestMem', 'membase+g', '?')]
    check(spans == want_spans, 'qfeed lists the span rows (kind span: base expression, length where stated; the memcpy carries its inner GuestPtr; '
          'the definition is no row): %s' % spans)
    check(all(r['result'] == 'span' for r in G.classify_rows([dict(r, key='', old_status='none') for r in prow if r['kind'] == 'span'], {}, res)),
          'a span row classifies as `span` (listed, no writer, never a gate)')

    # QFEEDREAD precision: a read in a file that is not a feed (source `text`: determinism.h seeding the RNG) keeps its row and its writers, none is a gate
    rtext = row(addr='0x83000100', off=str(0x83000100), source='text')
    rfeed = row(addr='0x83000200', off=str(0x83000200), source='qfeed')
    runrel = row(addr='obj+12', base='obj', off='12', route='unresolved', source='qfeed')       # same +12 as the key's writer, through another base
    G.classify_rows([rtext, rfeed, runrel], handles_of, res)
    f2, _b2, _r2 = G.boundary([rtext, rfeed, runrel])
    check(rtext['result'] == 'known' and f2 == [0x82000030] and 0x82000010 not in f2 and 0x82000020 not in f2,
          'a text-source read\'s writer (0x82000010) is listed but not gated; the feed read\'s writer is; the same offset through another base stays out: %s' % [hex(f) for f in f2])
    print('qfeedgates_selftest: %s' % ('FAIL %d' % len(FAILS) if FAILS else 'all passed'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
