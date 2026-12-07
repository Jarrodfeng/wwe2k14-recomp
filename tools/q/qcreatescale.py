"""q createscale (S111 CREATEX): the model-create scale per family, game against ours.

    py tools/q/q.py createscale [--func sub_X] [--chain] [--json]

The game creates a model through vtable slot 56 (sub_82BDB460) from a 76-byte create record that sub_82BD2068 initialises
(record +0, the scale, = 10.0 from image word 0x82192140). A family stores its own value at record +0 between the init and the
create (1.0, the character's scale ...) or leaves the 10.0. For every call of the init (q's caller index), this finds each create
that takes that record (the slot-56 call with the record in r5, a direct sub_82BDB460 call, or a call into a create wrapper), reads
the stores to record +0 between the two off the function's listing (qslice's facts), and gives the value in force: a constant, or
the default 10.0 when nothing stores it, or an expression. The key is the last sub_82C351E8 (find by key) argument before the create.
The ours side reads OUR source text for the scale our loader applies to that family, and the verdict is OK / MISMATCH / NO-OURS.

Reads the generated listing and our source; 0 game runs. Derived from the game: print only, never commit the output.
"""
import json
import math
import os
import re
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qdecomp  # noqa: E402
import qslice  # noqa: E402

REPO_OURS = os.path.dirname(os.path.dirname(HERE))      # this checkout (the worktree): our source lives here
INIT = 0x82BD2068            # the create record's init: record +0 = 10.0
INIT_WORD = 0x82192140       # the image word that init stores at +0
CREATE = 0x82BDB460          # the model create (vtable slot 56)
SLOT = 56
RECORD_SIZE = 76             # the create copies this many bytes of the record to model +528 (sub_82BDB460 +0x54)
STORE = os.path.join(REPO_OURS, 'out', 'harness', 'index', 'creates.s1.json')   # S112 SHAPE-CREATE: `q createscale --build` -> q fact kind `create`
STORE_VERSION = 2            # 2 (S112 review): the store's head carries its key (store_key); a reader says when it is stale, never rebuilds it
CODE_FILES = ('qcreatescale.py', 'qslice.py', 'qdecomp.py', 'qdecomp_phi.py', 'qswitch.py')   # the rows are read off qslice's facts (qslice.CODE_FILES) by this file
OURS_READ = set()            # every ours file _read was asked for (rel to the root): the store keys on their bytes, so a changed loader makes it stale
WRAPPERS = {0x82648090: 'sub_82648090', 0x82C18668: 'sub_82C18668'}   # calls that carry the record on to the create (q slice settled)
KEYFN = 0x82C351E8           # pach_table_find_index_by_key16(r3 = pach, r4 = key)
ARG_REGS = ('r3', 'r4', 'r5', 'r6', 'r7', 'r8', 'r9', 'r10')


class CreateScaleError(Exception):
    pass


# ------------------------------------------------------------------ the families: what each creator makes, and where ours applies its scale
# (creator address, key or None for any) -> (family name, ours rule). Ours rules: blood / crowd_body / crowd_skel / crowd_prop read our
# source for the value; raw = ours loads the file floats unscaled (value 1); char = the per-body table (body_scale.h); none = not loaded.
FAMILIES = [
    (0x824ECAD8, 32000, 'Blood splat (bg key 32000)', 'blood'),
    (0x824ECAD8, 31000, 'Crowd camera flash (bg key 31000)', 'raw'),
    (0x824ECAD8, 5000, 'EtcObj (bg key 5000)', 'none'),
    (0x8250A200, None, 'Crowd bodies (keys 20000+n ...)', 'crowd_body'),
    (0x82507408, None, 'Crowd skeleton (key 20200)', 'crowd_skel'),
    (0x825074C8, None, 'Crowd skeleton (key 20200)', 'crowd_skel'),
    (0x8250ACA8, None, 'Audience props (keys 40000 / 40100)', 'crowd_prop'),
    (0x8250B1E8, None, 'Sign boards / foam hands (keys 40999+k)', 'crowd_prop'),
    (0x824E78C8, None, 'Ring plane shadow', 'raw'),
    (0x824E7690, None, 'Ring turnbuckle models', 'raw'),
    (0x824EB400, None, 'Ring / stage MakeModel', 'raw'),
    (0x824EC3C0, None, 'Titantron screens', 'raw'),
    (0x824ED698, None, 'Stage slots', 'raw'),
    (0x825771E8, None, 'STG structures', 'raw'),
    (0x8258E270, None, 'Weapons / ring steps (MakeSkinModel)', 'raw'),
    (0x8272D710, None, 'Entrance event props', 'raw'),
    (0x83421B30, None, 'Character plane-shadow proxy', 'raw'),
    (0x8271ED10, None, 'Wrestler body (Factory_Model)', 'char'),
    (0x8271EF80, None, 'Wrestler sub-models', 'char'),
    (0x825A20A0, None, 'Base character / attire pieces', 'char'),
    (0x8259E720, None, 'SUBM attire pieces', 'char'),
]
# creators whose record init feeds no create (settled by CREATESCALE.md): a row 'no create' is the answer there
NO_CREATE = {0x8250C1D0: 'crowd builder', 0x8271D9D8: 'part-tag tables take the record by value', 0x82BD98C8: 'the model ctor\'s own +528 copy'}


def family_of(creator, key):
    for c, k, name, rule in FAMILIES:
        if c == creator and (k is None or k == key):
            return name, rule
    return None, None


# ------------------------------------------------------------------ ours: what scale our loaders apply (from source text)
def _read(root, rel):
    OURS_READ.add(rel)
    try:
        with open(os.path.join(root, rel), encoding='utf-8', errors='replace') as fh:
            return fh.read()
    except OSError:
        return None


def _loader_text(root):
    """S115 ASSETLOAD: the asset loader's bodies are in src/assets/asset_load_impl.h (asset_load.h keeps the declarations); a tree before the split
    (and the selftest's planted tree) has them in asset_load.h."""
    return _read(root, 'src/assets/asset_load_impl.h') or _read(root, 'src/assets/asset_load.h')


def _body(text, head):
    """the text of the function whose head line starts at `head` up to the first line that is a lone closing brace"""
    i = text.find(head)
    if i < 0:
        return None
    j = text.find('\n}\n', i)
    return text[i:j if j > 0 else len(text)]


HEADER = 'src/assets/model_create_scale.h'      # the one place the scale values live (kDefaultCreateScale, kCrowdCreateScale ...)
TOKEN = r'[\w:.]+'                              # a literal (10.0f) or a constant's name (create_scale::kCrowdCreateScale)


def _num(s):
    return float(s.rstrip('fF'))


def resolve(root, tok, depth=0):
    """-> the value of a scale token our source uses: a number literal, or a constant defined in model_create_scale.h (followed through
    `constexpr float A = B;`); None when it names nothing there."""
    tok = tok.strip()
    if re.fullmatch(r'\d+\.?\d*[fF]?|\.\d+[fF]?', tok):
        return _num(tok)
    h = _read(root, HEADER)
    if h is None or depth > 8:
        return None
    m = re.search(r'\b' + re.escape(tok.split('::')[-1]) + r'\s*=\s*(' + TOKEN + r')\s*;', h)
    return resolve(root, m.group(1), depth + 1) if m else None


def _scaled(root, tok, where):
    """-> (value, text) for a site that applies the token `tok`"""
    v = resolve(root, tok)
    if v is None:
        return None, f'{where}: {tok} (its value was not found in {HEADER})'
    return v, f'{where}: {tok}' + ('' if re.fullmatch(r'[\d.]+[fF]?', tok) else f' = {v:g} ({HEADER})')


def ours_value(rule, root):
    """-> (value or None, text, found): value = the scale our loader applies (None: none applied = 1); found False = no rule source."""
    if rule == 'blood':
        a = _loader_text(root)
        body = _body(a, 'bool LoadBloodEntry(') if a else None   # the definition: `bool ...` (asset_load_impl.h) or `inline bool ...` (before the split)
        if body is None:
            return None, 'LoadBloodEntry not found in src/assets/asset_load_impl.h / asset_load.h', False
        m = re.search(r'ApplyCreateScale\(\s*\w+\s*,\s*(' + TOKEN + r')\s*\)', body)
        if not m:
            return None, 'asset_load.h LoadBloodEntry: no create scale applied (file floats)', True
        v, txt = _scaled(root, m.group(1), 'asset_load.h LoadBloodEntry ApplyCreateScale')
        return v, txt, True
    if rule == 'crowd_body':
        vals = []
        for rel in ('src/renderer_scene/live_crowd.cpp', 'src/renderer_scene/crowd_ours.cpp'):
            t = _read(root, rel)
            m = re.search(r'constexpr float kBodyScale\s*=\s*(' + TOKEN + r')\s*;', t or '')
            if m:
                vals.append(_scaled(root, m.group(1), rel.rsplit('/', 1)[1] + ' kBodyScale') + (rel,))
        if not vals:
            return None, 'no kBodyScale in live_crowd.cpp / crowd_ours.cpp', False
        txt = '; '.join(t for _v, t, _f in vals)
        if any(v is None for v, _t, _f in vals) or len({v for v, _t, _f in vals}) > 1:
            return None, txt + ' (unresolved or the two disagree)', True
        return vals[0][0], txt, True
    if rule == 'crowd_skel':
        a = _loader_text(root) or ''
        m = re.search(r'const float sc = (' + TOKEN + r') \*', a)
        if not m:
            return None, 'no crowd member scale `sc = SCALE *` in asset_load.h', False
        v, txt = _scaled(root, m.group(1), 'asset_load.h crowd member matrix sc')
        return v, txt + ' x lerp (viewer; live = the game\'s palette x stored vertex x scale)', True
    if rule == 'crowd_prop':
        t = _read(root, 'src/assets/crowd_prop_game_space.cpp')
        body = _body(t, 'bool ConvertJboy(') if t else None
        if body is None:
            return None, 'ConvertJboy not found in crowd_prop_game_space.cpp', False
        m = re.search(r'constexpr float s\s*=\s*(' + TOKEN + r')\s*;', body) or re.search(r'\bw\[0\]\s*\*\s*(' + TOKEN + r')', body)
        if not m:
            return None, 'crowd_prop_game_space.cpp ConvertJboy: no position scale (file floats)', True
        v, txt = _scaled(root, m.group(1), 'crowd_prop_game_space.cpp ConvertJboy')
        return v, txt, True
    if rule == 'raw':
        return 1.0, 'loader reads the file floats as they are (no create scale in our source)', True
    if rule == 'char':
        t = _read(root, 'src/renderer_scene/body_scale.h')
        if t is None or 'class BodyScaleTable' not in t:
            return None, 'no BodyScaleTable', False
        return 'table', 'body_scale.h BodyScaleTable: one measured per-body float (S103 W2) on the palette rows', True
    return None, 'not loaded by ours', False


# ------------------------------------------------------------------ the game side
def fmt(v):
    return f'{v:.6g}'


def const_of(src, e):
    """the constant an expression is (int constant; a float image word), else None"""
    if e[0] == 'c':
        return e[1]
    if e[0] == 'ld' and e[2][0] == 'c' and 0x82000000 <= e[2][1] < 0x83000000:
        w = src.word(e[2][1])
        if w is not None:
            return struct.unpack('>f', struct.pack('>I', w))[0]
    return None


def classify(F, call, rec):
    """what a call that takes the record is: 'create' (slot-56 call / direct create), 'wrapper X', or None"""
    k = call['k']
    regs = call['regs']
    if k in ('V', 'TAILV'):
        ctr = call.get('ctr')
        while ctr and ctr[0] == 'def' and F['defs'].get(f'{ctr[1]}@{ctr[2]:X}') is not None:    # a long value qdecomp named: its full form
            ctr = F['defs'][f'{ctr[1]}@{ctr[2]:X}']
        if regs.get('r5') == rec and ctr and ctr[0] == 'ld' and ctr[2][0] == 'add' and ctr[2][2] == SLOT:
            return 'create'
        return None
    t = call['t']
    if t == CREATE and any(regs.get(r) == rec for r in ARG_REGS):
        return 'create'
    if t in WRAPPERS and any(regs.get(r) == rec for r in ARG_REGS):
        return 'via ' + WRAPPERS[t]
    return None


def key_at(sl, F, rel):
    """the key the function looked up last before the create: the last find-by-key call before it (a constant, or its expression)"""
    best = None
    for r, c in sorted(F['calls'].items()):
        if r < rel and c.get('t') == KEYFN and 'r4' in c['regs']:
            best = c['regs']['r4']
    if best is None:
        return None, ''
    if best[0] == 'c':
        return int(best[1]), str(int(best[1]))
    return None, sl.clip(sl.render(F, best, None, 'expr'), 40)


def analyse(src, addr, init=INIT, create=CREATE, only=None):
    """-> rows, one per (init, create) pair of the function at addr; an init that no create takes is one row with no create."""
    F = src.facts(addr)
    if F is None:
        return []
    sl = qslice.Slicer(src)
    default = src.word(INIT_WORD)
    default = struct.unpack('>f', struct.pack('>I', default))[0] if default is not None else 10.0
    inits = sorted(r for r, c in F['calls'].items() if c.get('t') == init)
    rows = []
    for ir in inits:
        rec = F['calls'][ir]['regs'].get('r3')
        base = {'creator': addr, 'creator_name': F['name'], 'init': ir}
        if rec is None or not qdecomp.is_stack(rec):
            rows.append(dict(base, create=None, note='the record is not a stack local here (' + (sl.clip(sl.render(F, rec, None, 'expr'), 50) if rec else '?') + '): not followed'))
            continue
        off = qdecomp.stack_off(rec)
        nxt = min([r for r in inits if r > ir and F['calls'][r]['regs'].get('r3') == rec] or [1 << 30])
        found = False
        for cr in sorted(r for r in F['calls'] if ir < r < nxt):
            call = F['calls'][cr]
            kind = classify(F, call, rec)
            if kind is None:
                continue
            found = True
            stores = [s for s in F['stores'] if s['stk'] == off and s['w'] == 4 and ir < s['o'] < cr]
            vals = []
            for s in stores:
                c = const_of(src, s['val'])
                vals.append((s['o'], c, sl.clip(sl.render(F, s['val'], None, 'expr'), 90), s['val']))
            if not stores:
                g = {'kind': 'const', 'value': default, 'text': fmt(default) + ' (the init default: nothing stores record +0)'}
            elif all(v[1] is not None for v in vals) and len({v[1] for v in vals}) == 1:
                g = {'kind': 'const', 'value': float(vals[0][1]), 'text': fmt(float(vals[0][1])) + f' (stored at +0x{vals[0][0]:X})'}
            else:
                g = {'kind': 'expr', 'value': None, 'text': ' | '.join(f'{v[2]} (+0x{v[0]:X})' for v in vals)}
                g['vals'] = vals
            kv, ktxt = key_at(sl, F, cr)
            other = {}   # S112 SHAPE-CREATE: every other record word stored between the init and the create (+4, the nodes-only word, is stored by none today)
            for s in F['stores']:
                if s['stk'] is not None and off < s['stk'] < off + RECORD_SIZE and ir < s['o'] < cr:
                    other.setdefault(s['stk'] - off, []).append(sl.clip(sl.render(F, s['val'], None, 'expr'), 50))
            rows.append(dict(base, create=cr, how=kind, key=kv, key_text=ktxt, game=g, fields={k: ' | '.join(v) for k, v in sorted(other.items())}))
        if not found:
            rows.append(dict(base, create=None, note='no create takes this record'))
    return rows


def judge(row, root):
    """fills family / ours / verdict / mark on one analysed row"""
    if row['create'] is None:
        row['family'] = NO_CREATE.get(row['creator'], '(init only)')
        row.update(ours='-', verdict='n/a', mark='C')
        return row
    name, rule = family_of(row['creator'], row['key'])
    row['family'] = name or f'(unclassed: {row["creator_name"]})'
    g = row['game']
    scales = g['kind'] == 'expr' or not math.isclose(g['value'], 1.0, rel_tol=1e-6)   # the create changes the data (it skips the step at 1.0)
    if rule is None:     # S112 SHAPE-CREATE: a creator no family names; a create that scales is a step ours has no rule for = GAME-ONLY
        row.update(ours='no ours rule for this creator', verdict='GAME-ONLY' if scales else 'NO-OURS', mark='L')
        return row
    ov, otxt, found = ours_value(rule, root)
    row['ours'] = otxt
    row['ours_value'] = ov if ov != 'table' else None
    if rule == 'none':
        row.update(verdict='NO-OURS', mark='C')
        return row
    if not found:        # S112 SHAPE-CREATE: ours draws the family but its scale rule's source is gone (the S103 W2 tree): GAME-ONLY when the create scales
        row.update(verdict='GAME-ONLY' if scales else 'NO-OURS', mark='L')
        return row
    if ov == 'table':
        row.update(verdict='OK' if g['kind'] == 'expr' else 'MISMATCH', mark='L')    # a per-body float: same float is [L] (S103 W2)
        return row
    gv = g['value']
    if gv is None:
        row.update(verdict='MISMATCH', mark='L')     # an expression scale against a fixed ours value
        return row
    ovv = 1.0 if ov is None else ov
    row.update(verdict='OK' if math.isclose(gv, ovv, rel_tol=1e-6) else 'MISMATCH',
               mark='C' if rule in ('blood', 'crowd_body', 'crowd_prop', 'crowd_skel') else 'L')
    if ov is None and row['verdict'] == 'MISMATCH':
        row['ours'] += ' (value 1)'
    return row


def run(src, root=REPO_OURS, init=INIT, func=None):
    cs = src.callers(init)
    addrs = sorted({s for s, _site, kind in cs if kind == 'call' and s != init})
    if func is not None:
        addrs = [a for a in addrs if a == func]
    rows = []
    for a in addrs:
        for r in analyse(src, a, init):
            rows.append(judge(r, root))
    return rows


ORDER = {'MISMATCH': 0, 'GAME-ONLY': 0, 'NO-OURS': 1, 'OK': 2, 'n/a': 3}


def fact_chunks(path):
    """q fact kind `create` (S112 SHAPE-CREATE): [(heading, line, [lines])], one per create of the store `q createscale --build` writes"""
    try:
        with open(path, encoding='utf-8') as fh:
            d = json.load(fh)
    except (OSError, ValueError) as e:
        print(f'q fact: WARNING cannot read {path} ({e}): left out of the index', file=sys.stderr)
        return []
    if d.get('version') != STORE_VERSION:
        print(f'q fact: WARNING {path} is version {d.get("version")}, qcreatescale.py writes {STORE_VERSION}: py tools\\q\\q.py createscale --build (left out)', file=sys.stderr)
        return []
    out = []
    for n, r in enumerate(d.get('rows', []), 1):
        if r.get('create') is None:
            continue
        at = f'{r["creator_name"]} +0x{r["init"]:X} -> +0x{r["create"]:X}'
        body = [f'[C tool] {at}: the model create scales the model data by the create record +0 = {r["game"]["text"]} '
                f'(vertex positions when not 1, node bind translations): the size the game makes this model at',
                f'[{r["mark"]}] ours: {r["ours"]}; verdict {r["verdict"]} (drawn the wrong size / too small / too big / smaller / bigger when they differ)',
                f'[L] family: {r["family"]}' + (f', key {r["key_text"]}' if r.get('key_text') else '')]
        if r.get('fields'):
            body.append('[C tool] other record words stored before the create: ' + '; '.join(f'+{k} = {v}' for k, v in r['fields'].items()))
        body.append(f'(store built {d.get("built", "?")}; q createscale --func {r["creator_name"]})')
        out.append((f'create scale {r["verdict"]} {r["family"]} ({at})', n, body))
    return out


# ------------------------------------------------------------------ the store's key (S112 review): code, game index, the ours files the rows read
def index_stamp(con):
    """the code index's own inputs (index.db meta: the codegen fingerprint and the image's size / mtime / sha256)"""
    import hashlib
    r = con.execute("SELECT key, value FROM meta WHERE key IN ('codegen_fingerprint', 'image') ORDER BY key").fetchall()
    if not r:
        raise CreateScaleError('index.db has no codegen_fingerprint / image meta: cannot key the store')
    return hashlib.sha1('|'.join(f'{k}={v}' for k, v in r).encode()).hexdigest()[:12]


def ours_stamps(root, rels):
    """rel -> the first 12 hex of the sha1 of root/rel's bytes, '-' for a file that is not there"""
    import hashlib
    out = {}
    for rel in sorted(rels):
        try:
            with open(os.path.join(root, rel), 'rb') as fh:
                out[rel] = hashlib.sha1(fh.read()).hexdigest()[:12]
        except OSError:
            out[rel] = '-'
    return out


def store_key(con, root, rels):
    import qcodestamp
    return {'code': qcodestamp.stamp(*CODE_FILES), 'index': index_stamp(con), 'root': os.path.normcase(os.path.abspath(root)), 'ours': ours_stamps(root, rels)}


def store_head(path):
    """version and key from the head of the store (build writes them first; json.dump keeps the key order), without loading the rows"""
    with open(path, encoding='utf-8') as fh:
        head = fh.read(8192)
    m = re.match(r'\{\s*"version": (\d+),\s*"key": ', head)
    if not m:
        return None, None
    try:
        return int(m.group(1)), json.JSONDecoder().raw_decode(head[m.end():])[0]
    except ValueError:
        return int(m.group(1)), None


def store_state(path=None, root=None, con=None):
    """-> (fresh / stale / missing / unknown, why). Reads the store's head and the inputs it names; never builds anything."""
    path, root = path or STORE, root or REPO_OURS
    if not os.path.exists(path):
        return 'missing', 'no creates.s1.json (q createscale --build)'
    try:
        ver, key = store_head(path)
    except OSError as e:
        return 'stale', f'unreadable ({e})'
    if ver != STORE_VERSION or not isinstance(key, dict):
        return 'stale', f'version {ver}, qcreatescale.py writes {STORE_VERSION}'
    import qcodestamp
    if key.get('code') != qcodestamp.stamp(*CODE_FILES):
        return 'stale', 'built by older code (qcreatescale / qslice / qdecomp)'
    if key.get('root') != os.path.normcase(os.path.abspath(root)):
        return 'stale', f'built against another tree ({key.get("root")})'
    if key.get('ours') != ours_stamps(root, (key.get('ours') or {}).keys()):
        return 'stale', 'an ours loader file it reads changed (' + ', '.join(r for r, s in ours_stamps(root, (key.get('ours') or {}).keys()).items()
                                                                        if (key.get('ours') or {}).get(r) != s) + ')'
    own = con is None
    try:
        if own:
            import qnames
            import qpublish
            con = qpublish.open_ro(qnames.INDEX_DB)
            if con is None:
                return 'unknown', 'no code index to compare with'
        if key.get('index') != index_stamp(con):
            return 'stale', 'older than the code index (codegen / image)'
    except Exception as e:   # noqa: BLE001 - a reader never fails on the check
        return 'unknown', f'index check failed: {e!r}'
    finally:
        if own and con is not None:
            con.close()
    return 'fresh', 'code, index and ours files match'


def store_warning(path, root=None):
    """q fact: one line when the store is missing or stale, None when fresh (q fact never builds it)"""
    st, why = store_state(path, root)
    if st == 'fresh':
        return None
    how = 'py tools\\q\\q.py createscale --build, or qrefresh'
    return f'create rows left out: {why} ({how})' if st == 'missing' else f'create rows read from a {st} creates.s1.json: {why} ({how})'


def table_lines(rows):
    rows = sorted(rows, key=lambda r: (ORDER[r['verdict']], r['creator'], r['init']))
    out = ['| # | creator init -> create | family | key | game scale | ours | verdict |', '|---|---|---|---|---|---|---|']
    for i, r in enumerate(rows, 1):
        cr = f'{r["creator_name"]} +0x{r["init"]:X}' + (f' -> +0x{r["create"]:X} ({r["how"]})' if r['create'] is not None else f' ({r.get("note", "")})')
        game = (r['game']['text'] if r['create'] is not None else '-') + (' [C]' if r['create'] is not None else '')
        out.append(f'| {i} | {cr} | {r["family"]} | {r.get("key_text") or "-"} | {game} | {r["ours"]} | **{r["verdict"]}** [{r["mark"]}] |')
    cnt = {}
    for r in rows:
        cnt[r['verdict']] = cnt.get(r['verdict'], 0) + 1
    out.append('')
    out.append(f'{len(rows)} rows: ' + ', '.join(f'{k} {cnt[k]}' for k in ORDER if k in cnt))
    return out


def main(argv, con):
    import argparse
    ap = argparse.ArgumentParser(prog='q createscale', description=__doc__.split('\n')[0])
    ap.add_argument('--func', help='only this creator (sub_X)')
    ap.add_argument('--chain', action='store_true', help='for an expression scale: the q slice chain of the store')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--no-cache', action='store_true')
    ap.add_argument('--root', help='the ours tree to judge against (default: this checkout); e.g. a past tree exported with git show')
    ap.add_argument('--build', action='store_true', help='also write the store q fact reads as kind `create` (out/harness/index/creates.s1.json)')
    a = ap.parse_args(argv)
    if a.build and a.root:   # the store is the library's answer for THIS checkout (q fact reads it as the tip's): a past tree is printed, never stored
        raise CreateScaleError('--build takes no --root: the store answers for this checkout; print a past tree with --root alone')
    root = os.path.abspath(a.root) if a.root else REPO_OURS
    src = qslice.QSource(con, use_cache=not a.no_cache)
    func = None
    if a.func:
        import q as qmod
        try:
            func = qmod.resolve(con, a.func)[0]
        except Exception as ex:  # noqa: BLE001 - q.py run as __main__ owns another QError class
            if type(ex).__name__ == 'QError':
                raise CreateScaleError(str(ex))
            raise
    if a.build and func is not None:
        raise CreateScaleError('--build takes no --func: the store holds every create')
    OURS_READ.clear()
    rows = run(src, root, INIT, func)
    if a.build:
        if not any(r.get('create') is not None for r in rows):
            raise CreateScaleError('no create found (empty answer): the store is not written')
        os.makedirs(os.path.dirname(STORE), exist_ok=True)
        keep = [dict(r, game={k: v for k, v in r['game'].items() if k != 'vals'}) if r.get('game') else dict(r) for r in rows]
        tmp = STORE + '.tmp%d' % os.getpid()
        with open(tmp, 'w', encoding='utf-8') as fh:   # version and key first: store_head reads them without loading the rows
            json.dump({'version': STORE_VERSION, 'key': store_key(con, root, OURS_READ), 'built': time.strftime('%Y-%m-%d %H:%M:%S'), 'root': root,
                       'rows': keep}, fh, indent=1, default=str)
        os.replace(tmp, STORE)   # a q fact reading meanwhile sees the old store or the new one, never half of one
        print(f'q createscale: {len(keep)} rows -> {STORE}')
    if a.json:
        for r in rows:
            r.get('game', {}).pop('vals', None)
        print(json.dumps(rows, indent=1, default=str))
        return 0
    print(f'q createscale: record init sub_{INIT:08X} (record +0 = {fmt(struct.unpack(">f", struct.pack(">I", src.word(INIT_WORD)))[0])}), create sub_{CREATE:08X} (slot {SLOT}); '
          f'ours = {root}')
    print('\n'.join(table_lines(rows)))
    if a.chain:
        sl = qslice.Slicer(src)
        for r in rows:
            g = r.get('game')
            if g and g['kind'] == 'expr':
                F = src.facts(r['creator'])
                print(f'\n{r["creator_name"]} +0x{r["create"]:X} (record +0):')
                for line in qslice.tree_lines(sl.value(F, g['vals'][0][3], 0, None, f'store +0x{g["vals"][0][0]:X}'), 1):
                    print(line)
    return 0
