"""qasset_mesh_selftest (S112 QMESH): proves `q asset mesh` on a FIXTURE game folder in a TEMP dir (0 game runs, nothing from the real game), with PLANTED twins; then,
when the player's files and the real index exist, the two real checks of the lane (NAMEPLATE's belt model, BARRLOGO's corner signs).

Fixture: pac\\bg\\bg91.pac, one PACH: slot 5 = a model of two quads (mesh 0: 2 x 2 at z 0, UV 0..0.5; mesh 1 `yProp_Plate`: 1 x 1 at z 0.05, normals +z, UV 0.5..1,
palette bone1 bone2); slot 6 = its PLANTED TWIN (mesh 1 moved 10 units along x: nothing under it); key 951 = a key-slot model (yBG_Key, sampDiffusePrm -> keytex);
50001 = the slot text (5 `s z`, 951 `a`); 400 = the texture directory (plate DXT5 with alpha 0 / 255). pac\\evt\\evtobj.pac: SOBJ 2036 = the same two-quad model.
Run:  py -I tools/q/qasset_mesh_selftest.py
"""
import os
import shutil
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qasset_selftest as F     # noqa: E402  the fixture builders (texdir / dds / pach / epac) and run / check
from qasset_selftest import check, run, jout, Fail     # noqa: E402


def be(v):
    return struct.pack('>I', v)


def geo_jboy(meshes, nodes, texs):
    """a JBOY with geometry: meshes = [dict(effect, P, N, UV, strip, palette, samplers {name: texture index}, cull)]; jboy.h layout, streams S0..S2 tiling, no S3"""
    mtab = 0x40
    ntab = mtab + 0xB8 * len(meshes)
    ttab = ntab + 80 * len(nodes)
    cur = ttab + 16 * len(texs)
    body = bytearray(cur)
    tail = bytearray()

    def put(b):
        nonlocal tail
        off = cur + len(tail)
        tail += b
        tail += bytes((-len(tail)) % 4)
        return off
    for i, n in enumerate(nodes):
        body[ntab + 80 * i:ntab + 80 * i + 16] = F.name16(n)
    for i, t in enumerate(texs):
        body[ttab + 16 * i:ttab + 16 * i + 16] = F.name16(t)
    recs = []
    for m in meshes:
        n = len(m['P'])
        s0 = put(bytes(4) + b''.join(struct.pack('>3f3f', *p, *nn) + bytes([255, 255, 255, 255]) for p, nn in zip(m['P'], m['N'])))
        s1 = put(b''.join(struct.pack('<I', 0) + struct.pack('>f', 1.0) for _ in range(n)))
        s2 = put(b''.join(struct.pack('>2f', *uv) for uv in m['UV']))
        ib = cur + len(tail)
        idx = b''.join(struct.pack('>H', i) for i in m['strip'])
        put(struct.pack('<I', 6) + be(len(m['strip'])) + be(ib + 12) + idx)
        pnames = list(m['samplers'].items())
        prec = put(b''.join(F.name16(k) + be(0x000F0000 | 4) + be(v) for k, v in pnames))
        plist = put(b''.join(be(prec + 24 * i) for i in range(len(pnames))))
        recs.append((n, s0, s1, s2, ib, plist, len(pnames)))
    body += tail
    body[0x10:0x14] = be(len(meshes))
    body[0x14:0x18] = be(mtab)
    body[0x18:0x1C] = be(len(nodes))
    body[0x1C:0x20] = be(len(texs))
    body[0x20:0x24] = be(ntab)
    body[0x24:0x28] = be(ttab)
    for mi, (m, (n, s0, s1, s2, ib, plist, npar)) in enumerate(zip(meshes, recs)):
        rec = mtab + 0xB8 * mi
        body[rec:rec + 4] = be(n)
        body[rec + 0x08:rec + 0x0C] = be(len(m['palette']))
        for k, p in enumerate(m['palette']):
            body[rec + 0x0C + 4 * k:rec + 0x10 + 4 * k] = be(p)
        body[rec + 0x5C:rec + 0x60] = be(1)        # the skin-pair count (one rigid pair per vertex)
        body[rec + 0x68:rec + 0x6C] = be(s0)
        body[rec + 0x6C:rec + 0x70] = be(s1)
        body[rec + 0x70:rec + 0x74] = be(s2)
        body[rec + 0x74:rec + 0x78] = be(ib)       # S3 = 0 bytes (an arena mesh)
        body[rec + 0x7C:rec + 0x8C] = F.name16(m['effect'])
        body[rec + 0x8C:rec + 0x90] = be(m.get('cull', 0x6))
        body[rec + 0x94:rec + 0x98] = be(npar)
        body[rec + 0x98:rec + 0x9C] = be(plist)
        body[rec + 0x9C:rec + 0xA0] = be(ib)
    return b'JBOY' + be(len(body)) + bytes(body)


def quad(x0, x1, y0, y1, z, u0, u1, v0, v1, nz=1):
    return dict(P=[(x0, y0, z), (x1, y0, z), (x0, y1, z), (x1, y1, z)], N=[(0, 0, nz)] * 4, UV=[(u0, v0), (u1, v0), (u0, v1), (u1, v1)], strip=[0, 1, 2, 3])


def plate_model(dx=0.0, flip=False):
    """palette values are 1-based node numbers (jboy.h): [1] = root, [2, 3] = bone1 bone2. flip = mesh 0's file normals point -z (its winding then disagrees)"""
    m0 = dict(quad(-1, 1, -1, 1, 0.0, 0, 0.5, 0, 0.5, nz=-1 if flip else 1), effect='yProp_Base', palette=[1], samplers={'sampDiffusePrm': 0})
    m1 = dict(quad(-0.5 + dx, 0.5 + dx, -0.5, 0.5, 0.05, 0.5, 1, 0.5, 1), effect='yProp_Plate', palette=[2, 3], samplers={'sampDiffusePrm': 1, 'sampSpecularPrm': 2})
    return geo_jboy([m0, m1], ('root', 'bone1', 'bone2'), ('base', 'plate', 'spec'))


def plate_piece():
    """the entry-4 piece of a belt: one plate quad at z 0.05 (HELDPLATE: entry 4's quad against entry 0's metal)"""
    return geo_jboy([dict(quad(-0.5, 0.5, -0.5, 0.5, 0.05, 0, 1, 0, 1), effect='yProp_Plate', palette=[1], samplers={'sampDiffusePrm': 0})], ('root',), ('plate',))


def write_mesh_fixture(game):
    pac_dir = os.path.join(game, 'extracted', 'pac')
    for d in ('bg', 'evt'):
        os.makedirs(os.path.join(pac_dir, d), exist_ok=True)
    key = geo_jboy([dict(quad(0, 4, 0, 1, 2.0, 0, 1, 0, 0.25), effect='yBG_Key', palette=[], samplers={'sampDiffusePrm': 0})], ('root',), ('keytex',))
    a = F.dxt5_block(0, 255, 0) * 2 + F.dxt5_block(255, 0, 0) * 2
    tex = F.texdir([('plate', F.dds(b'DXT5', 8, 8, a)), ('base', F.dds(b'DXT1', 4, 4, bytes([0, 0, 1, 0, 0xFF, 0xFF, 0, 0])))])
    bg = F.pach([(5, plate_model()), (6, plate_model(dx=10.0, flip=True)), (951, key), (50001, b'5 s z ; the plate\n6 l(1)\n951 a\n'), (400, tex)])
    with open(os.path.join(pac_dir, 'bg', 'bg91.pac'), 'wb') as f:
        f.write(F.epac([bg], [('STG', '0091')]))
    with open(os.path.join(pac_dir, 'evt', 'evtobj.pac'), 'wb') as f:
        f.write(F.epac([F.pach([(0, plate_model()), (4, plate_piece()), (10, tex)]), F.pach([(0, key), (4, plate_piece())]), F.pach([(0, key)])],
                       [('SOBJ', '2036'), ('SOBJ', '2037'), ('SOBJ', '2038')]))


def meshes(j):
    return {(m['entry'], x['mesh']): x for m in j['models'] for x in m['meshes']}


def main():
    tmp = tempfile.mkdtemp(prefix='qasset_mesh_st_')
    try:
        game = os.path.join(tmp, 'game_data')
        env = {'WWE_QASSET_GAME': game, 'WWE_QASSET_DB': os.path.join(tmp, 'asset.db'), 'WWE_QASSET_BUDGET': '120', 'WWE_QASSET_MODS': 'none'}
        write_mesh_fixture(game)
        rc, out = run(['mesh', 'bg91', '0', '5', '--json'], env)
        check(rc == 0, 'mesh bg91 0 5 runs', out)
        check('palette 1: root' in run(['mesh', 'bg91', '0', '5', '--mesh', '0'], env)[1], 'the palette is 1-based: value 1 = node 0 (root)')
        ms = meshes(jout(out))
        m0, m1 = ms.get(('5', 0)), ms.get(('5', 1))
        check(m0 and m1 and m0['verts'] == 4 and m1['verts'] == 4 and m0['tris'] == 2 and m1['effect'] == 'yProp_Plate', 'two meshes of 4 vertices, 2 triangles each; mesh 1 = yProp_Plate', out)
        check(m1['samplers'] == {'sampDiffusePrm': 'plate', 'sampSpecularPrm': 'spec'} and m1['palette_nodes'] == ['bone1', 'bone2'], 'mesh 1: every sampler -> texture, palette bone1 bone2', out)
        near = lambda u, v: all(abs(p - q) < 1e-6 for p, q in zip(u, v)) and len(u) == len(v)      # noqa: E731  (the file holds float32)
        check(m1['uv_min'] == [0.5, 0.5] and m1['uv_max'] == [1.0, 1.0] and near(m1['pos_min'], [-0.5, -0.5, 0.05]) and near(m1['pos_max'], [0.5, 0.5, 0.05]) and near(m1['centre'], [0, 0, 0.05]),
              'mesh 1: UV 0.5..1, position bounds (-0.5 -0.5 0.05)..(0.5 0.5 0.05), centre (0 0 0.05)', out)
        check(m1['diffuse_alpha'] and m1['diffuse_alpha']['fmt'] == 'DXT5' and m1['diffuse_alpha']['a_max'] == 255, 'mesh 1: the diffuse texture plate from the index (DXT5, alpha max 255)', out)
        check(m1['skin'] == [['bone1', 1.0]] and m1['colour_min'] == [255] * 4 and m1['colour_max'] == [255] * 4 and m1['winding'] == [2, 0, 0],
              'mesh 1: skin 100 % bone1 (one pair, slot 0 -> palette value 2), vertex colour 255 x4, both strip triangles wound with their normals', out)
        rc, out = run(['mesh', 'bg91', '0', '6', '--mesh', '0', '--json'], env)
        check(meshes(jout(out))[('6', 0)]['winding'] == [0, 2, 0], 'PLANTED TWIN: slot 6 mesh 0 (file normals -z, same strip) is wound AGAINST its normals: 0 agree, 2 against', out)
        rc, out = run(['mesh', 'slot', '91', '5', '--depth', '--json'], env)
        ms = meshes(jout(out))
        d1, d0 = ms[('5', 1)]['depth'], ms[('5', 0)]['depth']
        check(d1['rows'] and d1['rows'][0]['other'] == 'mesh 0' and abs(d1['rows'][0]['median'] - 0.05) < 1e-5 and d1['rows'][0]['hits'] == d1['rows'][0]['samples'],
              '--depth: the plate (mesh 1) sits +0.05 in FRONT of mesh 0 along its own normal, every sample over it', out)
        check(d0['rows'] and abs(d0['rows'][0]['median'] + 0.05) < 1e-5, '--depth: mesh 0 is -0.05 against mesh 1 (behind it)', out)
        check('s z' in jout(out)['models'][0]['slot_flags'], 'the slot form shows the slot text (5 = s z)', out)
        rc, out = run(['mesh', 'slot', '91', '6', '--depth', '--json'], env)
        d1 = meshes(jout(out))[('6', 1)]['depth']
        check(d1['rows'] == [] and d1['normal'] == [0.0, 0.0, 1.0], 'PLANTED TWIN: slot 6 (the plate moved 10 along x) has NO mesh under it: no invented depth', out)
        rc, out = run(['mesh', 'slot', '91', '5', '--depth'], env)
        check('+0.0500 vs mesh 0' in out and 'slot text "s z"' in out and 'palette 2: bone1 bone2' in out and 'skin 100 % bone1' in out and '2 agree, 0 against' in out,
              'the text form: +0.0500 vs mesh 0, the slot text, the palette, the skin, the winding', out)
        rc, out = run(['mesh', 'id', 'evtobj', '2036', '4', '--against', '0:0', '--json'], env)
        dp = meshes(jout(out))[('4', 0)]['depth']['rows']
        check(len(dp) == 1 and dp[0]['other'] == 'entry 0 mesh 0' and abs(dp[0]['median'] - 0.05) < 1e-5, '--against 0:0: entry 4\'s plate quad is +0.05 in front of entry 0 mesh 0 (across entries)', out)
        rc, out = run(['mesh', 'id', 'evtobj', '2036', '4', '--against', '0:7'], env)
        check('has no mesh 7' in out, 'PLANTED MISS: --against a mesh that does not exist is said so', out)
        rc, out = run(['census', '--samples', 'plate', '--pac', 'evtobj', '--json'], env)
        j = jout(out)
        sets = {s['entries']: s['pachs'] for s in j['sets']}
        check(j['total_pachs'] == 2 and sets == {'0 + 4': 1, '4': 1} and j['rows'][0]['meshes'][0] == dict(entry='0', mesh=1, effect='yProp_Plate', slots=['sampDiffusePrm']),
              'census --samples plate: PACH 0 carries it in entries 0 + 4 (entry 0 mesh 1), PACH 1 in entry 4 only; PACH 2 (no plate) is not counted', out)
        rc, out = run(['census', '--samples', 'plate', '--pac', 'evtobj', '--pach', '1..2', '--json'], env)
        check(jout(out)['total_pachs'] == 1, 'census --pach 1..2: only PACH 1', out)
        rc, out = run(['census', '--samples', 'keyte', '--json'], env)
        check(jout(out)['total_pachs'] == 0, 'PLANTED MISS: census matches the whole texture name (keyte is not keytex)', out)
        rc, out = run(['census', '--samples', 'plate', '--limit', '1'], env)
        check('showing 1 of 3 PACHs; all: q asset census --samples plate --all' in out, 'census: a cut list says the exact call for the rest (bg91 PACH 0 + evtobj 0 / 1)', out)
        rc, out = run(['mesh', 'slot', '91', '951', '--json'], env)
        j = jout(out)
        k = meshes(j).get(('951', 0))
        check(k and k['effect'] == 'yBG_Key' and k['samplers'] == {'sampDiffusePrm': 'keytex'} and j['models'][0]['slot_flags'] == 'a' and k['uv_max'] == [1.0, 0.25],
              'key slot 951: yBG_Key, sampDiffusePrm -> keytex, slot text a, UV v to 0.25', out)
        rc, out = run(['mesh', 'slot', '91', '5', '--uv-grid', '4', '--json'], env)
        ms = meshes(jout(out))
        check(ms[('5', 0)]['uv_grid'] == ['##..', '##..', '....', '....'] and ms[('5', 1)]['uv_grid'] == ['....', '....', '..##', '..##'],
              '--uv-grid 4: mesh 0 covers the top-left quarter, mesh 1 the bottom-right (v = 0 the top row)', out)
        rc, out = run(['mesh', 'slot', '91', '5-6', '951', '--match','keytex', '--json'], env)
        check(jout(out)['total'] == 1 and list(meshes(jout(out))) == [('951', 0)], '--match keytex over slots 5-6 951: only the key slot mesh', out)
        rc, out = run(['mesh', 'slot', '91', '5-6', '--match','bone2', '--json'], env)
        check(sorted(meshes(jout(out))) == [('5', 1), ('6', 1)], '--match bone2 (a palette node): the two plate meshes, not mesh 0 (PLANTED: palette root only)', out)
        rc, out = run(['mesh', 'slot', '91', '5-6', '--limit', '1'], env)
        check('4 mesh(es) in 2 model(s)' in out and 'showing 1 of 4 meshes; all: q asset mesh slot 91 5-6 --all' in out, 'a cut list says its total and the exact call for the rest', out)
        rc, out = run(['mesh', 'id', 'evtobj', '2036', '--mesh', '1', '--json'], env)
        check(list(meshes(jout(out))) == [('0', 1)] and jout(out)['models'][0]['pach'] == 0, 'the event prop id form: evtobj 2036 -> PACH 0 entry 0, --mesh 1', out)
        rc, out = run(['mesh', 'slot', '91', '7'], env)
        check('no model at slot(s) 7' in out, 'PLANTED MISS: a slot with no model is said so', out)
        rc, out = run(['mesh', 'bg91'], env)
        check('give a PACH too' in out, 'a pac without a PACH is refused (no unbounded dump)', out)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    real_checks()
    print('ALL PASS')
    return 0


def real_checks():
    """the lane's two real checks (read-only; the player's files + the shared index): NAMEPLATE (evtobj PACH 459 = /BOBJ/5009) and BARRLOGO (bg55 slots 394-397)"""
    sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'wm30'))
    import pac
    if not os.path.exists(os.path.join(pac.GAME, 'pac', 'evt', 'evtobj.pac')):
        print('SKIP  real checks: no game files')
        return
    rc, out = run(['mesh', 'evtobj', '459', '--depth', '--json'], timeout=600)
    if rc != 0 or '{' not in out:
        print('SKIP  real checks: the real index does not answer (%s)' % out[-200:])
        return
    j = jout(out)
    ms = meshes(j)
    e0 = sorted(k[1] for k in ms if k[0] == '0')
    p5 = ms.get(('0', 5))
    check(e0 == [0, 1, 2, 3, 4, 5] and p5 and p5['samplers'].get('sampDiffusePrm') == 'nameplate' and p5['verts'] == 26
          and all(abs(x) < 1e-3 for x in p5['uv_min']) and all(abs(x - 1) < 1e-3 for x in p5['uv_max']),
          'REAL NAMEPLATE: evtobj PACH 459 entry 0 = meshes 0-5, mesh 5 = nameplate, 26 verts, UV 0..1', out)
    e4 = ms.get(('4', 0))
    check(e4 and e4['samplers'].get('sampDiffusePrm') == 'nameplate' and e4['verts'] == 26, 'REAL NAMEPLATE: entry 4 mesh 0 = the plate piece (nameplate, 26 verts)', out)
    r0 = [x for x in p5['depth']['rows'] if x['other'] == 'mesh 0']
    check(r0 and 0.04 < abs(r0[0]['median']) < 0.06, 'REAL NAMEPLATE: the plate quad is 0.05 from mesh 0 along its normal (measured %+.4f)' % (r0[0]['median'] if r0 else float('nan')), out)
    rc, out = run(['mesh', 'evtobj', '459', '4', '--against', '0:0', '--json'], timeout=600)
    dp = meshes(jout(out))[('4', 0)]['depth']['rows']
    check(dp and dp[0]['other'] == 'entry 0 mesh 0' and 0.04 < abs(dp[0]['median']) < 0.06, 'REAL HELDPLATE: entry 4\'s plate quad is 0.05 from entry 0 mesh 0 (measured %+.4f)' % (dp[0]['median'] if dp else float('nan')), out)
    rc, out = run(['census', '--samples', 'nameplate', '--pac', 'evtobj', '--pach', '349..502', '--json'], timeout=600)
    j = jout(out)
    sets = {s['entries']: s['pachs'] for s in j['sets']}
    r459 = [p for p in j['rows'] if p['pach'] == 459]
    check(sets.get('4') == 55 and sets.get('4', 0) + sets.get('0 + 4', 0) == 60 and r459 and {'entry': '0', 'mesh': 5} in [{'entry': m['entry'], 'mesh': m['mesh']} for m in r459[0]['meshes']],
          'REAL HELDPLATE: BOBJ PACHs 349-502: 60 carry the plate in entry 4, 55 of them ONLY there; PACH 459 carries it in entry 0 mesh 5 too (sets %s)' % sets, out)
    rc, out = run(['mesh', 'slot', '55', '394-397', '--json'], timeout=600)
    j = jout(out)
    got = [(m['entry'], m['nnode'], 's' in (m['slot_flags'] or '').split()) for m in j['models']]
    check(got == [('394', 5, True), ('395', 5, True), ('396', 5, True), ('397', 5, True)], 'REAL BARRLOGO: bg55 slots 394-397 = 5-node models, slot text s (%s)' % got, out)


if __name__ == '__main__':
    try:
        sys.exit(main())
    except Fail as e:
        print('FAIL  ' + str(e))
        sys.exit(1)
