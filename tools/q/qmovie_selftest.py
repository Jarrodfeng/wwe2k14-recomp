r"""qmovie_selftest (S115 QMOVIE): proves `q movie` on a PLANTED game folder in a TEMP dir (0 game runs, nothing from the real game), then runs the
same checks on three planted TWINS that must each be caught (a check that still passes on its twin is a FAIL):
  twin_swap    the MVSB wall movie's header words +20 / +24 (width / height) swapped
  twin_bit     MSC set 2 bit 100 cleared (the panel pick must fall back from MVSW/M100 to the arena's MOV/M005)
  twin_island  arena 5 key 804's quad samples v 0..0.8 instead of 0..0.7 (the island's pixel box must move)
S115 QMOVIE2 twins (one per new view):
  twin_ev559    LSD list 0 gains value 559 (`movie ids 500..559` must count 12 free, not 13)
  twin_nokey805 bg05 without key 805 (`movie arenas` totals per key must lose 805)
  twin_zflag    50001 '805 a z' (the screen slot's z write must read 0)
  twin_kind9    bank 162's kind-9 record planted as kind 2 (`movie events` banks per kind must move)
  twin_swap     also caught by the `movie files` per-kind summary (MVSB size 128x256)
Fixture (all bytes planted here): movies\titantron 100 (KB2f 320x320), 500 (BIKi 880x720 alpha), dlc pack 100 + 377 (the DLC resolver wins), mods 100.mp4;
season 0400, title_logo; pac\evt\evtmov.pac (MOV M005, MVSW M100, MVSB M100, MVAB M005, MOVT M005 stored word-swapped); pac\misc01_Start.pac
BATL/MSC1 (leaves 2, 400..404); pac\evt\evtdata.pac /CSDT/DATA table 106 (645 -> 100); pac\DLC.pac ENEX/LSD lists 0 / 1; pac\ch\chEtc.pac CHAR/PRO slot
100; pac\evt\Entrance00.pac bank 104 (one kind-1 record) and 161 (no block); pac\bg\bg05.pac keys 800 / 804 / 805 (+ 50001); pac\car\parts_ent.pac CAEN 808.
Run:  py -I tools\q\qmovie_selftest.py
"""
import os
import shutil
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qasset_selftest as F             # noqa: E402  pach / epac / name16
import qasset_mesh_selftest as MF       # noqa: E402  geo_jboy / quad

fails = []


def check(what, ok, detail=''):
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else '  ' + str(detail)[:300]))
    if not ok:
        fails.append(what)


# ------------------------------------------------------------------------------------------------------------------------------------ planted bytes

def bink(tag, w, h, frames, flags=0, tracks=0, rate=10000000, div=333667, size=256, swap_wh=False, word_swapped=False):
    if swap_wh:
        w, h = h, w
    b = tag + struct.pack('<10I', size - 8, frames, 1000, frames, w, h, rate, div, flags, tracks)
    b += bytes(size - len(b))
    if word_swapped:
        b = b''.join(b[i:i + 4][::-1] for i in range(0, len(b), 4))
    return b


def msc_pach(set2_bit100=True):
    rows = bytearray(b'STG\0' + struct.pack('<I', 3) + bytes(4))
    for key, movt, media in ((5, 5, 1), (30, 21, 0), (200, 21, 1)):
        r = bytearray(108)
        r[4], r[5], r[24] = key, movt, media
        r[8:17] = b'/MOV/M%03d' % key
        rows += r
    s0 = bytearray([2] * 1000)
    for i in list(range(500, 600)) + list(range(950, 990)):
        s0[i] = 0
    sets = []
    for s in (1, 2, 3):
        b = bytearray(125)
        if s != 2 or set2_bit100:
            b[100 >> 3] |= 1 << (100 & 7)
        if s == 2:      # review: 101 (no MVSW/M101: the 909 fallback) and 756 (-> MVSW/M322)
            for n in (101, 756):
                b[n >> 3] |= 1 << (n & 7)
        sets.append(bytes(b))
    s4 = bytearray(8)
    s4[0] |= 1 << 5
    return F.pach([(2, bytes(rows)), (400, bytes(s0)), (401, sets[0]), (402, sets[1]), (403, sets[2]), (404, bytes(s4))])


def ev_table(bank, recs):
    """a 0FOP / EV table: header, then (when recs) the block at +0x100 (offset from +8 = 0xF8) and the records after it"""
    b = bytearray(0x200)
    b[0:4] = b'0FOP'
    b[8:10] = b'EV'
    if recs:
        struct.pack_into('>H', b, 0x18, 1)
        struct.pack_into('>I', b, 0x1C, 0x100 - 8)
        struct.pack_into('>HHI', b, 0x100, bank, len(recs), 0x110 - 8)
        for k, (kind, sc, sf, ec, ef) in enumerate(recs):
            struct.pack_into('>6HI', b, 0x110 + 16 * k, kind, sc, sf, ec, ef, kind, 0x180)
    return bytes(b)


def pro_row(movie, mini):
    r = bytearray(1276)
    for off, v in ((578, movie), (594, movie), (586, mini), (602, mini)):
        struct.pack_into('<H', r, off, v)
    return bytes(r)


def lsd_list(rows):
    return struct.pack('<H', len(rows)) + b''.join(struct.pack('<hhI', v, u, t) for v, u, t in rows)


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)


def plant(root, twin=None):
    g = os.path.join(root, 'game_data')
    x = os.path.join(g, 'extracted')
    write(os.path.join(x, 'movies', 'titantron', '100.bik2'), bink(b'KB2f', 320, 320, 300, flags=16))
    write(os.path.join(x, 'movies', 'titantron', '500.bik2'), bink(b'BIKi', 880, 720, 300, flags=0x100000))
    write(os.path.join(x, 'movies', 'season', '0400.bik2'), bink(b'KB2f', 1280, 704, 3448, flags=16, tracks=1))
    write(os.path.join(x, 'movies', 'title_logo.bik2'), bink(b'BIKi', 512, 256, 645, flags=0x100000))
    write(os.path.join(g, 'dlc', 'Pack A', 'movies', 'titantron', '100.bik2'), bink(b'KB2f', 320, 320, 450, flags=16))
    write(os.path.join(g, 'dlc', 'Pack A', 'movies', 'titantron', '377.bik2'), bink(b'KB2f', 320, 320, 600, flags=16))
    write(os.path.join(g, 'mods', 'titantron', '100.mp4'), b'\0\0\0\x18ftypmp42' + bytes(64))
    mov = [('MOV', 'M005', bink(b'KB2f', 256, 256, 180)), ('MOVT', 'M005', bink(b'BIKi', 640, 640, 45, flags=0x100000, rate=10000000, div=333333, word_swapped=True)),
           ('MVSW', 'M100', bink(b'KB2f', 256, 256, 210)), ('MVSB', 'M100', bink(b'KB2f', 256, 128, 210, swap_wh=(twin == 'swap'))),
           ('MVAB', 'M005', bink(b'KB2f', 256, 128, 180)), ('MVSW', 'M909', bink(b'KB2f', 256, 256, 90)), ('MVSW', 'M322', bink(b'KB2f', 256, 256, 90))]
    write(os.path.join(x, 'pac', 'evt', 'evtmov.pac'), F.epac([b for _, _, b in mov], [(t, n) for t, n, _ in mov]))
    write(os.path.join(x, 'pac', 'misc01_Start.pac'), F.epac([msc_pach(set2_bit100=(twin != 'bit'))], [('BATL', 'MSC1')]))
    t106 = b'51200 0 0 0 0 0 0 0 0 0 0 12\n0 0 645 100 0 -1 645 100 -1 -1 -1 -1\n\0'
    write(os.path.join(x, 'pac', 'evt', 'evtdata.pac'), F.epac([F.pach([(0, F.pach([(106, t106)]))])], [('CSDT', 'DATA')]))
    lsd0 = [(999, -1, 8030), (100, -1, 9601)] + ([(559, -1, 9700)] if twin == 'ev559' else [])
    write(os.path.join(x, 'pac', 'DLC.pac'), F.epac([F.pach([(0, lsd_list(lsd0)), (1, lsd_list([(100, -1, 9601)]))])], [('ENEX', 'LSD')]))
    write(os.path.join(x, 'pac', 'ch', 'chEtc.pac'), F.epac([F.pach([(100, pro_row(100, 100)), (101, pro_row(645, 100))])], [('CHAR', 'PRO')]))
    write(os.path.join(x, 'pac', 'evt', 'Entrance00.pac'), F.epac([ev_table(104, [(1, 0, 120, 20, 1174), (13, 20, 760, 20, 1078)]), ev_table(161, []),
                                                                   ev_table(162, [(2 if twin == 'kind9' else 9, 1, 0, 1, 30)])],
                                                                 [('EV', '104'), ('EV', '161'), ('EV', '162')], wide=True))
    v804 = 0.8 if twin == 'island' else 0.7
    k800 = MF.geo_jboy([dict(MF.quad(0, 4, 0, 3, 0, 0, 1, 0, 1), effect='yBG_Default', palette=[], samplers={'sampDiffusePrm': 0})], ('root',), ('titantron_movie',))
    k804 = MF.geo_jboy([dict(MF.quad(0, 4, 0, 3, 0, 0, 1, 0, v804), effect='yBG_Default', palette=[], samplers={'sampDiffusePrm': 0})], ('root',), ('main&banner',))
    q1, q2 = MF.quad(0, 1, 0, 1, 0, 0, 0.5, 0, 1), MF.quad(2, 3, 0, 1, 0, 0.5, 1, 0, 1)
    both = dict(P=q1['P'] + q2['P'], N=q1['N'] + q2['N'], UV=q1['UV'] + q2['UV'], strip=[0, 1, 2, 3, 0xFFFF, 4, 5, 6, 7])
    k805 = MF.geo_jboy([dict(both, effect='yBG_Default', palette=[], samplers={'sampDiffusePrm': 0})], ('root',), ('mini_tron',))
    bg05 = [(800, k800), (804, k804)] + ([] if twin == 'nokey805' else [(805, k805)]) + [(50001, b'805 a z\n' if twin == 'zflag' else b'805 a\n')]
    write(os.path.join(x, 'pac', 'bg', 'bg05.pac'), F.epac([F.pach(bg05)], [('STG', '0005')]))
    write(os.path.join(x, 'pac', 'bg', 'bg07.pac'), F.epac([F.pach([(50001, b'900 a\n')])], [('STG', '0007')]))     # an arena with no screen key
    k808 = MF.geo_jboy([dict(MF.quad(0, 4, 0, 3, 0, 0, 1, 0, 0.7), effect='yBG_Default', palette=[], samplers={'sampDiffusePrm': 0})], ('root',), ('main&banner',))
    write(os.path.join(x, 'pac', 'car', 'parts_ent.pac'), F.epac([F.pach([(808, k808)])], [('CAEN', '0000')]))
    return g


# ------------------------------------------------------------------------------------------------------------------------------------ the checks

def load(game, cache):
    os.environ['WWE_QMOVIE_GAME'] = game
    os.environ['WWE_QMOVIE_CACHE'] = cache
    import qmovie_data
    import qmovie
    qmovie_data._CACHE = None
    qmovie_data._MEMO.clear()
    return qmovie, qmovie_data


def checks(game, cache):
    """-> [(name, ok, detail)] (not printed here: the twins reuse them)"""
    Q, D = load(game, cache)
    out = []

    def c(name, ok, detail=''):
        out.append((name, bool(ok), detail))
    f = Q.view_files()
    by = {(r['kind'], r.get('tag'), r['id'], r['source']): r for r in f['rows']}
    c('files: 13 Bink rows + 1 mod file (tron 5 = disc 2 + pack 2 + the mod, season 1, title 1, evtmov 7)', f['total'] == 14 and f['per_kind'].get('tron') == 5, f['per_kind'])
    t = by.get(('tron', None, 100, 'disc'), {})
    c('files: titantron 100 = KB2f 320x320, 300 frames, 29.970 fps, no alpha, at +0x0', (t.get('version'), t.get('width'), t.get('height'), t.get('frames'), t.get('fps'), t.get('alpha'))
      == ('KB2f', 320, 320, 300, 29.97, False) and t.get('at', '').endswith('100.bik2+0x0'), t)
    c('files: 500 has the alpha flag (header word 9 bit 0x100000)', by.get(('tron', None, 500, 'disc'), {}).get('alpha') is True)
    w = by.get(('evtmov', 'MVSB', 100, 'disc'), {})
    c('files: MVSB/M100 is 256x128 (the wall movie)', (w.get('width'), w.get('height')) == (256, 128), w)
    mt = by.get(('evtmov', 'MOVT', 5, 'disc'), {})
    c('files: a word-swapped MOVT is read back (640x640, 30.000 fps, stored swapped)', (mt.get('width'), mt.get('fps'), mt.get('stored_swapped')) == (640, 30.0, True), mt)
    c('files: the mod mp4 is listed as not a Bink file', 'not a Bink file' in by.get(('tron', None, 100, 'mod'), {}).get('note', ''))
    i = Q.view_id(100)
    rows = {r['what']: r for r in i['rows']}
    c('id 100: set 0 byte 2 = a sheet', rows.get('set 0 byte', {}).get('value', '').startswith('2: a SHEET'), rows.get('set 0 byte'))
    c('id 100: set 2 bit read', rows.get('set 2 bit', {}).get('value', '').startswith('1'), rows.get('set 2 bit'))
    c('id 100: LSD list 0 row 1 (text 9601)', 'row 1: value 100, unlock -1, text 9601' in rows.get('LSD list 0 (MOVIE)', {}).get('value', ''), rows.get('LSD list 0 (MOVIE)'))
    c('id 100: PRO slot 100 uses it (all four words)', 'movie current (+18)' in rows.get('PRO slot 100', {}).get('value', ''), rows.get('PRO slot 100'))
    c('id 100: the DLC file is the one the game opens', any('dlc:Pack A' in r['value'] and '<- the game opens' in r['value'] for r in i['rows'] if r['what'] == 'tron file'))
    c('id 100: verdict TAKEN', not i['free'])
    j = Q.view_id(845)
    c('id 845: FREE in every space (sheet band)', j['free'] and 'FREE' in j['rows'][-1]['value'], j['rows'][-1])
    e = Q.view_id(500)
    c('id 500: an event tron', any(r['what'] == 'event tron' for r in e['rows']))
    p = Q.view_pick(arena=5, movie=100)
    ch = p['channels']
    c('pick: channel 0 = titantron 100 from the DLC pack, loop 1', 'Pack A' in ch[0]['file'] and ch[0]['loop'] == 1, ch[0])
    c('pick: channel 1 = MVSW/M100 (wrestler, set 2 bit)', ch[1]['file'].startswith('MVSW/M100'), ch[1])
    c('pick: channel 2 = MVSB/M100 (set 1 bit)', ch[2]['file'].startswith('MVSB/M100'), ch[2])
    c('pick: keys 804 on, 800 off, 802 / 809 / 807 on (sets 2 / 3)', p['keys'].get('804', {}).get('on') and not p['keys'].get('800', {}).get('on') and
      all(p['keys'].get(k, {}).get('on') for k in ('802', '809', '807')), sorted(p['keys']))
    p2 = Q.view_pick(arena=5, movie=645, minitron=101, bank=101)
    c('pick: movie 645 -> table 106 -> P 100 -> MVSW/M100; wall without set 1 bit -> MVAB/M005 (set 4 bit 5)', p2['channels'][1]['file'].startswith('MVSW/M100')
      and p2['channels'][2]['file'].startswith('MVAB/M005'), (p2['channels'][1]['file'], p2['channels'][2]['file']))
    p3 = Q.view_pick(arena=30, movie=100)
    c('pick: arena 30 (row byte +24 = 0): no stage media', 'no stage media' in p3['channels'][1]['file'], p3['channels'][1])
    p4 = Q.view_pick(arena=5, movie=500, bank=100)
    c('pick: event tron 500: loop 0, big screen (803: byte 0) off, 800 on', p4['channels'][0]['loop'] == 0 and p4['keys'].get('803', {}).get('on') is False
      and p4['keys'].get('800', {}).get('on') is True, p4['keys'].get('803'))
    # review (S115 QMOVIE): sub_82314AD0's fixed fallbacks, the 1820 / 2040 ids, the 800..859 entrance branch, the created pick_b key
    p5 = Q.view_pick(arena=5, movie=101, bank=101)
    c('pick: set2[101] and no MVSW/M101 -> the 909 fallback MVSW/M909 [L] (sub_82314AD0 +184..+1B4), not MOV', p5['channels'][1]['file'].startswith('MVSW/M909')
      and p5['channels'][1].get('mark') == 'L', p5['channels'][1])
    p5b = Q.view_pick(arena=5, movie=101, bank=101, mode=2)
    c('pick: mode 2 (G+18576 = 2): no 909 fallback -> MOV/M005', p5b['channels'][1]['file'].startswith('MOV/M005'), p5b['channels'][1])
    p6 = Q.view_pick(arena=5, movie=756)
    c('pick: panel id 756 -> MVSW/M322 (sub_82314AD0 +48..+54)', p6['channels'][1]['file'].startswith('MVSW/M322'), p6['channels'][1])
    p7 = Q.view_pick(arena=5, movie=343, bank=2040)
    c('pick: bank 2040 -> panel and wall id 100 (sub_823150A8 +114, sub_82314990 +120): MVSW/M100, MVSB/M100', p7['channels'][1]['file'].startswith('MVSW/M100')
      and p7['channels'][2]['file'].startswith('MVSB/M100'), (p7['channels'][1]['file'], p7['channels'][2]['file']))
    p8 = Q.view_pick(arena=5, movie=100, bank=810)
    c('pick: bank 810 (800..859): the entrance pick sets only 800 on and 803 off (sub_8234B180 +18..+5C)', sorted(p8['keys']) == ['800', '803']
      and p8['keys']['800']['on'] is True and p8['keys']['803']['on'] is False, sorted(p8['keys']))
    p9 = Q.view_pick(arena=5, movie=100, bank=830)
    c('pick: bank 830 (an exception of the 800..859 test) takes the ordinary path', '802' in p9['keys'], sorted(p9['keys']))
    p10 = Q.view_pick(arena=200, movie=100)
    c('pick: created arena, set2[100] -> pick_b key 804, not 801 (sub_824EABC0 +44..+5C subfic / subfe)', '804' in p10['keys'] and '801' not in p10['keys'], sorted(p10['keys']))
    a = Q.view_arena(('bg', 5))
    k = {r['key']: r for r in a['rows']}
    i804 = k.get(804, {}).get('meshes', [{}])[0].get('islands', [{}])
    c('arena 5: key 804 channel 0, one island, px box [0, 0, 320, 224]', k.get(804, {}).get('channel') == 0 and len(i804) == 1 and i804[0].get('px') == [0.0, 0.0, 320.0, 224.0], i804)
    i805 = k.get(805, {}).get('meshes', [{}])[0].get('islands', [])
    c('arena 5: key 805 two islands in the MVAB frame 256x128', len(i805) == 2 and k[805]['frame'] == [256, 128] and sorted(x['px'][0] for x in i805) == [0.0, 128.0], i805)
    c('arena 5: key 800 the grab, idle look ON', k.get(800, {}).get('channel') == -1 and k[800]['looks']['idle']['on'] is True)
    c('arena 5: key 805 slot flags read from 50001', k.get(805, {}).get('flags') == 'a', k.get(805, {}).get('flags'))
    c('arena 5: key 804 is OFF in the match look (the reset sub_82337190 +20 -> sub_824EC268 clears it) [C]', k.get(804, {}).get('looks', {}).get('match', {}).get('on') is False
      and k[804]['looks']['match'].get('mark', 'C') == 'C', k.get(804, {}).get('looks', {}).get('match'))
    c('arena 5: key 805 in the match look: on by sub_82337190\'s two words [U]', k.get(805, {}).get('looks', {}).get('match', {}).get('on') is None,
      k.get(805, {}).get('looks', {}).get('match'))
    ca = Q.view_arena(('caen', 0))
    kc = {r['key']: r for r in ca['rows']}
    c('arena caen0: key 808 on channel 0 (the created table)', kc.get(808, {}).get('channel') == 0 and kc[808]['present'])
    c('arena caen0: key 808 is OFF in the match look (created: only 801 / 807 / 811 / 813 can be set by it)', kc.get(808, {}).get('looks', {}).get('match', {}).get('on') is False,
      kc.get(808, {}).get('looks', {}).get('match'))
    lab = 'dec 0x%X'
    mm = D.merge_msc([('a', {2: (b'r', lab), 400: (b'\1', lab), 401: (b'\1', lab)}), ('b', {2: (b'R', lab)})])
    c('msc: a later source with leaf 2 and no 400..404 leaves the sets cleared (sub_822C42D8 +10 -> sub_822C3758 frees 0x836F2C3C..+16)', 400 not in mm and 401 not in mm
      and mm.get(2, {}).get('bytes') == b'R', sorted(mm))
    mm2 = D.merge_msc([('a', {2: (b'r', lab), 400: (b'\1', lab)}), ('b', {400: (b'\2', lab)})])
    c('msc: a later source with only leaf 400 replaces it and keeps leaf 2', mm2.get(400, {}).get('bytes') == b'\2' and mm2.get(2, {}).get('bytes') == b'r', sorted(mm2))
    s = Q.view_sheet(100)
    c('sheet 100: 804 of bg05 samples rows 0-223, 808 of caen0 rows 0-223', any(x['key'] == 804 and x['rows'] == [0, 223] and 'bg05' in x['arenas'] for x in s['summary'])
      and any(x['key'] == 808 and x['rows'] == [0, 223] for x in s['summary']), s['summary'])
    ev = Q.view_events(104)
    c('events: 3 tables, 2 blocks, one kind-1 record (cue 0, f120) -> (cue 20, f1174)', ev['tables'] == 3 and ev['with_block'] == 2 and len(ev['tron']) == 1
      and ev['tron'][0]['start'] == [0, 120] and ev['tron'][0]['end'] == [20, 1174], ev['tron'])
    more = qmovie2_checks(Q, c)
    rows_all = []
    for r in (f, i, p, a, s, ev, Q.view_channels()) + more:
        rows_all += Q.walk_rows(r)
    c('every row of every view carries its source (the --check rule)', rows_all and all(ok for _, ok in rows_all), [p for p, ok in rows_all if not ok][:3])
    return out


def safe(fn):
    """-> (result, None) or (None, the error): a new view missing on the old code is a FAIL, not a crash"""
    try:
        return fn(), None
    except Exception as e:      # noqa: BLE001
        return None, '%s: %s' % (type(e).__name__, str(e)[:200])


def qmovie2_checks(Q, c):
    """S115 QMOVIE2: the six answers TRON_DATA.md had to script around; -> the results (for the --check rule)"""
    import importlib
    import qmovie_rules as R
    out = []

    def A():
        return importlib.import_module('qmovie_all')
    ids, err = safe(lambda: A().view_ids(lo=500, hi=559))
    free = [r['id'] for r in ids['rows'] if r['verdict'] == 'FREE'] if ids else err
    c('ids 500..559: 13 free (546-549, 551-559); the event set 500..545 / 550 taken (sub_8234AE28)', ids and ids['totals']['free'] == 13
      and free == list(range(546, 550)) + list(range(551, 560)), free)
    v, err = safe(lambda: Q.view_id(504))
    c('id 504 (no file): TAKEN, decided by the event set at sub_8234AE28 +10 / +18', v and not v['free'] and 'sub_8234AE28' in (v.get('decided') or {}).get('at', ''), err or (v['free'], v.get('decided')))
    v, err = safe(lambda: Q.view_id(959))
    c('id 959 (no file): TAKEN, decided by sub_82A9C990\'s 28-word list', v and not v['free'] and 'sub_82A9C990' in (v.get('decided') or {}).get('at', ''), err or (v['free'], v.get('decided')))
    w = getattr(R, 'EVENT_WORDS', None)
    c('rules: sub_82A9C990\'s list = 28 words (the +FC loop bound) over the 23 ids 950..972', w is not None and len(w) == 28 and sorted(set(w)) == list(range(950, 973)), w)
    al, err = safe(lambda: A().view_ids())
    c('ids 0..999: free + taken = 1000, every row with its rule line and source', al and al['totals']['free'] + al['totals']['taken'] == 1000
      and all(r.get('rule') and r.get('at') for r in al['rows']), err or (al and al['totals']))
    out += [x for x in (ids, al) if x]
    # review (S115 QMOVIE2): `q movie ids` re-read the MSC / table 106 / LSD / PRO pacs and the census per id (1000 times: q's 120 s timeout on the
    # player's files); each source is read once per process (qmovie_data.memo), so over 50 ids every pac opens once and the census builds its rows once
    import qmovie_data as D
    getattr(D, '_MEMO', {}).clear()
    opened, loose, real_dir, real_loose = [], [], D.dir_entries, D._loose_rows
    D.dir_entries = lambda p: (opened.append(D.rel(p)), real_dir(p))[1]
    D._loose_rows = lambda: (loose.append(1), real_loose())[1]
    try:
        _, err = safe(lambda: A().view_ids(lo=0, hi=49))
    finally:
        D.dir_entries, D._loose_rows = real_dir, real_loose
    c('ids 0..49: each source read once per process (every pac opened once, the census listed once)', not err and opened and len(opened) == len(set(opened))
      and len(loose) == 1, err or (len(opened), len(set(opened)), len(loose)))
    ar, err = safe(lambda: A().view_arenas())
    tot = {t['key']: t['arenas'] for t in ar['totals']} if ar else err
    c('arenas: bg05, bg07 (no screen key), caen0 listed; totals per key 800 / 804 / 805 / 808 x1', ar and [x['arena'] for x in ar['arenas']] == ['bg05', 'bg07', 'caen0']
      and tot == {800: 1, 804: 1, 805: 1, 808: 1}, tot)
    if ar:
        out.append(ar)
    a5, err = safe(lambda: Q.view_arena(('bg', 5)))
    k805 = {r['key']: r for r in a5['rows']}.get(805, {}) if a5 else {}
    bl = k805.get('blend') or {}
    wd = (k805.get('meshes') or [{}])[0].get('words') or {}
    c('arena 5 key 805: slot byte +8 = 0x40 (a), blend group 2 SRC_ALPHA / ONE, z write 1; record +0x8C = 0x6 one-sided, +0x90 = 0, alpha byte 24 255..255',
      (bl.get('byte8'), bl.get('group'), bl.get('zwrite'), wd.get('cull_word'), wd.get('one_sided'), wd.get('technique'), wd.get('alpha')) == (0x40, 2, 1, 6, True, 0, [255, 255])
      and 'ONE' in bl.get('blend', '') and '+0x8C' in wd.get('at', ''), err or (bl, wd))
    f, err = safe(lambda: Q.view_files())
    kinds = {k['kind']: k for k in f.get('kinds', [])} if f else {}
    t, mvsb, movt = kinds.get('tron', {}), kinds.get('evtmov/MVSB', {}), kinds.get('evtmov/MOVT', {})
    c('files summary: tron 5 (Bink 4, alpha 1, 320x320 x3 + 880x720 x1, frames 300..600, tracks 0 x4); MVSB 256x128 x1; MOVT rate 30.000',
      (t.get('count'), t.get('bink'), t.get('alpha'), t.get('sizes'), t.get('frames'), t.get('tracks')) == (5, 4, 1, {'320x320': 3, '880x720': 1}, [300, 600], {'0': 4})
      and mvsb.get('sizes') == {'256x128': 1} and [x[1] for x in movt.get('rates_other', [])] == [30.0], err or (t, mvsb.get('sizes'), movt.get('rates_other')))
    ev, err = safe(lambda: Q.view_events())
    kb = {k['kind']: sorted({b['bank'] for b in k['rows']}) for k in ev.get('kind_banks', [])} if ev else err
    c('events: the banks per kind without --bank: kind 1 [104], 13 [104], 9 [162]', kb == {1: [104], 13: [104], 9: [162]}, kb)
    if ev:
        out.append(ev)
    return tuple(out)


def main():
    tmp = tempfile.mkdtemp(prefix='qmovie_selftest_')
    try:
        good = checks(plant(os.path.join(tmp, 'good')), os.path.join(tmp, 'good.json'))
        for name, ok, detail in good:
            check(name, ok, detail)
        cached = checks(plant(os.path.join(tmp, 'good')), os.path.join(tmp, 'good.json'))
        check('a second run from the cache gives the same answers', [(n, o) for n, o, _ in cached] == [(n, o) for n, o, _ in good])
        summ = 'files summary: tron 5 (Bink 4, alpha 1, 320x320 x3 + 880x720 x1, frames 300..600, tracks 0 x4); MVSB 256x128 x1; MOVT rate 30.000'
        for twin, musts in (('swap', ['files: MVSB/M100 is 256x128 (the wall movie)', summ]), ('bit', ['pick: channel 1 = MVSW/M100 (wrestler, set 2 bit)']),
                            ('island', ['arena 5: key 804 channel 0, one island, px box [0, 0, 320, 224]']),
                            ('ev559', ['ids 500..559: 13 free (546-549, 551-559); the event set 500..545 / 550 taken (sub_8234AE28)']),
                            ('nokey805', ['arenas: bg05, bg07 (no screen key), caen0 listed; totals per key 800 / 804 / 805 / 808 x1']),
                            ('zflag', ['arena 5 key 805: slot byte +8 = 0x40 (a), blend group 2 SRC_ALPHA / ONE, z write 1; record +0x8C = 0x6 one-sided, +0x90 = 0, '
                                       'alpha byte 24 255..255']),
                            ('kind9', ['events: the banks per kind without --bank: kind 1 [104], 13 [104], 9 [162]'])):
            res = {n: o for n, o, _ in checks(plant(os.path.join(tmp, twin), twin), os.path.join(tmp, twin + '.json'))}
            for must in musts:
                # a twin is caught only when its check passes on the good plant and fails on the twin
                check('twin %s is caught by "%s"' % (twin, must), res.get(must) is False and dict((n, o) for n, o, _ in good).get(must) is True, res.get(must))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print('\nqmovie_selftest: %s' % ('%d failed' % len(fails) if fails else 'all passed'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
