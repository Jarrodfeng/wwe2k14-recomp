r"""qmovie (S115 QMOVIE): `q movie` = the tron / movie system's DATA as one view a tool can read (PART2_PLAN.md section 4), from the player's own files.

    q movie files [--kind tron|season|title|evtmov] [--tag MVSW] [--id N] [--json]   every Bink file the game can open: version, size, frames, rate, alpha
                                     (header word 9 bit 0x100000), largest frame, audio tracks, bytes, source (disc / dlc / mod), file offset
    q movie id N [--json]            everything one number does: the file(s), the set 0 byte, sets 1..4 bits, table 106 rows, LSD list 0 / 1 rows (value, unlock,
                                     text id + text), PRO words using it, evtmov names, event tron, free / taken (titantron_ids.md as code)
    q movie pick [--arena A] [--movie M] [--minitron W] [--bank B] [--mode G] [--flags F] [--json]   video_tron.md block C as a function: per channel 0 / 1 / 2 the
                                     file or nothing (= the grab), loop word, the rule line that decided it, and the entrance's on / off per stage key
                                     (sub_8234B180). Defaults: arena 5, movie 343, minitron = movie, bank = movie, mode 0, flags 0xF (all entrance bits on)
    q movie arena NN|caen[K] [--key K] [--tris] [--json]   per screen key 800..814: present, channel (sub_824EC3C0's two tables), sampler, mesh UV islands (box and
                                     triangles with --tris / --json) in frame pixels of the channel's frame, material words (effect, cull, technique, vertex
                                     colour range), light set 500, the per-look rules (idle / entrance / match) and the slot look gate (q slotgate's game rule)
    q movie sheet N [--png OUT]      the 320x320 sheet rows (0-223 picture, four 24-row strips) of tron N and which key of which arena samples which rows
    q movie events [--bank B] [--json]   the entrance EV command blocks of the Entrance pacs: kind-1 (tron) records with start / end (cue, frame), plus the code default;
                                     the banks holding a record of each kind (S115 QMOVIE2)
    q movie ids [--free|--taken] [--range A..B] [--json]   one row per id (default 0..999): FREE / TAKEN, the rule line that decided it, the totals (qmovie_all.py)
    q movie arenas [--key K] [--json]   the `arena` rows of every bgNN pac + caen0 in one table (material words, blend / z write, alpha byte), totals per key
    q movie channels                 the static channel table (0 tron, 1 panels, 2 wall / wipe, 3-5 menus / story / UI, -1 grab): openers and request words
    q movie --check                  runs every view on the player's files and fails when a row does not carry the file offset or code address it was read from

Every rule printed cites its code address and mark ([C] read, [L] likely); the readers are tools\q\qmovie_data.py, the rules tools\q\qmovie_rules.py.
Selftest (planted files, twins): py -I tools\q\qmovie_selftest.py
"""
import json
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qmovie_data as D      # noqa: E402
import qmovie_rules as R     # noqa: E402


class MovieError(Exception):
    pass


def mk(m):
    return '[%s]' % m


# ------------------------------------------------------------------------------------------------------------------------------------ files

def view_files(kind=None, tag=None, mid=None):
    rows = D.census()
    sel = [r for r in rows if (kind is None or r['kind'] == kind) and (tag is None or r.get('tag') == tag) and (mid is None or r['id'] == mid)]
    per = {}
    for r in rows:
        k = r['kind'] if r['kind'] != 'evtmov' else 'evtmov/' + r['tag']
        per[k] = per.get(k, 0) + 1
    alpha = sorted({(r['kind'], r.get('tag', ''), r['id']) for r in rows if r.get('alpha')})
    odd = sorted({(r['kind'], r.get('tag', ''), r['id'], r.get('fps')) for r in rows if r.get('fps') and abs(r['fps'] - 29.97) > 0.01})
    import qmovie_all
    return dict(rows=sel, per_kind=per, total=len(rows), alpha=len(alpha), odd_rate=odd, kinds=qmovie_all.files_summary(rows))


def print_files(r):
    import qmovie_all
    print('movie files: %d Bink files read (%s); shown %d' % (r['total'], ', '.join('%s %d' % kv for kv in sorted(r['per_kind'].items())), len(r['rows'])))
    qmovie_all.print_files_summary(r['kinds'])
    for x in r['rows']:
        if x.get('version'):
            print('  %-7s %-14s %-4s %4dx%-4d %5d fr %7.3f fps (%d/%d) %-5s largest %6d tracks %d %9d B  %-12s @%s%s' % (
                x['kind'], x['name'], x['version'], x['width'], x['height'], x['frames'], x['fps'] or 0, x['rate'], x['rate_div'], 'alpha' if x['alpha'] else '-',
                x['largest'], x['tracks'], x.get('bytes', 0), x['source'], x['at'], '  (stored swapped)' if x.get('stored_swapped') else ''))
        else:
            print('  %-7s %-14s %s  %-12s @%s' % (x['kind'], x['name'], x.get('note', ''), x['source'], x['at']))
    print('-- %d with the alpha flag (header word 9 bit 0x100000); rates other than 29.97: %s' % (
        r['alpha'], ', '.join('%s %s%d %.3f' % (k, t + '/' if t else '', i, f) for k, t, i, f in r['odd_rate'][:20]) or 'none') +
        (' (+%d more)' % (len(r['odd_rate']) - 20) if len(r['odd_rate']) > 20 else ''))


# ------------------------------------------------------------------------------------------------------------------------------------ id

def text_of(tid):
    try:
        import qgx
        if os.environ.get('WWE_QMOVIE_GAME'):
            return None
        h = qgx.cmd_text(tid)
        return h[0]['text'] if h else None
    except Exception:       # noqa: BLE001
        return None


def view_id(n, texts=True):
    m = D.msc()
    rows = D.census()
    out = []

    def add(what, val, at, mark='C'):
        out.append(dict(what=what, value=val, at=at, mark=mark))
    fid = R.tron_file_id(n)
    files = [r for r in rows if r['kind'] == 'tron' and r['id'] == fid]
    if fid != n:
        add('file id', 'clamped to %d (below 0 or above 999 -> 999)' % fid, 'sub_822C3350')
    f, mods = R.tron_files(rows, fid)
    for r in files:
        add('tron file', '%s %s %s%s' % (r['source'], r['name'], ('%s %dx%d %d fr %.3f fps%s' % (r['version'], r['width'], r['height'], r['frames'], r['fps'] or 0, ' alpha' if r['alpha'] else ''))
                                       if r.get('version') else r.get('note', ''), '  <- the game opens this one (DLC resolver first; between two packs [L])' if r is f else ''), r['at'])
    if not files:
        add('tron file', 'none: no titantron\\%03d.bik2 on the disc, a pack or the mods folder' % fid, 'sub_822C3350 +18..+A4 (the path the game opens)')
    s0 = D.set0_byte(m, n)
    lf = m.get(400)
    add('set 0 byte', '%d: %s' % (s0, 'a SHEET tron: big screen key 804 (808 in a created arena), the 2D tron cropped to 0.6875' if s0 else 'whole quad: key 803, no 2D crop'),
        '%s; sub_822C3168, sub_8234B180 +168, sub_823431A8 +398..+3A8' % (lf['at'] if lf else 'no leaf 400 read'))
    for s, what in ((1, 'MVSB wall (by the mini-tron word)'), (2, 'MVSW panels + keys 802 / 809 instead of 801 / 808'), (3, 'banner key 807 instead of 806'), (4, 'arena MVAB (ids 0..63, as an arena id)')):
        lf = m.get(400 + s)
        add('set %d bit' % s, '%d  (%s)' % (D.set_bit(m, s, n), what), '%s; sub_822C31A8' % (lf['at'] if lf else 'no leaf %d read' % (400 + s)))
    for x in D.table106():
        c = x['cols']
        if n in c[2:8] or (len(c) > 7 and n in (c[6], c[7])):
            add('table 106', 'row %s (column 6 = %s, column 7 = %s)%s' % (' '.join(map(str, c)), c[6] if len(c) > 6 else '?', c[7] if len(c) > 7 else '?',
                                                                    '  <- for a movie id >= 600 matching column 6 the id becomes column 7' if n >= 600 and len(c) > 7 and c[6] == n else ''),
                x['at'] + '; sub_8231BB60 +A4..+F0')
    lsd = D.lsd_lists()
    for li, name in ((0, 'MOVIE'), (1, 'MINI-TRON')):
        L = lsd.get(li)
        if not L:
            continue
        for r in L['rows']:
            if r['value'] == n:
                t = text_of(r['text']) if texts else None
                add('LSD list %d (%s)' % (li, name), 'row %d: value %d, unlock %d, text %d%s  [%s]' % (r['row'], r['value'], r['unlock'], r['text'], (' = %r' % t) if t else '', L['source']),
                    r['at'] + '; sub_83358B50')
    for slot, p in sorted(D.pro_words().items()):
        hit = [lab for off, lab in D.PRO_WORDS if p['words'][off] == n]
        if hit:
            add('PRO slot %d' % slot, ', '.join(hit) + '  [%s]' % p['source'], p['at'])
    ev = R.evtmov_index(rows)
    for tag in R_TAGS:
        r = ev.get((tag, n))
        if r:
            add('evtmov ' + tag, '%s %s %dx%d %d fr%s' % (r['name'], r.get('version', '?'), r.get('width', 0), r.get('height', 0), r.get('frames', 0), ' alpha' if r.get('alpha') else ''),
                r['at'], 'C' if tag in ('MVSW', 'MVSB', 'MOV', 'MVAB', 'MOVT') else 'C')
    ev_in, ev_why, ev_at = R.event_rule(n)
    if ev_in:
        add('event tron', 'yes (%s): loop 0 (closed after its last frame), the tron screens go off, a runtime value is swapped in' % ev_why, ev_at + '; sub_8234AED8 +2C..+60')
    if R.is_event_tron(n) or n == 685:
        add('alpha open', 'the tron request asks BinkOpen for the alpha plane (flag 0x00100000)', 'sub_8234B038')
    if n in R.CODE_NAMED:
        add('code constant', R.CODE_NAMED[n], R.CODE_NAMED_AT)
    if 0 <= n <= 396:
        add('character id', 'in 0..396 (a character / slot id: not free)', 'titantron_ids.md "Free in every space" [C]')
    elif 397 <= n <= 499:
        add('slot id', 'in 397..499 (an import slot: not free, a pre-ENTMOV save holds movie = slot)', 'TRONSLOT 1.11 [C]')
    # S115 QMOVIE2: the event set (sub_8234AE28) takes an id too (titantron_ids.md "Free in every space"); the first taking row in row order is the deciding line
    takers = [o for o in out if (o['what'] == 'tron file' and 'none' not in o['value'])
              or o['what'].startswith(('LSD', 'PRO', 'evtmov MVSW', 'evtmov MVSB', 'event tron', 'code constant', 'character id', 'slot id'))
              or (o['what'].startswith('set ') and o['what'][4] in '123' and o['value'].startswith('1'))]
    taken = [o['what'] for o in takers]
    free = not taken
    add('verdict', ('FREE in every space%s' % (' (sheet band: nonzero set 0 byte)' if s0 else ' (zero set 0 byte: key 803, not the sheet band)')) if free else 'TAKEN by: ' + ', '.join(sorted(set(taken))),
        'titantron_ids.md "Free in every space" (no file, no MVSW / MVSB name, sets 1..3 clear, no LSD 0 / 1 value, no PRO word, not in the event set (sub_8234AE28), '
        'not code-named, not a character / slot id) [C]')
    d = takers[0] if takers else out[-1]
    return dict(id=n, rows=out, free=free, by=sorted(set(taken)), set0=s0, decided=dict(what=d['what'], value=d['value'], at=d['at']))


R_TAGS = ('MVSW', 'MVSB', 'MOV', 'MVAB', 'MOVT', 'MOVN', 'MOVL')


def print_id(r):
    print('movie id %d' % r['id'])
    for x in r['rows']:
        print('  %-20s %s  %s  @%s' % (x['what'], x['value'], mk(x['mark']), x['at']))


# ------------------------------------------------------------------------------------------------------------------------------------ pick

def view_pick(arena=5, movie=343, minitron=None, bank=None, mode=0, flags=0xF):
    minitron = movie if minitron is None else minitron
    bank = movie if bank is None else bank
    r = R.pick(D.msc(), D.table106(), D.census(), arena, movie, minitron, bank, mode, flags)
    rows = [dict(what='input', value=t, at=a, mark=k) for t, a, k in r['lines']]
    for c in (0, 1, 2):
        x = r['channels'][c]
        rows.append(dict(what='channel %d' % c, value='%s; loop %s; %s' % (x['file'], x.get('loop'), x['rule']), at=x['at'], mark=x.get('mark', 'C'),
                         frame=x.get('frame'), mods=x.get('mods', [])))
    try:
        present = set(int(k) for k in D.screen_models(('caen', 0) if 200 <= arena <= 249 else ('bg', arena))['keys'])
    except D.MovieDataError:
        present = None
    for k in sorted(r['keys']):
        x = r['keys'][k]
        ch = R.channel_of(arena, k)
        absent = '' if present is None or k in present else '  (the arena pac has no key %d: nothing to draw)' % k
        rows.append(dict(what='key %d' % k, value='%s  (channel %d) %s%s' % ('ON ' if x['on'] else 'off', ch, x['why'], absent), at=x['at'], mark=x.get('mark', 'C')))
    rest = [k for k in range(800, 815) if k not in r['keys'] and R.channel_of(arena, k) >= 0]
    if rest:
        rows.append(dict(what='other keys', value='%s: not set by the entrance pick (their record bit 0x80 keeps what the look reset / stage show left)' % ' '.join(map(str, rest)),
                         at='sub_8234B180 (sets only the keys above); sub_824EC268, sub_824EBF48', mark='L'))
    return dict(inputs=r['inputs'], rows=rows, channels=r['channels'], keys={str(k): v for k, v in r['keys'].items()})


def print_pick(r):
    i = r['inputs']
    print('movie pick: arena %d, movie %d, minitron %d, bank %d, mode %d, entrance flags 0x%X (set0[movie] = %d)' % (i['arena'], i['movie'], i['minitron'], i['bank'], i['mode'], i['flags'], i['set0']))
    for x in r['rows']:
        print('  %-10s %s  %s  @%s' % (x['what'], x['value'], mk(x['mark']), x['at']))
        for mline in x.get('mods') or []:
            print('  %-10s also: %s' % ('', mline))
    print('  (time: the tron is opened held on frame 0 at preload and plays at its event start, cue 0 frame 0 by the code default (sub_82333170 [C]); panels / wall play at open; '
          'all three stop at the entrance -> match hand-off (sub_8232F5C8 [C], L hand-off); `q movie events --bank B`)')


# ------------------------------------------------------------------------------------------------------------------------------------ arena

def parse_arena(w, rest):
    import re
    w = w.lower()
    m = re.match(r'^caen(\d*)$', w)
    if m:
        if m.group(1):
            return ('caen', int(m.group(1))), rest
        if rest and rest[0].isdigit():
            return ('caen', int(rest[0])), rest[1:]
        return ('caen', 0), rest
    m = re.match(r'^(?:bg|a)?(\d+)$', w)
    if m:
        return ('bg', int(m.group(1))), rest
    raise MovieError('ARENA is a bgNN number or caen[K], not %r' % w)


def channel_frame(ch, A2, ev, sizes=None):
    """the frame size the key's channel gives in this arena: the arena's own MOV / MVAB file when present, else the stock size [C header]"""
    if ch == 1 and ev.get(('MOV', A2)) and ev[('MOV', A2)].get('width'):
        r = ev[('MOV', A2)]
        return r['width'], r['height'], 'MOV/M%03d header @%s' % (A2, r['at'])
    if ch == 2 and ev.get(('MVAB', A2)) and ev[('MVAB', A2)].get('width'):
        r = ev[('MVAB', A2)]
        return r['width'], r['height'], 'MVAB/M%03d header @%s' % (A2, r['at'])
    if ch in R.CHANNEL_FRAME:
        w, h = R.CHANNEL_FRAME[ch]
        extra = ''
        if ch == 0 and sizes:
            extra = '; the tron files: %s' % ', '.join('%s %d' % ('%dx%d' % s, n) for s, n in sorted(sizes.items(), key=lambda kv: -kv[1]))
        return w, h, 'the stock %s size (no arena file; the playing file\'s header decides at run time, sub_8359AB88%s)' % ({0: 'tron sheet', 1: 'panel', 2: 'wall'}[ch], extra)
    return None, None, 'the grab: the game\'s own resolved picture (UV shown normalised)'


def px_box(box, w, h):
    if not w:
        return None
    u0, v0, u1, v1 = box
    return [round(u0 * w, 1), round(v0 * h, 1), round(u1 * w, 1), round(v1 * h, 1)]


def gate_verdicts(key, toks, A):
    """q slotgate's GAME rule (sub_824E7190) for the key's 50001 flags, per look; [L]: the gate's walk over keys 800..814 is not read"""
    import qslotgate as G
    looks = ['match', 'entrance', 'cutscene']
    r = G.run_slot(key, toks or '', A, looks, ours=lambda cases: [G.game_skipped(*c) for c in cases])
    return {lk: G.verdict_line(r['looks'][lk]['game']) for lk in looks}


def view_arena(arena, key=None, tris=False, with_gate=True):
    A = 200 if arena[0] == 'caen' else arena[1]
    A2 = R.a2_of(A)
    sm = D.screen_models(arena, with_tris=tris)
    cen = D.census()
    ev = R.evtmov_index(cen)
    sizes = {}
    for r in cen:
        if r['kind'] == 'tron' and r.get('width'):
            sizes[(r['width'], r['height'])] = sizes.get((r['width'], r['height']), 0) + 1
    m = D.msc()
    rec = D.arena_row(m, A)
    rows = []
    for k in D.SCREEN_KEYS:
        if key is not None and k != key:
            continue
        ks = sm['keys'].get(str(k))
        ch = R.channel_of(A, k)
        if not ks:
            rows.append(dict(key=k, present=False, channel=ch, at='%s PACH %d (no key %d)' % (sm['pac'], sm['pach'], k)))
            continue
        w, h, fat = channel_frame(ch, A2, ev, sizes)
        meshes = []
        for me in ks['meshes']:
            isl = []
            for x in me.get('islands', []):
                d = dict(tris=x['tris'], uv=x['box'], px=px_box(x['box'], w, h))
                if tris and me.get('tris_uv'):
                    d['triangles_px'] = [[[round(u * (w or 1), 2), round(v * (h or 1), 2)] for u, v in me['tris_uv'][t]] for t in x['tri_ids']]
                isl.append(d)
            meshes.append(dict(mesh=me['mesh'], verts=me['verts'], effect=me['effect'], sampler=me['samplers'].get('sampDiffusePrm', me['samplers'].get('g_mDiffusePrm', '')),
                               samplers=me['samplers'], cull='0x%X (%s)' % (me['cull'], 'one-sided' if me['cull'] & 2 else 'two-sided'), tech=me['tech'],
                               vcolor=[me.get('cmin'), me.get('cmax')], uv_min=me.get('uv_min'), uv_max=me.get('uv_max'), islands=isl,
                               outside=bool(me.get('uv_min') and (min(me['uv_min']) < -1e-4 or max(me['uv_max']) > 1 + 1e-4)), note=me.get('note', ''),
                               words=R.mesh_words(me)))
        toks = sm['flags'].get(str(k))
        try:
            gate = gate_verdicts(k, toks, A) if with_gate else {'not run': 'q movie arena NN prints it'}
        except Exception as e:      # noqa: BLE001
            gate = {'error': str(e)[:80]}
        rows.append(dict(key=k, present=True, channel=ch, channel_at=R.TABLE_AT, frame=[w, h], frame_at=fat, meshes=meshes, at=ks['at'], flags=toks,
                         flags_at=sm.get('flags_at'), looks=R.look_rows(A, k, ch), gate=gate, blend=R.slot_blend(toks)))
    light = sm.get('light')
    return dict(arena='caen%d' % arena[1] if arena[0] == 'caen' else 'bg%02d' % arena[1], id=A, a2=A2, pac=sm['pac'], row=rec, light=light, rows=rows,
                keys_present=sum(1 for r in rows if r['present']))


def print_arena(r):
    rec = r['row']
    print('movie arena %s (arena id %d, A2 %d): %d screen keys present in %s; table %s %s' % (
        r['arena'], r['id'], r['a2'], r['keys_present'], r['pac'], 'created (200..249)' if 200 <= r['id'] <= 249 else 'shipped', mk('C') + ' @' + R.TABLE_AT))
    if rec:
        print('  arena row: stage media byte +24 = %d, MOVT byte +5 = %d%s, path %r  @%s' % (rec['media'], rec['movt'], ' (none)' if rec['movt'] >= 100 else '', rec['path'], rec['at']))
    lt = r['light']
    if lt:
        if lt.get('present'):
            print('  light set 500: sky %s ground %s lights %s (of %d sets) [C file; the Kane-style remap at entrances: sub_8233AF98]  @%s' % (lt['sky'], lt['ground'], lt['lights'][:3], lt['sets'], lt['at']))
        else:
            print('  light set 500: %s  @%s' % ('absent (%s sets)' % lt.get('sets') if lt.get('present') is False else lt.get('error'), lt['at']))
    for x in r['rows']:
        if not x['present']:
            print('  key %d  absent (channel %d would be bound)  @%s' % (x['key'], x['channel'], x['at']))
            continue
        print('  key %d  channel %2d  frame %s  @%s' % (x['key'], x['channel'], ('%dx%d' % tuple(x['frame'])) if x['frame'][0] else 'grab', x['at']))
        print('     frame from: %s' % x['frame_at'])
        bl = x['blend']
        print('     blend / depth: slot record +8 = 0x%02X (tokens %r): group %d, blend %s, z write %d  %s  @%s' % (
            bl['byte8'], bl['tokens'], bl['group'], bl['blend'], bl['zwrite'], mk(bl['mark']), bl['at']))
        for me in x['meshes']:
            print('     mesh %d: %d verts, %s, sampler %r, cull %s, tech %s, vcolor bytes 24..27 min %s max %s%s' % (
                me['mesh'], me['verts'], me['effect'], me['sampler'], me['cull'], me['tech'], me['vcolor'][0], me['vcolor'][1], '  ** UV outside [0, 1] **' if me['outside'] else ''))
            if me['note']:
                print('       note: %s' % me['note'])
            wd = me['words']
            print('       material words: cull word 0x%X (%s), technique %s; ALPHA byte (S0 vertex +24) %s; the record holds no blend / depth word  [C]  @%s' % (
                wd['cull_word'] or 0, 'one-sided' if wd['one_sided'] else 'two-sided', wd['technique'],
                ('%d..%d%s' % (wd['alpha'][0], wd['alpha'][1], ' (reaches below 255: blended)' if wd['alpha_blends'] else '')) if wd['alpha'] else '?', wd['at']))
            if me['uv_min']:
                box = me['uv_min'] + me['uv_max']
                print('       all %d island(s): uv %s  px %s' % (len(me['islands']), [round(c, 4) for c in box], px_box(box, *x['frame'])))
            for i, isl in enumerate(me['islands'][:8]):
                print('       island %d: %d tris  uv %s  px %s' % (i, isl['tris'], [round(c, 4) for c in isl['uv']], isl['px']))
            if len(me['islands']) > 8:
                print('       ... %d more islands (--json lists all)' % (len(me['islands']) - 8))
        lk = x['looks']
        for name in R.LOOKS:
            y = lk[name]
            on = {True: 'ON ', False: 'off', None: '?  '}[y['on']]
            print('     %-8s %s %s  %s  @%s' % (name, on, y['why'], mk(y.get('mark', 'C')), y['at']))
        g = x['gate']
        print('     slot gate (q slotgate game rule, flags %r): %s  [L: that sub_824E7190 gates keys 800..814 is not read]' % (
            x['flags'], '; '.join('%s %s' % kv for kv in g.items())))


# ------------------------------------------------------------------------------------------------------------------------------------ sheet

BANDS = [(0, 223, 'picture (big screen 804)'), (224, 247, 'strip 1'), (248, 271, 'strip 2'), (272, 295, 'strip 3'), (296, 319, 'strip 4')]


def all_arenas():
    return [('bg', n) for n in D.bg_arenas()] + [('caen', 0)]


def view_sheet(n):
    rows = D.census()
    f, _ = R.tron_files(rows, R.tron_file_id(n))
    m = D.msc()
    s0 = D.set0_byte(m, n)
    W, H = (f['width'], f['height']) if f and f.get('width') else (320, 320)
    users = []
    for ar in all_arenas():
        A = 200 if ar[0] == 'caen' else ar[1]
        try:
            sm = D.screen_models(ar)
        except D.MovieDataError:
            continue
        for k, ks in sorted(sm['keys'].items()):
            if R.channel_of(A, int(k)) != 0:
                continue
            for me in ks['meshes']:
                if not me.get('uv_min'):
                    continue
                (u0, v0), (u1, v1) = me['uv_min'], me['uv_max']
                users.append(dict(arena='caen%d' % ar[1] if ar[0] == 'caen' else 'bg%02d' % ar[1], key=int(k), mesh=me['mesh'], tris=me.get('tris'), islands=len(me.get('islands', [])),
                                  rows=[int(round(v0 * H)), int(round(v1 * H)) - 1], cols=[int(round(u0 * W)), int(round(u1 * W)) - 1],
                                  boxes=[[int(round(b[0] * W)), int(round(b[1] * H)), int(round(b[2] * W)) - 1, int(round(b[3] * H)) - 1] for b in (i['box'] for i in me.get('islands', []))],
                                  at=ks['at']))
    by = {}
    for u in users:
        by.setdefault((u['key'], tuple(u['rows'])), []).append(u['arena'])
    summary = [dict(key=k, rows=list(rw), arenas=sorted(set(a)), at=R.TABLE_AT + '; the meshes\' S2 UV (qasset_mesh.read_model)') for (k, rw), a in sorted(by.items())]
    bands = [dict(rows=[a, b], what=w, at='video_tron.md "The tron sheet" (row profiles of 6 trons, S18) [C]') for a, b, w in BANDS]
    return dict(id=n, file=f['at'] if f else None, size=[W, H], set0=s0, sheet=bool(s0), bands=bands, users=users, summary=summary,
                set0_at=(m.get(400) or {}).get('at', 'no leaf 400') + '; sub_822C3168')


def write_png(path, w, h, px):
    raw = b''.join(b'\0' + bytes(px[y * w * 3:(y + 1) * w * 3]) for y in range(h))

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def sheet_png(r, out):
    """a schematic of the sheet (no movie pixels): the bands as greys, every channel-0 island box outlined (804 red, 807 green, 803 blue, 808 yellow)"""
    W, H = r['size']
    px = bytearray(W * H * 3)
    greys = [60, 100, 130, 160, 190]
    for i, (a, b, _) in enumerate(BANDS):
        for y in range(a, min(b + 1, H)):
            px[y * W * 3:(y + 1) * W * 3] = bytes([greys[i]]) * (W * 3)
    col = {804: (230, 40, 40), 807: (40, 200, 40), 803: (60, 90, 240), 808: (240, 220, 40)}
    for u in r['users']:
        c = col.get(u['key'], (255, 255, 255))
        for b in u['boxes']:
            x0, x1 = max(0, b[0]), min(W - 1, b[2])
            y0, y1 = max(0, b[1]), min(H - 1, b[3])
            if x1 < x0 or y1 < y0:
                continue
            for x in range(x0, x1 + 1):
                for y in (y0, y1):
                    px[(y * W + x) * 3:(y * W + x) * 3 + 3] = bytes(c)
            for y in range(y0, y1 + 1):
                for x in (x0, x1):
                    px[(y * W + x) * 3:(y * W + x) * 3 + 3] = bytes(c)
    write_png(out, W, H, px)


def print_sheet(r):
    print('movie sheet %d: file %s, %dx%d, set0 byte %d -> %s  @%s' % (r['id'], r['file'] or 'none', r['size'][0], r['size'][1], r['set0'],
                                                                    'a SHEET (big screen rows 0-223, banner strips 224-319)' if r['sheet'] else 'whole quad (key 803)', r['set0_at']))
    for b in r['bands']:
        print('  rows %3d-%3d  %s  @%s' % (b['rows'][0], b['rows'][1], b['what'], b['at']))
    print('  who samples which rows (channel-0 keys, every arena; rows = v x %d):' % r['size'][1])
    for s in r['summary']:
        print('    key %d rows %3d-%3d  %2d arenas: %s  @%s' % (s['key'], s['rows'][0], s['rows'][1], len(s['arenas']), ' '.join(s['arenas']), s['at']))


# ------------------------------------------------------------------------------------------------------------------------------------ events

def view_events(bank=None):
    tabs = D.ev_tables()
    kinds = {}
    tron = []
    for t in tabs:
        for rr in t.get('records', []):
            kinds[rr['kind']] = kinds.get(rr['kind'], 0) + 1
            if rr['kind'] == 1:
                tron.append(dict(bank=t['bank'], source=t['source'], start=rr['start'], end=rr['end'], p0=rr['p0'], p1=rr['p1'], at=rr['at']))
    default = dict(what='code default', value='kind 1 (tron), param 999, start (cue 0, frame 0), end (cue 100, frame 0) for bank ids 1..789 / 10000..14999 outside 4000..5999 '
                   'and the 800-859 branches, when sub_82314EE0(bank) holds [L: sub_82314EE0 not modelled]', at='sub_82333170 +2C..+88; sub_823339B0 +CC..+E0', mark='C')
    per = {}
    for t in tabs:
        s = per.setdefault('disc' if t['source'] == 'disc' else 'dlc', dict(tables=0, blocks=0, kinds={}))
        s['tables'] += 1
        s['blocks'] += 1 if t.get('block') else 0
        for rr in t.get('records', []):
            s['kinds'][rr['kind']] = s['kinds'].get(rr['kind'], 0) + 1
    res = dict(tables=len(tabs), with_block=sum(1 for t in tabs if t.get('block')), errors=sum(1 for t in tabs if t.get('error')), kinds=kinds, tron=tron, default=default,
               pacs=len({t['at'].split('+')[0] for t in tabs}), per_source=per)
    import qmovie_all
    res['kind_banks'] = qmovie_all.event_banks(tabs)
    if bank is not None:
        mine = [t for t in tabs if t['bank'] == bank]
        res['bank'] = bank
        res['bank_tables'] = mine
        dflt = ((1 <= bank <= 789) or (10000 <= bank <= 14999)) and not (4000 <= bank <= 5999) and not (800 <= bank <= 859)
        res['bank_default'] = dflt
    return res


def print_events(r):
    print('movie events: %d base EV tables in %d Entrance pacs; %d carry a command block%s; kinds: %s' % (
        r['tables'], r['pacs'], r['with_block'], (', %d unreadable' % r['errors']) if r['errors'] else '',
        ', '.join('%d x %d' % (k, n) for k, n in sorted(r['kinds'].items(), key=lambda x: -x[1]))))
    for s, v in sorted(r['per_source'].items()):
        print('  %s: %d tables, %d with a command block; kinds: %s' % (s, v['tables'], v['blocks'], ', '.join('%d x %d' % (k, n) for k, n in sorted(v['kinds'].items(), key=lambda x: -x[1]))))
    import qmovie_all
    qmovie_all.print_event_banks(r['kind_banks'])
    print('  kind-1 (tron) records in the data: %d' % len(r['tron']))
    for t in r['tron']:
        print('    bank %d (%s): start (cue %d, frame %d), end (cue %d, frame %d), u16 +10 = %d, u32 +12 (data offset from +8) = 0x%X  [C]  @%s' % (t['bank'], t['source'], t['start'][0], t['start'][1], t['end'][0], t['end'][1], t['p0'], t['p1'], t['at']))
    d = r['default']
    print('  %s: %s  %s  @%s' % (d['what'], d['value'], mk(d['mark']), d['at']))
    if 'bank' in r:
        print('  bank %d: %d table(s); the code default applies by bank range: %s' % (r['bank'], len(r['bank_tables']), r['bank_default']))
        for t in r['bank_tables']:
            print('    %s: command block %s  @%s' % (t['source'], t.get('block', t.get('error')), t['at']))
            for rr in t.get('records', []):
                print('      kind %3d start (cue %d, frame %d) end (cue %d, frame %d) u16 +10 = %d, data +0x%X  @%s' % (rr['kind'], rr['start'][0], rr['start'][1], rr['end'][0], rr['end'][1], rr['p0'], rr['p1'], rr['at']))


# ------------------------------------------------------------------------------------------------------------------------------------ channels

def view_channels():
    return dict(rows=[dict(c) for c in R.CHANNELS], tables=dict(shipped=R.SHIPPED, created=R.CREATED, at=R.TABLE_AT))


def print_channels(r):
    print('movie channels (titan manager [0x8392477C], 6 records of 84 bytes at T+28; video_tron.md block B)')
    for c in r['rows']:
        print('  ch %2d  %s\n         files: %s\n         opened by: %s\n         request: %s  [C]  @%s' % (c['ch'], c['what'], c['files'], c['opener'], c['request'], c['at']))
    t = r['tables']
    print('  key -> channel (%s):' % t['at'])
    print('    key      ' + ' '.join('%4d' % k for k in sorted(t['shipped'])))
    print('    shipped  ' + ' '.join('%4d' % t['shipped'][k] for k in sorted(t['shipped'])))
    print('    200..249 ' + ' '.join('%4d' % t['created'][k] for k in sorted(t['created'])))


# ------------------------------------------------------------------------------------------------------------------------------------ --check

def walk_rows(obj, path='', out=None):
    """every dict in a result that is a ROW (a list element under rows / tron / users / summary / bands / bank_tables / records) -> (path, has at)"""
    out = [] if out is None else out
    if isinstance(obj, dict):
        for k, v in obj.items():
            if isinstance(v, list) and k in ('rows', 'tron', 'users', 'summary', 'bands', 'bank_tables', 'records'):
                for i, e in enumerate(v):
                    if isinstance(e, dict):
                        out.append(('%s.%s[%d]' % (path, k, i), bool(e.get('at'))))
                        walk_rows(e, '%s.%s[%d]' % (path, k, i), out)
            elif isinstance(v, (dict, list)):
                walk_rows(v, path + '.' + str(k), out)
    elif isinstance(obj, list):
        for i, e in enumerate(obj):
            walk_rows(e, '%s[%d]' % (path, i), out)
    return out


def run_check():
    views = [('files', lambda: view_files()), ('id 343', lambda: view_id(343)), ('id 845', lambda: view_id(845)), ('pick', lambda: view_pick()),
             ('pick arena 30', lambda: view_pick(arena=30)), ('arena 5', lambda: view_arena(('bg', 5))), ('arena caen0', lambda: view_arena(('caen', 0))),
             ('sheet 343', lambda: view_sheet(343)), ('events', lambda: view_events(104)), ('channels', lambda: view_channels()),
             ('ids', lambda: __import__('qmovie_all').view_ids()), ('arenas', lambda: __import__('qmovie_all').view_arenas())]
    bad_total = 0
    for name, fn in views:
        try:
            r = fn()
        except Exception as e:      # noqa: BLE001
            print('check %-14s ERROR %s' % (name, str(e)[:200]))
            bad_total += 1
            continue
        rows = walk_rows(r)
        bad = [p for p, ok in rows if not ok]
        bad_total += len(bad)
        print('check %-14s %5d rows, %d without a source%s' % (name, len(rows), len(bad), ('  first: ' + bad[0]) if bad else ''))
    print('movie --check: %s' % ('every row carries its file offset or code address' if not bad_total else '%d row(s) without a source' % bad_total))
    return 1 if bad_total else 0


# ------------------------------------------------------------------------------------------------------------------------------------ main

def main(argv):
    import argparse
    if '--check' in argv:
        return run_check()
    if not argv or argv[0] in ('-h', '--help'):
        print(__doc__)
        return 0
    sub, rest = argv[0], argv[1:]
    ap = argparse.ArgumentParser(prog='q movie ' + sub)
    ap.add_argument('--json', action='store_true')
    if sub == 'files':
        ap.add_argument('--kind', choices=['tron', 'season', 'title', 'evtmov'])
        ap.add_argument('--tag')
        ap.add_argument('--id', type=int)
        a = ap.parse_args(rest)
        r = view_files(a.kind, a.tag.upper() if a.tag else None, a.id)
        pr = print_files
    elif sub == 'id':
        ap.add_argument('n', type=int)
        a = ap.parse_args(rest)
        r = view_id(a.n)
        pr = print_id
    elif sub == 'pick':
        ap.add_argument('--arena', type=int, default=5)
        ap.add_argument('--movie', type=int, default=343)
        ap.add_argument('--minitron', type=int)
        ap.add_argument('--bank', type=int)
        ap.add_argument('--mode', type=int, default=0, help='the game mode word G+18576 (2 = the 30 Years match: the Cena wall gate)')
        ap.add_argument('--flags', type=lambda s: int(s, 0), default=0xF, help='the entrance flag bits b0..b3 (sub_82316CE8; default all on)')
        a = ap.parse_args(rest)
        r = view_pick(a.arena, a.movie, a.minitron, a.bank, a.mode, a.flags)
        pr = print_pick
    elif sub == 'arena':
        ap.add_argument('arena')
        ap.add_argument('more', nargs='*')
        ap.add_argument('--key', type=int)
        ap.add_argument('--tris', action='store_true', help='each island\'s triangles in frame pixels (with --json)')
        a = ap.parse_args(rest)
        ar, left = parse_arena(a.arena, a.more)
        if left:
            raise MovieError('unexpected: %s' % ' '.join(left))
        r = view_arena(ar, a.key, a.tris or a.json)
        pr = print_arena
    elif sub == 'sheet':
        ap.add_argument('n', type=int)
        ap.add_argument('--png')
        a = ap.parse_args(rest)
        r = view_sheet(a.n)
        if a.png:
            sheet_png(r, a.png)
            print('wrote %s (a schematic: bands as greys, island boxes: 804 red, 807 green, 803 blue, 808 yellow; no movie pixels)' % a.png)
        pr = print_sheet
    elif sub == 'events':
        ap.add_argument('--bank', type=int)
        a = ap.parse_args(rest)
        r = view_events(a.bank)
        pr = print_events
    elif sub == 'channels':
        a = ap.parse_args(rest)
        r = view_channels()
        pr = print_channels
    elif sub in ('ids', 'arenas'):
        import qmovie_all as QA
        if sub == 'ids':
            g = ap.add_mutually_exclusive_group()
            g.add_argument('--free', action='store_true')
            g.add_argument('--taken', action='store_true')
            ap.add_argument('--range', default='0..999', help='A..B (default 0..999)')
            a = ap.parse_args(rest)
            try:
                lo, hi = QA.parse_range(a.range)
            except ValueError as e:
                raise MovieError('--range is A..B: %s' % e)
            r = QA.view_ids('free' if a.free else 'taken' if a.taken else None, lo, hi)
            pr = QA.print_ids
        else:
            ap.add_argument('--key', type=int)
            a = ap.parse_args(rest)
            r = QA.view_arenas(a.key)
            pr = QA.print_arenas
    else:
        raise MovieError('unknown view %r: files | id N | ids | pick | arena NN|caen[K] | arenas | sheet N | events | channels | --check' % sub)
    if a.json:
        print(json.dumps(r, indent=1, default=list))
    else:
        pr(r)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except (MovieError, D.MovieDataError) as e:
        print('q: %s' % e, file=sys.stderr)
        sys.exit(2)
