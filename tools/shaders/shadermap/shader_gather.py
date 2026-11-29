"""SHADERMAP gather: every distinct game shader (as build_packets enumerates them), its SDK analysis facts and listing. Offline, 0 game runs.

  enumerate_shaders()  -> {(kind, hash): {'code', 'ctab', 'lits', 'pacs', 'effects'}}  (the loop of tools\\shaders\\packets\\build_packets.py main, whose
                          add_blob is inline there; its functions parse_ctab / literals / effect_table_ok / PACS are the ones used)
  run_facts(shaders)   -> {(kind, hash): facts dict}  by tools\\shaders\\shadermap\\shader_facts.cpp (out\\tools\\shadermap\\shader_facts.exe); the listings
                          are renamed to out\\shadermap\\listing\\<HASH>.txt
  input_stamp()        -> the stamp of everything --build reads (diff.json's `inputs`; tools\\q\\qshaderdiff.py rebuilds when it differs)
  groups_of(shaders)   -> ({(kind, hash): group id}, {group id: {'effect', 'n', 'members': [(kind, hash)]}}) from db\\shaders\\inventory.json (build_packets'
                          own near-duplicate groups per effect); a shader in several effects takes the group of its first effect by name.
Everything game-derived goes under out\\shadermap\\ of the MAIN checkout (rule 1, gitignored)."""
import collections
import json
import os
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools', 'wm30'))
sys.path.insert(0, os.path.join(REPO, 'tools', 'shaders'))
sys.path.insert(0, os.path.join(REPO, 'tools', 'shaders', 'packets'))


def main_root():
    try:
        r = subprocess.run(['git', 'rev-parse', '--git-common-dir'], cwd=REPO, capture_output=True, text=True, timeout=30)
        c = os.path.abspath(os.path.join(REPO, r.stdout.strip()))
        return os.path.dirname(c) if os.path.basename(c) == '.git' else REPO
    except (OSError, subprocess.SubprocessError):
        return REPO


MAIN = main_root()
OUT = os.path.join(MAIN, 'out', 'shadermap')
# out\tools survives the session-end tidy (tools\harness\tidy_out.py ALLOW 'tools'); out\shadermap does not, and is rebuilt from the player's files
EXE = os.path.join(MAIN, 'out', 'tools', 'shadermap', 'shader_facts.exe')
# what diff.json is built from (input_stamp): our code by content, the player's files by size and time
STAMP_CODE = ('tools/shaders/shadermap', 'tools/renderer/compile_shaders.py', 'tools/shaders/packets/build_packets.py', 'tools/shaders/shaderlib.py',
              'tools/shaders/effect_table.py', 'tools/wm30/pac.py', 'tools/q/qfxjoin.py', 'tools/q/qbatches.py', 'tools/q/qourspages.py',
              'src/renderer/shaders/fx', 'db/shaders/inventory.json')


def input_stamp(repo=REPO):
    """-> 16 hex: the inputs of shadermap.py --build. Our code (STAMP_CODE files and folders) by content, so a checkout that only touches times keeps it;
    the pacs, the XEX image and the facts exe by size and modification time. NOT in it: the q index db and the modules qfxjoin imports (the setter /
    picked text and the pages, which never change a check; qcodeclosure's stamp of them cost 2.6 s a call)."""
    import hashlib
    h = hashlib.sha1()
    for rel in STAMP_CODE:
        p = os.path.join(repo, rel)
        files = sorted(os.path.join(d, f) for d, _dn, fs in os.walk(p) for f in fs) if os.path.isdir(p) else [p]
        for f in files:
            if '__pycache__' in f:
                continue
            try:
                with open(f, 'rb') as fh:
                    dig = hashlib.sha1(fh.read()).hexdigest()
            except OSError:
                dig = '-'
            h.update(('%s=%s|' % (os.path.relpath(f, repo).replace('\\', '/'), dig)).encode())
    import build_packets as bp
    import shaderlib as sl
    img = os.path.join(MAIN, 'out', 'harness', 'index', 'image.bin')
    data = [os.path.join(sl.GAME, rel.replace('/', os.sep)) for _n, rel in bp.PACS] + [img if os.path.exists(img) else os.path.join(sl.GAME, 'default.xex'), EXE]
    for p in data:
        try:
            st = os.stat(p)
            h.update(('%s:%d:%d|' % (os.path.basename(p), st.st_size, st.st_mtime_ns)).encode())
        except OSError:
            h.update(('%s:-|' % os.path.basename(p)).encode())
    return h.hexdigest()[:16]


def enumerate_shaders():
    import pac
    import shaderlib as sl
    import build_packets as bp
    import shader_library
    shaders = {}

    def add_blob(name, pacname, b):
        for off, kind, _coff, code in sl.containers(b):
            key = (kind, sl.xxh3(code))
            vsize, _psize = struct.unpack_from('>II', b, off + 4)
            desc = struct.unpack_from('>I', b, off + 24)[0]
            moff = struct.unpack_from('>I', b, off + desc)[0]
            s = shaders.setdefault(key, {'code': bytes(code), 'ctab': bp.parse_ctab(b, off, vsize), 'lits': bp.literals(b, off, vsize, moff), 'pacs': set(), 'effects': set()})
            s['pacs'].add(pacname)
            s['effects'].add(name)
            if pacname == 'xex':           # XDKTAG: the image offset and the embedded debug name of each blob, and the library they name (shader_library.py)
                s.setdefault('blobs', []).append(shader_library.tag(b, off))
    for pacname, rel in bp.PACS:
        data = pac.load(os.path.join(sl.GAME, rel.replace('/', os.sep)))
        for lname, leaf in pac.entries(data, 6):
            if b'\x10\x2a\x11' not in leaf:
                continue
            t = bp.effect_table_ok(leaf)
            if t:
                for n, o, s in t:
                    add_blob(n, pacname, leaf[o:o + s])
            else:
                add_blob('%s_%s' % (pacname, lname.replace('/', '_')), pacname, leaf)
    img = os.path.join(MAIN, 'out', 'harness', 'index', 'image.bin')
    img = img if os.path.exists(img) else os.path.join(sl.GAME, 'default.xex')
    add_blob('_xex_image', 'xex', open(img, 'rb').read())
    return shaders


def run_facts(shaders, exe=EXE):
    keys = sorted(shaders)
    buf = bytearray()
    for k in keys:
        c = shaders[k]['code']
        buf += struct.pack('<II', 0 if k[0] == 'VS' else 1, len(c) // 4) + c
    cache = os.path.join(OUT, 'cache')
    ldir = os.path.join(OUT, 'listing')
    os.makedirs(cache, exist_ok=True)
    os.makedirs(ldir, exist_ok=True)
    inb, outj = os.path.join(cache, 'batch_in.bin'), os.path.join(cache, 'facts.jsonl')
    open(inb, 'wb').write(buf)
    tmp = os.path.join(cache, 'listing_by_index')
    t0 = time.time()
    subprocess.run([exe, inb, outj, tmp], check=True, capture_output=True, timeout=1500)
    facts = {}
    with open(outj, encoding='utf-8') as f:
        for ln in f:
            d = json.loads(ln)
            k = keys[d['i']]
            facts[k] = d
            src = os.path.join(tmp, '%d.txt' % d['i'])
            dst = os.path.join(ldir, '%016X.txt' % k[1])
            os.replace(src, dst)
    if len(facts) != len(keys):
        raise RuntimeError('shader_facts.exe analysed %d of %d shaders' % (len(facts), len(keys)))
    print('facts for %d shaders, %.0f s' % (len(facts), time.time() - t0))
    return facts


def groups_of(shaders):
    inv = json.load(open(os.path.join(REPO, 'db', 'shaders', 'inventory.json'), encoding='utf-8'))['effects']
    per = {}                               # (kind, hash) -> {effect: g}
    for eff, e in inv.items():
        for s in e['hashes']:
            kind, h, g = s.split()
            per.setdefault((kind, int(h, 16)), {})[eff] = int(g[1:])
    pick = {}
    for k in shaders:
        effs = per.get(k)
        if not effs:
            pick[k] = None
            continue
        eff = sorted(effs)[0]
        pick[k] = (eff, effs[eff])
    ids = {g: i for i, g in enumerate(sorted({v for v in pick.values() if v}), 1)}
    of, groups = {}, {}
    for k, v in sorted(pick.items()):
        gid = ids[v] if v else 0
        of[k] = gid
        g = groups.setdefault(gid, {'effect': v[0] if v else '(none)', 'g': v[1] if v else 0, 'members': []})
        g['members'].append(k)
    return of, groups
