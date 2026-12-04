r"""S112 QSOUND selftest: `q sound` re-finds the two S112 cases (VICTORYTHEME2 / VICTORYMGR) and fails when they disappear.

    py -I tools\q\qsound_selftest.py [--plant no_phase_order] [--no-game]

1. hand-made tables (no game files): a scene whose stop set is stored phase 0, 7, 0 in the file; `q sound scene` must print the theme
   post on G_MUS, then the Stop_All_Audio post LAST (phase 7) joined to its stop action (0x0104 all, global, 2000 ms, curve 4 linear);
   `q sound event Stop_All_Audio` must print that action.
2. the player's files, from a COLD cache (a new cache file in a temp folder): the entrance scene 3001 shows the same rows, the event
   shows the 2000 ms fade, `--all --event Stop_All_Audio` names 3002 among the scenes without it; a second load reads the cache.
3. the planted twin no_phase_order (the phase sort dropped) must be CAUGHT by the same checks (run every time; --plant runs the
   checks with the twin in place, which must exit 1).
Exit 0 = all pass. 0 game runs; nothing from the game is written outside the temp folder."""
import io
import os
import re
import shutil
import struct
import sys
import tempfile
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qsound  # noqa: E402

STOP_ACTION = '0x0104 stop, all, global, fade 2000 ms, curve 4 linear'


# ------------------------------------------------------------------------------------------------ hand-made tables
class Heap:
    """GCMS: string lists {count, offsets} + strings"""
    def __init__(self):
        self.b = bytearray(b'GCMS' + b'\0' * 20)

    def lst(self, names):
        off = len(self.b)
        self.b += struct.pack('>I', len(names)) + b'\0' * (4 * len(names))
        for k, n in enumerate(names):
            so = len(self.b)
            struct.pack_into('>I', self.b, off + 4 + 4 * k, so)
            self.b += n.encode() + b'\0'
            while len(self.b) % 4:
                self.b += b'\0'
        return off


def tables(scene_id, sets):
    """sets: [(hash, [(key, [(phase, type, names, emitters)])])] -> (GCMG, GCMA, GCMS) bytes"""
    s = Heap()
    g = bytearray(b'GCMG' + b'\0' * 20)
    struct.pack_into('>I', g, 8, 1)
    g += b'\0' * 12
    struct.pack_into('>III', g, 0x18, scene_id, len(g), len(sets))
    for h, _ in sets:
        g += struct.pack('>Q', h)
    a = bytearray(b'GCMA' + b'\0' * 20)
    struct.pack_into('>I', a, 8, len(sets))
    a += b'\0' * (24 * len(sets))
    for i, (h, recs) in enumerate(sets):
        go = len(a)
        struct.pack_into('>QIIII', a, 0x18 + 24 * i, h, 1, go, 1, 0)
        a += b'\0' * 0x50
        ro = len(a)
        struct.pack_into('>II', a, go, len(recs), ro)
        a += b'\0' * (24 * len(recs))
        for k, (key, cmds) in enumerate(recs):
            co = len(a)
            struct.pack_into('>H', a, ro + 24 * k, key)
            struct.pack_into('>I', a, ro + 24 * k + 16, co)
            a += struct.pack('>QII', h ^ 0x55, len(cmds), 0)
            for phase, typ, names, ems in cmds:
                a += struct.pack('>5I', 1, phase, typ, s.lst(names), s.lst(ems))
    return bytes(g), bytes(a), bytes(s.b)


def fixture():
    g, a, s = tables(3001, [
        (0x13933820B25AE2FF, [(0, [(0, 1008, ['COMM'], ['ON']), (7, 1005, ['Stop_All_Audio'], ['']), (0, 1008, ['RA'], ['OFF'])])]),
        (0xBCED6A8FC6735298, [(1, [(0, 1003, ['Play_MUS_%MUSICID%'], ['']), (0, 1005, ['Play_MUS_%MUSICID%'], ['G_MUS'])])]),
    ])
    stop = struct.pack('>HIB', 0x0104, 0, 1) + bytes([0x0E]) + struct.pack('>I', 2000) + bytes([0, 4]) + b'\0' * 4
    eid = qsound.wmap.fnv1_32_lower('Stop_All_Audio')
    objs = [(qsound.wchain.T_ACTION, 77, stop), (qsound.wchain.T_EVENT, eid, struct.pack('>II', 1, 77))]
    return {'scenes': qsound.parse_scenes(g), 'sets': qsound.parse_sets(a, s), 'events': qsound.parse_events([(9, objs)])}


# ------------------------------------------------------------------------------------------------ checks (on the printed text)
def run(argv):
    buf = io.StringIO()
    with redirect_stdout(buf):
        code = qsound.main(argv)
    return code, buf.getvalue()


def check_scene(text):
    """the theme post on G_MUS, the Stop_All_Audio post last at the highest phase with its 2000 ms stop; lines in phase order"""
    fails = []
    lines = text.splitlines()
    rows = [(i, int(m.group(1)), ln) for i, ln in enumerate(lines) for m in [re.match(r'^  (\d+)\s', ln)] if m]
    phases = [p for _, p, _ in rows]
    if phases != sorted(phases):
        fails.append('lines not in phase order: %s' % phases)
    theme = [i for i, p, ln in rows if re.search(r'post 1005\s+Play_MUS_\S*.*\sG_MUS\s', ln)]
    if not theme:
        fails.append('no theme post on G_MUS')
    stops = [(i, p) for i, p, ln in rows if re.search(r'post 1005\s+Stop_All_Audio\s', ln)]
    if not stops:
        fails.append('no Stop_All_Audio post')
    else:
        i, p = stops[-1]
        if p != max(phases):
            fails.append('the last Stop_All_Audio post is at phase %d, not the scene end %d' % (p, max(phases)))
        if theme and i < theme[0]:
            fails.append('Stop_All_Audio printed before the theme post')
        if i + 1 >= len(lines) or STOP_ACTION not in lines[i + 1]:
            fails.append('Stop_All_Audio not joined to its action %r' % STOP_ACTION)
    return fails


def check_event(text):
    return [] if re.search(r'action \d+\s+' + re.escape(STOP_ACTION), text) else ['event Stop_All_Audio: no %r line' % STOP_ACTION]


def checks(game):
    fails = []
    code, t = run(['scene', '3001'])
    fails += ['scene 3001: ' + f for f in check_scene(t)] + (['scene 3001: exit %d' % code] if code else [])
    code, t = run(['event', 'Stop_All_Audio'])
    fails += check_event(t) + (['event: exit %d' % code] if code else [])
    if game:
        code, t = run(['scene', '--all', '--event', 'Stop_All_Audio'])
        last = t.strip().splitlines()[-1] if t.strip() else ''
        m = re.search(r'no match: (.*)$', last)
        if not m or '3002' not in m.group(1).split():
            fails.append('--all --event Stop_All_Audio: 3002 not among the scenes without it: %r' % last)
    return fails


def section(name, game, plant):
    qsound.PLANT.clear()
    if plant:
        qsound.PLANT.add(plant)
    try:
        return checks(game)
    finally:
        qsound.PLANT.clear()


def main():
    plant = sys.argv[sys.argv.index('--plant') + 1] if '--plant' in sys.argv else None
    bad = 0
    # 1. hand-made tables
    qsound.DATA = fixture()
    f = section('fixture', False, plant)
    print('fixture: %s' % ('PASS' if not f else 'FAIL: ' + '; '.join(f)))
    bad += bool(f)
    twin = section('fixture twin', False, 'no_phase_order')
    print('fixture twin no_phase_order: %s' % ('CAUGHT (%s)' % twin[0] if twin else 'NOT CAUGHT'))
    bad += not twin
    qsound.DATA = None
    # 2. the player's files, cold cache
    sp, pk = qsound.files()
    if '--no-game' in sys.argv or not (os.path.isfile(sp) and os.path.isfile(pk)):
        print('game files: SKIP (%s)' % ('--no-game' if '--no-game' in sys.argv else 'no ' + sp))
    else:
        tmp = tempfile.mkdtemp(prefix='qsound_')
        old = os.environ.get('WWE_QSOUND_CACHE')
        os.environ['WWE_QSOUND_CACHE'] = os.path.join(tmp, 'sound.s1.json')
        try:
            f = section('game', True, plant)
            if not os.path.isfile(os.environ['WWE_QSOUND_CACHE']):
                f.append('the cold run wrote no cache')
            elif qsound.load().get('key') != qsound.cache_key(sp, pk):
                f.append('the second load did not read the cache')
            print('game files, cold cache: %s' % ('PASS' if not f else 'FAIL: ' + '; '.join(f)))
            bad += bool(f)
            twin = section('game twin', True, 'no_phase_order')
            print('game twin no_phase_order: %s' % ('CAUGHT (%s)' % twin[0] if twin else 'NOT CAUGHT'))
            bad += not twin
        finally:
            if old is None:
                os.environ.pop('WWE_QSOUND_CACHE', None)
            else:
                os.environ['WWE_QSOUND_CACHE'] = old
            shutil.rmtree(tmp, ignore_errors=True)
    print('qsound_selftest: %s' % ('PASS' if not bad else 'FAIL (%d)' % bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
