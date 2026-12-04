r"""S112 QSOUND: the game's sound data from the PLAYER's own files, as q rows (0 game runs; nothing from the game is committed).

    py tools\q\q.py sound scene ID [--event NAME] [--emitter NAME] [--set HASH] [--phase N] [--rows [--limit N]] [--json]
    py tools\q\q.py sound scene --all [--event NAME] [--emitter NAME] [--set HASH] [--phase N] [--json]
    py tools\q\q.py sound event NAME|ID [--json]
    (any form: --rebuild re-reads the files)        selftest: py -I tools\q\qsound_selftest.py [--plant no_phase_order]

scene: a SOUND SCENE of pac\sound.pac entry p1/100 (the table the game's sound-scene commands run from; S112 VICTORYTHEME2) -> its
commands in PHASE order (stable: file order inside a phase), each with its type (1003 prepare, 1005 post; other types by number), the name
list (an event / bank name, `%VAR%` templates as stored), the emitter list ('' / none = (global)), the set, group and variant key it comes
from. The default view folds the commands of one {phase, type, set, group, emitters} into one line (first name, `+N more`, the keys);
--rows prints every command (capped by tools\q\qcap.py, --limit 0 = all). A plain event name of a post is joined to its Wwise actions
(`-> 0x0104 stop, all, global, fade 2000 ms, curve 4 linear`). --event / --emitter take a name or a glob (`Stop_All_Audio*`), any case;
--emitter global = the global emitter. `--all` = one line per scene; with a filter: the matching lines of every scene and the scenes
WITHOUT a match (`--all --event Stop_All_Audio`: 3002 posts none; 6003 posts it from its own set 5DC5B2EA915FD4CC, not 13933820B25AE2FF).

event: a Wwise event of sound\Game_Sound_E_S.pck (NAME is hashed FNV-1 lower case, as the engine does; an ID is used as is) -> its actions:
type (hex; stop / pause / resume / play named), target (one object / all / all except), scope (global / the posted game object), the fade
(prop 0x0E, ms) and the fade curve (AkCurveInterpolation; 4 = linear), the other props raw.

Layout (read from the data, big endian; the parts not understood are printed raw, never named):
  100 GCMG: 'GCMG', size, n, '0101', u32, u32; n x {u32 scene id, u32 offset, u32 count} -> count x u64 set hash
  101 GCMA: 'GCMA', size, n, '0101', u32, u32; n x {u64 set hash, u32 ngroups, u32 offset, u32 ?, u32 0}
            group (0x50 bytes): {u32 nrec, u32 recoff, 9 x u64 (hashes, not interpreted)}
            record (24 bytes): {8 x u16 variant key, u32 command block offset, u32 0}
            command block: {u64 hash, u32 ncmd, u32 ?, ncmd x {u32 a (1), u32 phase, u32 type, u32 names, u32 emitters}}
  102 GCMS: string lists {u32 count, count x u32 offset} -> NUL-terminated strings (offsets inside GCMS)
  Wwise action body (v65, after its id): u16 type, u32 target, u8 nprops (no is-bus byte in v65), ids, u32 values, u8 nranged, ids,
            8-byte ranges, then (stop / pause / resume / play) the fade curve byte.

Rows are cached as out\harness\index\sound.s1.json of the checkout that holds the game, keyed on both files' size + mtime and the code
stamp of this module and the readers it uses (tools\wm30\pac.py, tools\audio\wwise_music_chain.py / wwise_music_map.py).
WWE_QSOUND_CACHE / WWE_QSOUND_PAC / WWE_QSOUND_PCK = other files (the selftest)."""
import fnmatch
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
for _p in (os.path.join(REPO, 'tools', 'wm30'), os.path.join(REPO, 'tools', 'audio'), HERE):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import pac                          # noqa: E402
import wwise_music_chain as wchain  # noqa: E402
import wwise_music_map as wmap      # noqa: E402
import qcodestamp                   # noqa: E402
import qcap                         # noqa: E402

CACHE_NAME = 'sound.s1.json'
SCENE_PACH = 'p1/100/'
CMD_TYPES = {1003: 'prepare', 1005: 'post'}          # S112 VICTORYTHEME2: prepare 3 sub_82AF1B80, post 5 sub_82AF0C78
ACT_VERBS = {0x01: 'stop', 0x02: 'pause', 0x03: 'resume', 0x04: 'play'}
ACT_SCOPE = {0x02: ('one object', 'global'), 0x03: ('one object', 'game object'), 0x04: ('all', 'global'),
             0x05: ('all', 'game object'), 0x08: ('all except', 'global'), 0x09: ('all except', 'game object')}
CURVES = ['log3', 'sine', 'log1', 'inverse s', 'linear', 's', 'exp1', 'sine recip', 'exp3', 'constant']
PROP_FADE = 0x0E                                    # S112 VICTORYMGR: transition time, ms
ROW_LIMIT = 200
PLANT = set()                                        # the selftest's planted twins: 'no_phase_order'
DATA = None                                          # the selftest's hand-made tables (None = the player's files)


class SoundError(Exception):
    pass


def _u32(b, o):
    return struct.unpack_from('>I', b, o)[0]


# ------------------------------------------------------------------------------------------------ files and cache
def files():
    """(sound.pac, Game_Sound_E_S.pck) of the checkout that holds the game"""
    sp = os.environ.get('WWE_QSOUND_PAC') or os.path.join(pac.GAME, 'pac', 'sound.pac')
    pk = os.environ.get('WWE_QSOUND_PCK') or os.path.join(pac.GAME, 'sound', 'Game_Sound_E_S.pck')
    return sp, pk


def cache_path():
    if os.environ.get('WWE_QSOUND_CACHE'):
        return os.environ['WWE_QSOUND_CACHE']
    return os.path.join(os.path.dirname(os.path.dirname(pac.GAME)), 'out', 'harness', 'index', CACHE_NAME)


def _stat(p):
    st = os.stat(p)
    return [st.st_size, st.st_mtime_ns]


def cache_key(sp, pk):
    return {'pac': _stat(sp), 'pck': _stat(pk) if os.path.isfile(pk) else None,
            'code': qcodestamp.stamp('qsound.py', '../wm30/pac.py', '../audio/wwise_music_chain.py', '../audio/wwise_music_map.py')}


# ------------------------------------------------------------------------------------------------ sound scenes (sound.pac p1/100)
def read_strings(s, off):
    n = _u32(s, off)
    out = []
    for k in range(n):
        o = _u32(s, off + 4 + 4 * k)
        e = s.index(b'\0', o)
        out.append(s[o:e].decode('latin-1'))
    return out


def parse_scenes(g):
    if g[:4] != b'GCMG':
        raise SoundError('sound scenes: no GCMG table')
    out = []
    for k in range(_u32(g, 8)):
        sid, off, cnt = struct.unpack_from('>III', g, 0x18 + 12 * k)
        out.append([sid, ['%016X' % struct.unpack_from('>Q', g, off + 8 * j)[0] for j in range(cnt)]])
    return out


def parse_sets(a, s):
    if a[:4] != b'GCMA' or s[:4] != b'GCMS':
        raise SoundError('sound scenes: no GCMA / GCMS table')
    sets = {}
    for k in range(_u32(a, 8)):
        h, ng, off, xword, _ = struct.unpack_from('>QIIII', a, 0x18 + 24 * k)
        groups = []
        for gi in range(ng):
            go = off + 0x50 * gi
            nrec, roff = struct.unpack_from('>II', a, go)
            hashes = ['%016X' % v for v in struct.unpack_from('>9Q', a, go + 8)]
            recs = []
            for ri in range(nrec):
                ro = roff + 24 * ri
                key = list(struct.unpack_from('>8H', a, ro))
                while len(key) > 1 and key[-1] == 0:
                    key.pop()
                co = _u32(a, ro + 16)
                ch = '%016X' % struct.unpack_from('>Q', a, co)[0]
                cmds = []
                for ci in range(_u32(a, co + 8)):
                    w = struct.unpack_from('>5I', a, co + 16 + 20 * ci)
                    cmds.append([w[0], w[1], w[2], read_strings(s, w[3]), read_strings(s, w[4])])
                recs.append({'key': key, 'block': ch, 'cmds': cmds})
            groups.append({'hashes': [hh for hh in hashes if hh != '0' * 16], 'recs': recs})
        sets['%016X' % h] = {'x': xword, 'groups': groups}
    return sets


def read_scene_tables(sp):
    got = {}
    for name, dec in pac.entries(pac.load(sp)):
        if name.startswith(SCENE_PACH):
            got[name[len(SCENE_PACH):]] = dec
    if not all(k in got for k in ('100', '101', '102')):
        raise SoundError('%s: no %s100..102 entries' % (sp, SCENE_PACH))
    return got['100'], got['101'], got['102']


# ------------------------------------------------------------------------------------------------ Wwise events (Game_Sound_E_S.pck HIRC)
def parse_action(b):
    at = struct.unpack_from('>H', b, 0)[0]
    tgt, n = _u32(b, 2), b[6]
    if 7 + 5 * n + 1 > len(b):
        return [at, tgt, None, None]                 # not the common layout (props None: printed as such, never guessed)
    ids = list(b[7:7 + n])
    vals = [_u32(b, 7 + n + 4 * k) for k in range(n)]
    p = 7 + 5 * n
    nr = b[p]
    p += 1 + nr + 8 * nr
    curve = b[p] & 0x1F if (at >> 8) in ACT_VERBS and p < len(b) else None
    return [at, tgt, [[i, v] for i, v in zip(ids, vals)], curve]


def parse_events(objs_by_bank):
    """{event id: {'bank', 'actions': [[action id, type, target, props, curve] ...]}} (first bank that holds the id wins)"""
    acts, evs = {}, {}
    for bid, objs in objs_by_bank:
        for t, i, body in objs:
            if t == wchain.T_ACTION and i not in acts:
                acts[i] = body
            elif t == wchain.T_EVENT and i not in evs:
                evs[i] = (bid, body)
    out = {}
    for eid, (bid, body) in evs.items():
        rows = []
        for k in range(_u32(body, 0)):
            aid = _u32(body, 4 + 4 * k)
            rows.append([aid] + (parse_action(acts[aid]) if aid in acts else [None, None, None, None]))
        out[str(eid)] = {'bank': bid, 'actions': rows}
    return out


def read_events(pk):
    banks = []
    for bid, _folder, raw in wchain.read_pck_banks(pk):
        try:
            banks.append((bid, wchain.hirc_objects(raw)))
        except wchain.BankError:
            continue
    return parse_events(banks)


# ------------------------------------------------------------------------------------------------ build / load
def build(sp, pk):
    g, a, s = read_scene_tables(sp)
    data = {'scenes': parse_scenes(g), 'sets': parse_sets(a, s)}
    data['events'] = read_events(pk) if os.path.isfile(pk) else {}
    return data


def load(rebuild=False):
    if DATA is not None:
        return DATA
    sp, pk = files()
    if not os.path.isfile(sp):
        raise SoundError('no %s (the player\'s extracted game files)' % sp)
    key = cache_key(sp, pk)
    cp = cache_path()
    if not rebuild and os.path.isfile(cp):
        try:
            with open(cp, 'r', encoding='utf-8') as f:
                d = json.load(f)
            if d.get('key') == key:
                return d
        except (OSError, ValueError):
            pass
    d = build(sp, pk)
    d['key'] = key
    os.makedirs(os.path.dirname(cp), exist_ok=True)
    tmp = '%s.tmp%d' % (cp, os.getpid())
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(d, f)
    os.replace(tmp, cp)
    return d


# ------------------------------------------------------------------------------------------------ rows
def scene_rows(d, sid):
    """the commands of one scene, phase order (stable: file order inside a phase)"""
    scenes = dict((s, h) for s, h in d['scenes'])
    if sid not in scenes:
        raise SoundError('no sound scene %d (q sound scene --all lists them)' % sid)
    rows = []
    for h in scenes[sid]:
        st = d['sets'].get(h)
        if st is None:
            rows.append({'phase': None, 'type': None, 'names': [], 'emitters': [], 'set': h, 'group': None, 'key': None, 'a': None,
                         'missing': True})
            continue
        for gi, grp in enumerate(st['groups']):
            for rec in grp['recs']:
                for a, phase, typ, names, emitters in rec['cmds']:
                    rows.append({'phase': phase, 'type': typ, 'names': names, 'emitters': emitters, 'set': h, 'group': gi,
                                 'key': rec['key'], 'a': a})
    if 'no_phase_order' not in PLANT:
        rows.sort(key=lambda r: -1 if r['phase'] is None else r['phase'])
    return rows


def fold(rows):
    """one line per {phase, type, set, group, emitters}, first appearance order (rows are already in phase order)"""
    out, at = [], {}
    for r in rows:
        if r.get('missing'):
            out.append({'rows': [r]})
            continue
        k = (r['phase'], r['type'], r['set'], r['group'], tuple(r['emitters']))
        if k not in at:
            at[k] = {'rows': []}
            out.append(at[k])
        at[k]['rows'].append(r)
    return out


def event_id(name_or_id):
    t = str(name_or_id)
    if t.isdigit():
        return int(t)
    if t.lower().startswith('0x'):
        return int(t, 16)
    return wmap.fnv1_32_lower(t)


def known_names(d):
    """fnv id -> name for every string the scene tables hold (the only names the data carries)"""
    out = {}
    for st in d['sets'].values():
        for grp in st['groups']:
            for rec in grp['recs']:
                for c in rec['cmds']:
                    for n in c[3]:
                        if n and '%' not in n:
                            out[wmap.fnv1_32_lower(n)] = n
    return out


def action_text(row):
    aid, at, tgt, props, curve = row
    if at is None:
        return 'action %d: not in the package' % aid
    verb = ACT_VERBS.get(at >> 8)
    what, scope = ACT_SCOPE.get(at & 0xFF, ('?', '?'))
    parts = ['0x%04X' % at + (' ' + verb if verb else '')]
    if verb:
        parts.append(what + (' %d' % tgt if what in ('one object', 'all except') and tgt else ''))
        parts.append(scope)
    elif tgt:
        parts.append('target %d' % tgt)
    if props is None:
        return ', '.join(parts + ['body not in the common action layout'])
    fade = [v for i, v in props if i == PROP_FADE]
    if fade:
        parts.append('fade %d ms' % fade[0])
    if curve is not None:
        parts.append('curve %d %s' % (curve, CURVES[curve] if curve < len(CURVES) else '?'))
    rest = ['0x%02X=%d' % (i, v) for i, v in props if i != PROP_FADE]
    if rest:
        parts.append('props ' + ' '.join(rest))
    return ', '.join(parts)


def event_summary(d, name):
    """the stop / pause / resume / play actions of a plain event name, one line"""
    ev = d['events'].get(str(wmap.fnv1_32_lower(name)))
    if ev is None:
        return 'no such event in Game_Sound_E_S.pck' if d['events'] else ''
    main_ = [action_text(r) for r in ev['actions'] if r[1] is not None and (r[1] >> 8) in ACT_VERBS]
    return '; '.join(main_) if main_ else '%d actions, no stop / play' % len(ev['actions'])


def _glob(pat, text):
    return fnmatch.fnmatchcase(text.lower(), pat.lower())


def match(row, ev=None, em=None, set_=None, phase=None):
    if row.get('missing'):
        return False
    if ev is not None and not any(_glob(ev, n) for n in row['names']):
        return False
    if em is not None:
        ems = [e for e in row['emitters'] if e] or ['global']
        if not any(_glob(em.strip('()'), e) for e in ems):
            return False
    if set_ is not None and not row['set'].startswith(set_.upper()):
        return False
    if phase is not None and row['phase'] != phase:
        return False
    return True


def _emitters(r):
    return ' | '.join(e for e in r['emitters'] if e) or '(global)'


def _typ(t):
    tn = CMD_TYPES.get(t)
    return '%s %d' % (tn, t) if tn else 'type %d' % t


def _join(d, r):
    """'-> actions' of a post of one plain event name"""
    if CMD_TYPES.get(r['type']) == 'post' and len(r['names']) == 1 and r['names'][0] and '%' not in r['names'][0]:
        summ = event_summary(d, r['names'][0])
        if summ:
            return '\n           -> ' + summ
    return ''


def row_text(d, r):
    if r.get('missing'):
        return '  -      set %s not in the GCMA table' % r['set']
    names = ' | '.join(r['names']) if r['names'] else '-'
    s = '  %-6d %-13s %-46s %-10s set %s g%d key %s' % (r['phase'], _typ(r['type']), names, _emitters(r), r['set'], r['group'],
                                                       ','.join(map(str, r['key'])))
    if r['a'] != 1:
        s += ' a=%d' % r['a']
    return s + _join(d, r)


def fold_text(d, f):
    rows = f['rows']
    r = rows[0]
    if len(rows) == 1:
        return row_text(d, r)
    names = sorted(set(' | '.join(x['names']) or '-' for x in rows))
    first = ' | '.join(r['names']) or '-'
    name = first if len(names) == 1 else '%s (+%d more names)' % (first, len(names) - 1)
    keys = [','.join(map(str, x['key'])) for x in rows]
    kt = 'keys ' + ' '.join(keys) if len(keys) <= 6 else '%d keys' % len(keys)
    s = '  %-6d %-13s %-46s %-10s set %s g%d %s (%d commands)' % (r['phase'], _typ(r['type']), name, _emitters(r), r['set'], r['group'],
                                                                 kt, len(rows))
    return s + (_join(d, r) if len(names) == 1 else '')


# ------------------------------------------------------------------------------------------------ CLI
def _opt(argv, flag):
    if flag in argv:
        i = argv.index(flag)
        if i + 1 >= len(argv):
            raise SoundError('%s needs a value' % flag)
        v = argv[i + 1]
        del argv[i:i + 2]
        return v
    return None


USAGE = ('q sound scene ID|--all [--event NAME] [--emitter NAME] [--set HASH] [--phase N] [--rows [--limit N]] [--json] | '
         'q sound event NAME|ID [--json]   (--rebuild re-reads the files)')


def _event(d, arg, js, pk):
    eid = event_id(arg)
    e = d['events'].get(str(eid))
    name = arg if not (arg.isdigit() or arg.lower().startswith('0x')) else known_names(d).get(eid, '?')
    if js:
        print(json.dumps(dict({'event': eid, 'name': name, 'found': e is not None}, **(e or {}))))
        return 0 if e else 1
    if not d['events']:
        raise SoundError('no %s: event rows need the player\'s Wwise package' % pk)
    if e is None:
        near = sorted(n for n in known_names(d).values() if arg.lower() in n.lower())
        print('sound event %s (id %d): not in Game_Sound_E_S.pck%s' % (arg, eid, ('; scene names holding it: ' + ', '.join(near[:12])) if near else ''))
        return 1
    print('sound event %s (id %d, bank %d): %d actions  (Game_Sound_E_S.pck HIRC)' % (name, eid, e['bank'], len(e['actions'])))
    for r in e['actions']:
        print('  action %-11d %s' % (r[0], action_text(r)))
    return 0


def main(argv):
    argv = list(argv)
    rebuild = '--rebuild' in argv
    js = '--json' in argv
    every = '--rows' in argv
    argv = [a for a in argv if a not in ('--rebuild', '--json', '--rows')]
    flt = dict(ev=_opt(argv, '--event'), em=_opt(argv, '--emitter'), set_=_opt(argv, '--set'), phase=_opt(argv, '--phase'))
    limit = _opt(argv, '--limit')
    try:
        flt['phase'] = None if flt['phase'] is None else int(flt['phase'])
        limit = ROW_LIMIT if limit is None else int(limit)
    except ValueError:
        raise SoundError('--phase / --limit take a number')
    filtered = any(v is not None for v in flt.values())
    if not argv or argv[0] not in ('scene', 'event') or len(argv) != 2:
        raise SoundError(USAGE)
    d = load(rebuild)
    if argv[0] == 'event':
        return _event(d, argv[1], js, files()[1])
    if argv[1] == '--all':
        out, without = [], []
        for sid, hs in d['scenes']:
            rows = scene_rows(d, sid)
            if not filtered:
                out.append({'scene': sid, 'sets': hs, 'commands': len(rows)})
                if not js:
                    phases = sorted(set(r['phase'] for r in rows if r['phase'] is not None))
                    print('  scene %-6d %2d sets %4d commands  phases %s' % (sid, len(hs), len(rows), ' '.join(map(str, phases)) or '-'))
                continue
            hit = [r for r in rows if match(r, **flt)]
            if hit:
                out.append({'scene': sid, 'rows': hit})
                if not js:
                    print('scene %d:' % sid)
                    for f in fold(hit):
                        print(fold_text(d, f))
            elif rows:
                without.append(sid)
        if js:
            print(json.dumps({'scenes': out, 'without': without}))
            return 0
        if filtered:
            print('sound scenes: %d of %d match (%s); scenes with commands and no match: %s' % (
                len(out), len(d['scenes']), ', '.join('%s %s' % (k.strip('_'), v) for k, v in flt.items() if v is not None),
                ' '.join(map(str, without)) or 'none'))
        else:
            print('sound scenes: %d (sound.pac %s100)' % (len(d['scenes']), SCENE_PACH))
        return 0
    try:
        sid = int(argv[1], 0)
    except ValueError:
        raise SoundError('scene id is a number: ' + USAGE)
    rows = [r for r in scene_rows(d, sid) if (r.get('missing') and not filtered) or match(r, **flt)]
    if js:
        print(json.dumps({'scene': sid, 'rows': rows}))
        return 0
    sets = dict((s, h) for s, h in d['scenes'])[sid]
    items = rows if every else fold(rows)
    print('sound scene %d: %d sets, %d commands%s, %d %s  (sound.pac %s100..102; phase order, file order inside a phase)' % (
        sid, len(sets), len(rows), ' matching' if filtered else '', len(items), 'rows' if every else 'lines (--rows: each command)', SCENE_PACH))
    print('  %-6s %-13s %-46s %-10s %s' % ('phase', 'type', 'names', 'emitter', 'from'))
    shown, cut = qcap.cap(items, limit)
    for it in shown:
        print(row_text(d, it) if every else fold_text(d, it))
    if cut:
        print(qcap.trim_line(len(shown), len(items), 'rows', 'q sound scene %d%s --limit 0' % (sid, ' --rows' if every else '')))
    return 0 if rows else 1


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except SoundError as e:
        print('q: %s' % e, file=sys.stderr)
        sys.exit(2)
