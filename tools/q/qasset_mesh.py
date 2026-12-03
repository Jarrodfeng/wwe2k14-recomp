r"""qasset_mesh (S112 QMESH): `q asset mesh` = a model's MESH DATA in one call, read from the player's own pac file at query time (never stored, never committed).

Two S112 probes wrote scratch readers for this (NAMEPLATE: seven scans of the belt model's UVs, depths and texture regions; BARRLOGO: per-slot vertex bounds). The index
(`q asset`, qasset.py) finds the model (pac -> PACH -> entry); this module opens that entry in the file with our readers (tools\wm30\pac.py; tools\arena\arena_files.py
parse_jboy: the streams, the UV, the normals, the strips) and prints per mesh:
  index, vertex count, effect (the material class), sampler -> texture (every sampler slot), the UV range (S2 = the diffuse UV every model's shader reads;
  arena_files names it uv1: S1 holds skin pairs, not a UV), the position bounds (min / max x y z, centre; file space, no Y mirror), the bone palette (count + node
  names; record +0x08 / +0x0C, src\assets\jboy.h), the model's node count, and the flags the format carries: the arena slot text of entry 50001 (`s` / `a` / `r` / `z` ...),
  the cull word (one-sided / two-sided, record +0x8C), the diffuse texture's format and alpha statistics (from the index).

    q asset mesh PAC PACH [ENTRY]            a pac (stem / path) and a PACH (index or virtual-path word); ENTRY = entry path or key (no ENTRY = every model of the PACH)
    q asset mesh slot ARENA SLOT...           arena bgNN stage slots or keys (394-397 = a range; key slots such as 951 too): the slot's flag text is shown
    q asset mesh id evtobj|bgetc|weapon N [ENTRY]   an event prop id / bgEtc PACH / weapon key, as `q asset id` resolves it
  --mesh N        only that mesh index
  --match REGEX   only meshes whose effect, sampler names, texture names or palette node names match (case-insensitive; q's own --where, which every verb
                  takes, filters the printed LINES and would cut a mesh's block apart)
  --uv-grid [N]   which cells of an N x N grid over UV 0..1 the mesh's triangles cover (default 8; v = 0 is the top row, as in the texture)
  --depth         each mesh's offset along its own normal (the mean of its file normals) against the other meshes of the same model: lines through its triangle
                  centres along that normal are cut with the other mesh's triangles; + = this mesh is in FRONT of the other (NAMEPLATE: "the plate quad sits 0.05 in front of
                  mesh 0"). A mesh whose normals spread (|mean normal| < 0.5) is marked `curved` (the offset is still measured along the mean)
  --against ENTRY:MESH   the depth against that one mesh of the same PACH, another entry too (S112 HELDPLATE: entry 4's plate quad vs entry 0's metal)
  Each mesh also prints its skin weights by node (S1 pairs through the 1-based palette), the vertex colour range (S0 bytes 24..27) and the strip winding against its file
  normals (triangles that agree / are against).
    q asset census --samples TEX [--pac P] [--pach A..B]   index only: every PACH / entry / mesh whose sampler names TEX (exact), tallied by the set of entries carrying it
  --limit N / --all   meshes shown (a cut list ends with `showing N of M; all: <the exact call>`); --json is never cut
A record of the shifted layout (bgEtc /STG3/WPO2, record 0xB4) and a mesh whose streams do not tile get their index row (effect, samplers, verts) and the note `no geometry`.
Selftest: py -I tools/q/qasset_mesh_selftest.py (a fixture model, planted twins, then the NAMEPLATE / BARRLOGO real checks when the game files exist).
"""
import os
import re
import struct

SAMPLES = 64            # --depth: at most this many triangle centres per mesh
NEAREST = 3             # --depth: the nearest other meshes printed per mesh
CURVED = 0.5            # --depth: |mean file normal| below this = curved


def be32(b, o):
    return struct.unpack_from('>I', b, o)[0]


def cstr(b):
    return bytes(b).split(b'\0')[0].decode('latin1')


# ------------------------------------------------------------------------------------------------------------------------------- which models (the index)

ENTRY_SQL = ('SELECT entry.id AS entry_id, entry.path AS epath, entry.eid AS eid, entry.depth AS depth, entry.kind AS kind, pach.id AS pach_id, pach.idx AS pidx, '
             'pach.off AS off, pach.vpath AS vpath, pacs.id AS pac_id, pacs.path AS pac FROM entry JOIN pach ON entry.pach_id = pach.id JOIN pacs ON pach.pac_id = pacs.id ')


def one_pac(con, frag, h):
    """a single pac row for FRAG, or an error text: several matches prefer the one game-folder pac (pac/...)"""
    prs = h.pac_rows(con, frag)
    if not prs:
        return None, 'no pac matches "%s"' % frag
    if len(prs) > 1:
        game = [p for p in prs if p['path'].startswith('pac/')]
        if len(game) == 1:
            return game[0], ''
        return None, 'several pacs match "%s": %s' % (frag, ', '.join(p['path'] for p in prs[:12]))
    return prs[0], ''


def entry_match(e, sel):
    return e['epath'] == sel or (sel.isdigit() and e['eid'] == int(sel) and e['depth'] == 0) or e['epath'].endswith('/' + sel)


def slot_list(words):
    out = []
    for w in words:
        m = re.match(r'^(\d+)(?:-(\d+))?$', w)
        if not m:
            return None
        lo = int(m.group(1))
        hi = int(m.group(2)) if m.group(2) else lo
        out += list(range(lo, hi + 1))
    return out


def targets(con, args, h):
    """-> (model entry rows, error text)"""
    if args[0].lower() == 'slot':
        if len(args) < 3:
            return [], 'q asset mesh slot ARENA SLOT... (a bgNN number and one or more slots / keys, N-M = a range)'
        if not args[1].isdigit():
            return [], 'ARENA is a bgNN number (the created arena caen[K] is not read here: q asset pac parts_ent K)'
        slots = slot_list(args[2:])
        if not slots:
            return [], 'a slot is N or N-M, not %s' % ' '.join(args[2:])
        p, err = one_pac(con, 'bg%02d' % int(args[1]), h)
        if err:
            return [], err
        rows = con.execute(ENTRY_SQL + 'WHERE pacs.id = ? AND entry.depth = 0 AND entry.kind = "model" AND entry.eid IN (%s) ORDER BY pach.idx, entry.eid' % ','.join('?' * len(slots)),
                           [p['id']] + slots).fetchall()
        if not rows:
            return [], 'no model at slot(s) %s of %s' % (' '.join(args[2:]), p['path'])
        return rows, ''
    if args[0].lower() == 'id':
        if len(args) < 3 or not args[2].isdigit():
            return [], 'q asset mesh id evtobj|bgetc|weapon N [ENTRY]'
        r = h.cmd_id(con, args[1].lower(), int(args[2]))
        if 'error' in r:
            return [], r['error']
        rows = []
        for text, pid, idx, sub in r['hits']:
            for e in con.execute(ENTRY_SQL + 'WHERE pacs.id = ? AND pach.idx = ? AND entry.kind = "model" ORDER BY entry.id', (pid, idx)):
                if sub and not (e['epath'] == sub or e['epath'].startswith(sub + '/')):
                    continue
                if len(args) > 3 and not entry_match(e, args[3]):
                    continue
                rows.append(e)
        if not rows:
            return [], 'id %s %s: no model entry%s (q asset id %s %s)' % (args[1], args[2], ' "%s"' % args[3] if len(args) > 3 else '', args[1], args[2])
        return rows, ''
    if len(args) < 2:
        return [], 'give a PACH too: q asset mesh PAC PACH [ENTRY] (q asset pac %s lists them)' % args[0]
    p, err = one_pac(con, args[0], h)
    if err:
        return [], err
    phs = h.pach_rows(con, p['id'], args[1])
    if not phs:
        return [], 'no PACH "%s" in %s' % (args[1], p['path'])
    rows = []
    for ph in phs[:4]:
        for e in con.execute(ENTRY_SQL + 'WHERE pach.id = ? AND entry.kind = "model" ORDER BY entry.id', (ph['id'],)):
            if len(args) > 2 and not entry_match(e, args[2]):
                continue
            rows.append(e)
    if not rows:
        return [], 'no model entry%s in %s PACH %s (q asset pac %s %s)' % (' "%s"' % args[2] if len(args) > 2 else '', p['path'], args[1], args[0], args[1])
    return rows, ''


# ------------------------------------------------------------------------------------------------------------------------------- the file

def pac_file(h, rel):
    """the pac's path on disk: game_data\\extracted\\<rel>, game_data\\dlc\\..., or the mods folder (qasset.scan's naming, reversed)"""
    g = h.game_dir()
    if rel.startswith(h.qasset_mods.PREFIX):
        return os.path.join(h.qasset_mods.mods_dir(g), rel[len(h.qasset_mods.PREFIX):])
    if rel.startswith('dlc/'):
        return os.path.join(g, 'dlc', rel[4:])
    return os.path.join(g, 'extracted', rel)


def entry_bytes(data, off, epath):
    """the decoded bytes of entry EPATH ('0', '1000/29/0') of the PACH at file offset OFF (the first entry of a key, as the loaders take it)"""
    import pac
    cur, base = data, off
    keys = epath.split('/')
    for i, k in enumerate(keys):
        hit = None
        for eid, raw in pac.pach(cur, base):
            if eid == int(k):
                hit = raw
                break
        if hit is None:
            raise ValueError('entry %s: key %s not in the file (index stale? q asset update)' % (epath, k))
        cur, base = pac.decode(hit), 0
    return cur


def strip_tris(idx, n):
    """the strips (0xFFFF = a restart between groups) -> triangles in draw winding (every odd triangle of a strip swapped, degenerate ones counted for the parity:
    HELDPLATE wind.py), degenerate ones and any index past the vertex count dropped"""
    tris, run = [], []
    for i in idx.tolist():
        if i == 0xFFFF:
            run = []
            continue
        run.append(i)
        if len(run) >= 3:
            a, b, c = run[-3], run[-2], run[-1]
            if len(run) % 2 == 0:
                a, b = b, a
            if a != b and b != c and a != c and max(a, b, c) < n:
                tris.append((a, b, c))
    return tris


def winding(g):
    """-> (triangles whose draw winding agrees with their file normals (cross(B-A, C-A) . (nA + nB + nC) > 0), against, edge-on)"""
    import numpy as np
    P, N, T = g['P'], g['N'], g['T']
    if not len(T):
        return 0, 0, 0
    cr = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    d = (cr * (N[T[:, 0]] + N[T[:, 1]] + N[T[:, 2]])).sum(1)
    return int((d > 0).sum()), int((d < 0).sum()), int((d == 0).sum())


def skin_summary(body, rec, n, pal, nodes, s1, s2):
    """the S1 skin pairs -> [(node name, share of all weight)] largest first. Pairs: the record's count (+0x5C) for a model with nodes, else the S1 stride / 8
    (src\\assets\\vertex_decode.h GamePairCount); a pair = LE u32 palette slot (255 = unused) + BE f32 weight, weight 1 when there is one pair; the palette holds 1-based
    node numbers (src\\assets\\jboy.h LoadJboy). None when the stream cannot be read that way."""
    import numpy as np
    if not n or s2 <= s1:
        return None
    st1 = (s2 - s1) // n
    pairs = st1 // 8 if not nodes else be32(body, rec + 0x5C)
    if pairs < 1 or pairs > 4 or 8 * pairs > st1:
        return None
    raw = np.frombuffer(body, np.uint8, count=st1 * n, offset=s1).reshape(n, st1)
    tally, tot = {}, 0.0
    for p in range(pairs):
        slot = raw[:, 8 * p:8 * p + 4].copy().view('<u4').ravel()
        w = np.ones(n) if pairs == 1 else raw[:, 8 * p + 4:8 * p + 8].copy().view('>f4').ravel().astype(np.float64)
        for s in np.unique(slot):
            if s == 255 or s >= len(pal):
                continue
            ws = float(w[(slot == s) & (w > 0)].sum())
            if ws <= 0:
                continue
            nd = pal[s]
            name = nodes[nd - 1] if 1 <= nd <= len(nodes) else '#%d' % nd
            tally[name] = tally.get(name, 0.0) + ws
            tot += ws
    if tot <= 0:
        return []
    return sorted(((k, v / tot) for k, v in tally.items()), key=lambda x: -x[1])


def group_types(body, rec):
    """the index groups' primitive words (jboy.h: LE32 type, 6 = triangle strip); a word read either way round"""
    ib = be32(body, rec + 0x9C)
    ng = (be32(body, ib + 8) - ib) // 12
    out = set()
    for g in range(max(0, min(ng, 64))):
        w = struct.unpack_from('<I', body, ib + 12 * g)[0]
        out.add(w if w < 0x10000 else struct.unpack_from('>I', body, ib + 12 * g)[0])
    return out


def read_model(dec, h):
    """one JBOY -> dict(nnode, nodes, meshes [dict], note). Geometry only for the standard layout with tiling streams."""
    import numpy as np
    import arena_files
    body = dec[8:8 + be32(dec, 4)]
    nmesh, mtab, nnode, ntab = (be32(body, o) for o in (0x10, 0x14, 0x18, 0x20))
    nodes = [cstr(body[ntab + 80 * i:ntab + 80 * i + 16]) for i in range(min(nnode, 4096))]
    pm = h.parse_model(dec)
    out = dict(nnode=nnode, nodes=nodes, meshes=[], note='')
    geo = {}
    if pm['shifted'] or pm['bad']:
        out['note'] = 'shifted layout (record 0xB4): no geometry read' if pm['shifted'] else '%d record(s) read as neither layout: no geometry read' % pm['bad']
    else:
        try:
            geo = {m.index: m for m in arena_files.parse_jboy(0, dec)}
        except Exception as e:      # noqa: BLE001
            out['note'] = 'the stream reader failed (%s): no geometry read' % str(e)[:80]
    stride = 0xB4 if pm['shifted'] else 0xB8
    for mi, verts, eff, params, samp, cull, tech, pal0 in pm['mats']:
        rec = mtab + mi * stride
        npal = be32(body, rec + 0x08)
        pal = [be32(body, rec + 0x0C + 4 * k) for k in range(min(npal, 20))]
        # the palette holds 1-based node numbers (jboy.h LoadJboy: "palette values are 1-based node numbers"; 0 = no node)
        d = dict(mesh=mi, verts=verts, effect=eff, samplers=samp, cull=cull, palette=pal, palette_nodes=[nodes[i - 1] if 1 <= i <= len(nodes) else '#%d' % i for i in pal], geo=None, note='')
        m = geo.get(mi)
        if m is None or m.positions is None:
            d['note'] = 'no geometry (%s)' % ('streams do not tile' if m is not None else out['note'] or 'not read')
        else:
            types = group_types(body, rec)
            tris = strip_tris(m.indices, m.n) if types <= {6} else []
            P = m.positions.astype(np.float64)
            d['geo'] = dict(P=P, N=m.normal.astype(np.float64), UV=m.uv1.astype(np.float64), T=np.array(tris, np.int64).reshape(-1, 3))
            if not types <= {6}:
                d['note'] = 'index groups of primitive type %s (not strips): no triangles built' % sorted(types)
            d['skin'] = skin_summary(body, rec, m.n, pal, nodes, be32(body, rec + 0x6C), be32(body, rec + 0x70))
            d['colour_min'] = [int(x) for x in m.colour.min(axis=0)]
            d['colour_max'] = [int(x) for x in m.colour.max(axis=0)]
            d['winding'] = winding(d['geo'])
        out['meshes'].append(d)
    return out


# ------------------------------------------------------------------------------------------------------------------------------- the answers

def bounds(g):
    P, UV = g['P'], g['UV']
    lo, hi = P.min(axis=0), P.max(axis=0)
    return dict(pos_min=[float(x) for x in lo], pos_max=[float(x) for x in hi], centre=[float(x) for x in (lo + hi) / 2],
                uv_min=[float(x) for x in UV.min(axis=0)], uv_max=[float(x) for x in UV.max(axis=0)], tris=int(len(g['T'])))


GRID_SUB = 4            # --uv-grid: sample points per cell side


def uv_grid(g, n):
    """-> (rows of n characters, v = 0 first, and the number of vertices outside 0..1). Each cell is sampled at GRID_SUB x GRID_SUB points: '#' = more than half of them inside a
    UV triangle, '+' = some, '.' = none (a triangle edge on a cell border marks nothing beyond it)"""
    import numpy as np
    UV, T = g['UV'], g['T']
    m = n * GRID_SUB
    c = (np.arange(m) + 0.5) / m
    cu, cv = np.meshgrid(c, c)          # row = v
    x, y = cu.reshape(-1, 1), cv.reshape(-1, 1)
    cov = np.zeros(m * m, bool)
    if len(T):
        A, B, C = UV[T[:, 0]], UV[T[:, 1]], UV[T[:, 2]]
        d = (B[:, 1] - C[:, 1]) * (A[:, 0] - C[:, 0]) + (C[:, 0] - B[:, 0]) * (A[:, 1] - C[:, 1])
        ok = np.abs(d) > 1e-12
        A, B, C, d = A[ok], B[ok], C[ok], d[ok]
        step = max(1, 4_000_000 // (m * m))
        for k in range(0, len(A), step):
            a, b, cc, dd = A[k:k + step], B[k:k + step], C[k:k + step], d[k:k + step]
            l1 = ((b[:, 1] - cc[:, 1]) * (x - cc[:, 0]) + (cc[:, 0] - b[:, 0]) * (y - cc[:, 1])) / dd
            l2 = ((cc[:, 1] - a[:, 1]) * (x - cc[:, 0]) + (a[:, 0] - cc[:, 0]) * (y - cc[:, 1])) / dd
            cov |= ((l1 >= 0) & (l2 >= 0) & (1 - l1 - l2 >= 0)).any(axis=1)
    share = cov.reshape(n, GRID_SUB, n, GRID_SUB).mean(axis=(1, 3))
    rows = [''.join('#' if share[r, k] > 0.5 else '+' if share[r, k] > 0 else '.' for k in range(n)) for r in range(n)]
    inr = (UV[:, 0] >= 0) & (UV[:, 0] <= 1) & (UV[:, 1] >= 0) & (UV[:, 1] <= 1)
    return rows, int((~inr).sum())


def mean_normal(g):
    import numpy as np
    m = g['N'].mean(axis=0)
    ln = float(np.linalg.norm(m))
    return (m / ln if ln > 1e-9 else None), ln


def line_offsets(S, nrm, P, T):
    """S (k, 3) points, nrm (3,) -> per point the signed s of the nearest cut of the line S + s * nrm with the triangles (P, T); nan = no cut"""
    import numpy as np
    best = np.full(len(S), np.nan)
    if not len(T):
        return best
    A = P[T[:, 0]]
    e1, e2 = P[T[:, 1]] - A, P[T[:, 2]] - A
    pv = np.cross(np.broadcast_to(nrm, e2.shape), e2)
    det = (e1 * pv).sum(1)
    ok = np.abs(det) > 1e-12
    A, e1, e2, pv, inv = A[ok], e1[ok], e2[ok], pv[ok], 1.0 / det[ok]
    if not len(A):
        return best
    eps = 1e-6
    step = max(1, 2_000_000 // max(1, len(A)))
    for k in range(0, len(S), step):
        tv = S[k:k + step, None, :] - A[None]
        u = (tv * pv[None]).sum(2) * inv
        qv = np.cross(tv, e1[None])
        v = (qv * nrm).sum(2) * inv
        s = (qv * e2[None]).sum(2) * inv
        s = np.where((u >= -eps) & (v >= -eps) & (u + v <= 1 + eps), s, np.inf)
        j = np.argmin(np.abs(s), axis=1)
        sv = s[np.arange(len(s)), j]
        best[k:k + step] = np.where(np.isfinite(sv), sv, np.nan)
    return best


def against_meshes(data, e, spec, h, md):
    """--against ENTRY:MESH -> ([that mesh, labelled 'entry E mesh M'], error text). ENTRY is an entry path of the same PACH (HELDPLATE: entry 4's plate quad
    against entry 0's metal); the mesh being measured itself is never its own reference"""
    m = re.match(r'^([\d/]+):(\d+)$', spec)
    if not m:
        return None, '--against wants ENTRY:MESH (an entry path of the same PACH and a mesh index), not %r' % spec
    ep, mi = m.group(1), int(m.group(2))
    try:
        om = md if ep == e['epath'] else read_model(entry_bytes(data, e['off'], ep), h)
    except Exception as ex:      # noqa: BLE001
        return None, '--against %s: cannot read entry %s of PACH %d (%s)' % (spec, ep, e['pidx'], str(ex)[:120])
    hit = [x for x in om['meshes'] if x['mesh'] == mi]
    if not hit or hit[0]['geo'] is None:
        return None, '--against %s: entry %s of PACH %d has no mesh %d with geometry' % (spec, ep, e['pidx'], mi)
    return [dict(hit[0], label='entry %s mesh %d' % (ep, mi))], ''


def depth(meshes, d, label=False):
    """mesh d against every other mesh of its model (or the --against mesh) -> [dict(other, median, min, max, hits, samples)] nearest first, and the normal"""
    import numpy as np
    g = d['geo']
    nrm, ln = mean_normal(g)
    if nrm is None or not len(g['T']):
        return dict(normal=None, spread=ln, rows=[], note='no mean normal / no triangles')
    cen = g['P'][g['T']].mean(axis=1)
    if len(cen) > SAMPLES:
        cen = cen[np.linspace(0, len(cen) - 1, SAMPLES).astype(int)]
    rows = []
    for o in meshes:
        if o is d or o['geo'] is d['geo'] or o['geo'] is None or not len(o['geo']['T']):
            continue
        s = line_offsets(cen, nrm, o['geo']['P'], o['geo']['T'])
        hit = s[~np.isnan(s)]
        if len(hit):
            off = -hit          # + = this mesh is in front of the other, along its own normal
            rows.append(dict(other=o['label'] if label else 'mesh %d' % o['mesh'], median=float(np.median(off)), min=float(off.min()), max=float(off.max()), hits=int(len(hit)),
                             samples=int(len(cen))))
    rows.sort(key=lambda x: abs(x['median']))
    return dict(normal=[float(x) for x in nrm], spread=ln, rows=rows, note='curved (|mean normal| %.2f)' % ln if ln < CURVED else '')


def diffuse_alpha(con, pach_id, name):
    if not name:
        return None
    r = con.execute('SELECT texture.fmt AS fmt, texture.w AS w, texture.h AS h, texture.a_max AS a_max, texture.a_zero AS a_zero FROM texture JOIN entry ON texture.entry_id = entry.id '
                    'WHERE entry.pach_id = ? AND texture.name_lc = ? LIMIT 1', (pach_id, name.lower())).fetchone()
    return dict(r) if r else None


def diffuse_of(samp):
    for k in ('g_mDiffusePrm', 'sampDiffusePrm'):
        if samp.get(k):
            return samp[k]
    return ''


def haystack(d):
    return ' '.join([d['effect']] + ['%s %s' % kv for kv in d['samplers'].items()] + d['palette_nodes'])


def cmd_mesh(con, args, a, h):
    import pac
    rows, err = targets(con, args, h)
    if err:
        return {'error': err}
    rx = re.compile(a.match, re.I) if a.match else None
    files = {}
    models, total = [], 0
    for e in rows:
        path = pac_file(h, e['pac'])
        mdl = dict(pac=e['pac'], pach=e['pidx'], vpath=e['vpath'], entry=e['epath'], slot_flags=None, meshes=[], note='')
        if e['depth'] == 0:
            fl = con.execute('SELECT tokens FROM flags WHERE pac_id = ? AND slot = ?', (e['pac_id'], e['eid'])).fetchone()
            mdl['slot_flags'] = fl['tokens'] if fl else None
        try:
            if path not in files:
                files[path] = pac.load(path)
            md = read_model(entry_bytes(files[path], e['off'], e['epath']), h)
        except Exception as ex:      # noqa: BLE001
            mdl['note'] = 'cannot read %s: %s' % (path, str(ex)[:160])
            models.append(mdl)
            continue
        if a.against:
            against, err = against_meshes(files[path], e, a.against, h, md)
            if err:
                return {'error': err}
        mdl['nnode'], mdl['nmesh'] = md['nnode'], len(md['meshes'])
        mdl['note'] = md['note']
        for d in md['meshes']:
            if a.mesh is not None and d['mesh'] != a.mesh:
                continue
            if rx and not rx.search(haystack(d)):
                continue
            total += 1
            row = {k: d[k] for k in ('mesh', 'verts', 'effect', 'samplers', 'cull', 'palette', 'palette_nodes', 'note', 'skin', 'colour_min', 'colour_max', 'winding') if k in d}
            row['diffuse_alpha'] = diffuse_alpha(con, e['pach_id'], diffuse_of(d['samplers']))
            if d['geo'] is not None:
                row.update(bounds(d['geo']))
                if a.uv_grid:
                    row['uv_grid'], row['uv_outside'] = uv_grid(d['geo'], a.uv_grid)
                if a.against:
                    row['depth'] = depth(against, d, label=True)
                elif a.depth:
                    row['depth'] = depth(md['meshes'], d)
            mdl['meshes'].append(row)
        models.append(mdl)
    return dict(args=args, models=models, total=total)


# ------------------------------------------------------------------------------------------------------------------------------- printing

def f3(v):
    return '(%s)' % ' '.join('%.3f' % x for x in v)


def f3i(v):
    return '(%s)' % ' '.join('%d' % x for x in v)


def flags_text(mdl, m):
    out = []
    if mdl['slot_flags'] is not None:
        out.append('slot text "%s"' % (mdl['slot_flags'] or '-'))
    out.append('%s (cull 0x%X)' % ('one-sided' if m['cull'] & 2 else 'two-sided', m['cull']))
    t = m['diffuse_alpha']
    if t:
        out.append('diffuse %s %dx%d %s' % (t['fmt'], t['w'], t['h'], 'alpha max %d, %.0f %% zero' % (t['a_max'], 100 * t['a_zero']) if t['a_max'] is not None else 'no alpha'))
    return '; '.join(out)


def call_text(a):
    opts = []
    if a.mesh is not None:
        opts.append('--mesh %d' % a.mesh)
    if a.match:
        opts.append('--match %s' % a.match)
    if a.uv_grid:
        opts.append('--uv-grid %d' % a.uv_grid)
    if a.depth:
        opts.append('--depth')
    if a.against:
        opts.append('--against %s' % a.against)
    return 'q asset mesh %s%s --all' % (' '.join(a.args), ''.join(' ' + o for o in opts))


def print_mesh(r, a, header):
    if 'error' in r:
        print('asset mesh: ' + r['error'])
        return
    print('asset mesh %s: %d mesh(es) in %d model(s)  %s' % (' '.join(r['args']), r['total'], len(r['models']), header))
    cut = None if a.all else a.limit
    shown = 0
    for mdl in r['models']:
        if cut is not None and shown >= cut:
            break
        head = '  %s PACH %d%s entry %s' % (mdl['pac'], mdl['pach'], ' ' + mdl['vpath'] if mdl['vpath'] else '', mdl['entry'])
        if 'nnode' not in mdl:
            print(head + ': ' + mdl['note'])
            continue
        print('%s: %d nodes, %d meshes%s' % (head, mdl['nnode'], mdl['nmesh'], '  NOTE ' + mdl['note'] if mdl['note'] else ''))
        for m in mdl['meshes']:
            if cut is not None and shown >= cut:
                break
            shown += 1
            pal = '%d: %s' % (len(m['palette']), ' '.join(m['palette_nodes'])) if m['palette'] else '0'
            print('    mesh %d  %s  %d verts%s  palette %s' % (m['mesh'], m['effect'], m['verts'], ', %d tris' % m['tris'] if 'tris' in m else '', pal))
            print('      samplers: %s' % ('; '.join('%s -> %s' % (k, v or '(none)') for k, v in m['samplers'].items()) or '-'))
            if 'pos_min' in m:
                print('      uv u %.3f..%.3f v %.3f..%.3f   pos min %s max %s centre %s' % (m['uv_min'][0], m['uv_max'][0], m['uv_min'][1], m['uv_max'][1], f3(m['pos_min']), f3(m['pos_max']), f3(m['centre'])))
            print('      flags: %s%s' % (flags_text(mdl, m), '  NOTE ' + m['note'] if m['note'] else ''))
            if 'winding' in m:
                sk = m.get('skin')
                skt = 'unread' if sk is None else ', '.join('%.0f %% %s' % (100 * s, k) for k, s in sk[:3]) + (' (+%d nodes)' % (len(sk) - 3) if len(sk) > 3 else '') if sk else 'no weight'
                w = m['winding']
                print('      skin %s; vertex colour (bytes 24-27) min %s max %s; winding vs file normals: %d agree, %d against%s' % (
                    skt, f3i(m['colour_min']), f3i(m['colour_max']), w[0], w[1], ', %d edge-on' % w[2] if w[2] else ''))
            if 'uv_grid' in m:
                n = len(m['uv_grid'])
                print('      uv grid %dx%d over 0..1 (# = over half the cell under a triangle, + = some of it; row 0 = v 0)%s' % (n, n, ', %d vertices outside 0..1' % m['uv_outside'] if m['uv_outside'] else ''))
                for k, row in enumerate(m['uv_grid']):
                    print('        v %.3f |%s|' % (k / n, row))
            if 'depth' in m:
                dp = m['depth']
                if dp['normal'] is None:
                    print('      depth: %s' % dp['note'])
                else:
                    nr = dp['rows']
                    print('      depth along its normal %s%s: %s' % (f3(dp['normal']), ' [%s]' % dp['note'] if dp['note'] else '',
                                                               '; '.join('%+.4f vs %s (median of %d/%d, %+.4f..%+.4f)' % (x['median'], x['other'], x['hits'], x['samples'], x['min'], x['max']) for x in nr[:NEAREST]) or 'no other mesh under it'))
                    if len(nr) > NEAREST:
                        print('        (%d more meshes under it: --json)' % (len(nr) - NEAREST))
    if cut is not None and r['total'] > shown:
        print('  showing %d of %d meshes; all: %s' % (shown, r['total'], call_text(a)))


# ------------------------------------------------------------------------------------------------------------------------------- q asset census --samples (HELDPLATE)

def pach_range(spec):
    m = re.match(r'^(\d+)(?:(?:\.\.|-)(\d+))?$', spec or '')
    if not m:
        return None
    lo = int(m.group(1))
    return lo, int(m.group(2)) if m.group(2) else lo


def cmd_census(con, a, h):
    """`q asset census --samples TEX [--pac P] [--pach A..B]`: every mesh whose sampler names TEX (exact, case-insensitive), from the index's material rows (no file read),
    grouped per PACH and tallied by the SET of entries that carry it (HELDPLATE: 55 belts carry the plate only in entry 4, PACH 459 in entry 0 too)"""
    import json
    if not a.samples:
        return {'error': 'census: give --samples TEXTURE (e.g. q asset census --samples nameplate --pac evtobj --pach 349..502)'}
    want = a.samples.lower()
    sql = ('SELECT pacs.path AS pac, pach.idx AS pidx, pach.vpath AS vpath, entry.path AS epath, material.mesh AS mesh, material.effect AS effect, material.samplers AS samplers '
           'FROM material JOIN entry ON material.entry_id = entry.id JOIN pach ON entry.pach_id = pach.id JOIN pacs ON pach.pac_id = pacs.id WHERE lower(material.samplers) LIKE ?')
    args = ['%"' + want + '"%']
    if a.pac:
        ids = [p['id'] for f in a.pac for p in h.pac_rows(con, f)]
        if not ids:
            return {'error': 'no pac matches %s' % a.pac}
        sql += ' AND pacs.id IN (%s)' % ','.join('?' * len(ids))
        args += ids
    if a.pach:
        pr = pach_range(a.pach)
        if not pr:
            return {'error': '--pach wants A..B or N, not %r' % a.pach}
        sql += ' AND pach.idx BETWEEN ? AND ?'
        args += list(pr)
    pachs = {}
    for r in con.execute(sql + ' ORDER BY pacs.path, pach.idx, entry.id, material.mesh', args):
        slots = [k for k, v in json.loads(r['samplers']).items() if (v or '').lower() == want]
        if not slots:
            continue
        p = pachs.setdefault((r['pac'], r['pidx']), dict(pac=r['pac'], pach=r['pidx'], vpath=r['vpath'], meshes=[]))
        p['meshes'].append(dict(entry=r['epath'], mesh=r['mesh'], effect=r['effect'], slots=slots))
    rows = list(pachs.values())
    tally = {}
    for p in rows:
        key = ' + '.join(sorted({m['entry'] for m in p['meshes']}, key=lambda s: [int(x) for x in s.split('/') if x.isdigit()]))
        p['entries'] = key
        tally.setdefault(key, []).append(p['pach'])
    sets = [dict(entries=k, pachs=len(v), first=v[:12]) for k, v in sorted(tally.items(), key=lambda kv: -len(kv[1]))]
    return dict(samples=a.samples, pac=a.pac, pach=a.pach, total_pachs=len(rows), total_meshes=sum(len(p['meshes']) for p in rows), sets=sets, rows=rows)


def print_census(r, a, header):
    if 'error' in r:
        print('asset census: ' + r['error'])
        return
    scope = ''.join(' --pac %s' % p for p in r['pac']) + (' --pach %s' % r['pach'] if r['pach'] else '')
    print('asset census --samples %s%s: %d mesh(es) in %d PACH(s)  %s' % (r['samples'], scope, r['total_meshes'], r['total_pachs'], header))
    print('  by the entries that carry it:')
    for s in r['sets']:
        print('    entries %-10s %4d PACH(s)  e.g. %s%s' % (s['entries'], s['pachs'], ' '.join(str(x) for x in s['first']), ' ...' if s['pachs'] > len(s['first']) else ''))
    cut = None if a.all else a.limit
    rows = r['rows'] if cut is None else r['rows'][:cut]
    for p in rows:
        print('  %s PACH %d%s: %s' % (p['pac'], p['pach'], ' ' + p['vpath'] if p['vpath'] else '', '; '.join('entry %s mesh %d %s (%s)' % (m['entry'], m['mesh'], m['effect'], ', '.join(m['slots'])) for m in p['meshes'])))
    if len(rows) < len(r['rows']):
        print('  showing %d of %d PACHs; all: q asset census --samples %s%s --all' % (len(rows), len(r['rows']), r['samples'], scope))
