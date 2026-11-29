r"""qreadshadermap (S112 lane SHADERPAGE): the writer input of the game-shader map page.

  py tools\q\q.py read system shader_map --db out\harness\index\shader_read.s1.db --writer [--out FILE]
  py tools\q\q.py read store-system ANSWER --db out\harness\index\shader_read.s1.db --model M --members shader_map=BUNDLE_FILE

The bundle is what a `system-writer` reads in one go (docs\research\s111\SHADERMAP.md has the map this page explains):
  header       counts, the effect kinds with their family counts, what a family reading holds and does not hold
  the stored page of this name, when there is one
  per FAMILY   (unit 10000 + family number; out\shadermap\families\index.tsv + the F####.txt headers), grouped by effect kind, in family order:
               its member groups (stages, shaders), the groups our renderer has a variant for (the `ours:` line of the group sheet, which is
               fx.json joined to facts.json), the shader gamediff rows it carries (qshaderdiff: DIFFERS / UNREAD per our variant and game hash),
               the tool readings of its groups AS COUNTS (batch shader_tool: 894 bodies are not carried), and the family's BEST model reading in
               full: purpose, because, system, fun, missing, listing needed. A model reading's `look:` / `inputs:` lines are not stored by
               `q read store` (qread.parse_answer keeps purpose / because / system / fun / missing / listing), so the bundle cannot carry them.
Only our agents' words and facts (names, hashes, counts) go in; never a listing line (tools\shaders\shadermap\listing_lint.py is run on it).
The `## unit N` headers make the bundle a member file for `store-system --members shader_map=FILE` (qreadmembers.units_in_bundle).
Reads only: nothing is written to the store here.
"""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
SHADERMAP = os.path.join(ROOT, 'tools', 'shaders', 'shadermap')
if SHADERMAP not in sys.path:
    sys.path.insert(0, SHADERMAP)

NAME = 'shader_map'
TOOL_BATCH, HAND_BATCH = 'shader_tool', 'shader_01'
KINDS = ('character', 'arena / background', 'props', 'post', 'shadows', 'particles', '2D / sprites', 'video', 'other')
POST = ('yPostBase', 'yAfterImage', 'yAntialiasing', 'yBlur', 'yCombineTex', 'yComposition', 'yCopyFrBuffer', 'yDefocus', 'yDownScale', 'yEmboss',
        'yGamma', 'yGlareEtc', 'yHalation', 'yMonotone', 'yPartsBlur', 'yPreLight', 'yRadialBlur', 'yRetroFilm', 'yScaleDownFB', 'yScaleDownZ', 'yToneMap')
SHADOWS = ('yCircleShadow', 'yPlaneShadowMap', 'yShadowMap', 'yShadowMapEdge')
PARTICLES = ('yParticle', 'ySoftParticle')
SPRITES = ('ySprite', 'yRect', 'yFlashDefault')
ARENA_EXTRA = ('yAudience', 'yAudDefault')
VARIANT_NAMES_SHOWN = 8
FAM_HEAD = re.compile(r'^F(\d+)\s+family (\S+)\s+unit (\d+)')
HEX16 = re.compile(r'[0-9A-F]{16}')


def is_shader_store(db):
    import qreadshader
    return qreadshader.is_shader_db(db)


def kind_of(effect):
    """the effect kind of an effect name (the family sheets name the effect; a `_xex_image` container is the video decoder set)"""
    if effect.startswith('_xex'):
        return 'video'
    if effect.startswith('yCh_'):
        return 'character'
    if effect.startswith('yBG_') or effect in ARENA_EXTRA:
        return 'arena / background'
    if effect.startswith('yProp_'):
        return 'props'
    for kind, names in (('post', POST), ('shadows', SHADOWS), ('particles', PARTICLES), ('2D / sprites', SPRITES)):
        if effect in names:
            return kind
    return 'other'


# ---------------------------------------------------------------- inputs
def load_families(fdir):
    """-> [{'n', 'unit', 'key', 'effect', 'gids'}] from the F####.txt headers of out\\shadermap\\families, in family order"""
    out = []
    for fn in sorted(os.listdir(fdir)):
        if not re.fullmatch(r'F\d+\.txt', fn):
            continue
        with open(os.path.join(fdir, fn), encoding='utf-8', errors='replace') as fh:
            head = [fh.readline() for _ in range(6)]
        m = FAM_HEAD.match(head[0])
        if not m:
            continue
        gl = next((x for x in head if x.startswith('groups: ')), '')
        out.append({'n': int(m.group(1)), 'unit': int(m.group(3)), 'key': m.group(2), 'effect': m.group(2).split(':')[0],
                    'gids': [int(g) for g in re.findall(r'G(\d+)', gl)]})
    return out


def load_library(fdir):
    """-> [{'n', 'unit', 'key', 'groups', 'shaders', 'evidence'}] from families\\library.tsv (XDKTAG: the XDK's own shaders in the XEX image, listed apart; no sheet,
    no reading); an older folder without the file has none"""
    out = []
    try:
        with open(os.path.join(fdir, 'library.tsv'), encoding='utf-8') as fh:
            rows = fh.read().splitlines()[1:]
    except OSError:
        return out
    for ln in rows:
        p = ln.split('\t')
        if len(p) >= 6:
            out.append({'n': int(p[0]), 'unit': int(p[1]), 'key': p[2], 'groups': int(p[3]), 'shaders': int(p[4]), 'evidence': p[5]})
    return out


def member_hashes(sdir):
    """{shader hash: group id} from the group sheets (the lead and the `members:` lines)"""
    out = {}
    for fn in sorted(os.listdir(sdir)):
        m = re.fullmatch(r'G(\d+)\.txt', fn)
        if not m:
            continue
        gid = int(m.group(1))
        with open(os.path.join(sdir, fn), encoding='utf-8', errors='replace') as fh:
            for ln in fh:
                if ln.startswith('---'):
                    break
                if ln.startswith('lead ') or ln.startswith('members: '):
                    for h in HEX16.findall(ln):         # a members line holds several hashes
                        out[h] = gid
    return out


def diff_counts(rows, hash_gid):
    """{gid: [DIFFERS rows, UNREAD rows]} over qshaderdiff.game_rows (one row per our variant and game hash), and the rows no group owns"""
    import qshaderdiff
    cnt = collections.defaultdict(lambda: [0, 0])
    lost = 0
    for r in qshaderdiff.game_rows(rows, lambda _s: '(no page)'):
        gid = hash_gid.get(r['gname'].split()[-1])
        if gid is None:
            lost += 1
            continue
        cnt[gid][0 if r['verdict'] == 'DIFFERS' else 1] += 1
    return cnt, lost


def tool_counts(c):
    """({gid: confidence} of the tool readings, {gid: n} of the hand-written group readings)"""
    tool = {u: cf for u, cf in c.execute('select unit_id,confidence from unit_read where batch=? and unit_id<10000', (TOOL_BATCH,))}
    hand = collections.Counter(u for (u,) in c.execute('select unit_id from unit_read where batch=? and unit_id<10000', (HAND_BATCH,)))
    return tool, hand


# ---------------------------------------------------------------- the text
def family_lines(f, groups, dcnt, tool, hand, ans, nans):
    gs = [groups[g] for g in f['gids'] if g in groups]
    nvs, nps = sum(1 for g in gs if g['stage'] == 'VS'), sum(1 for g in gs if g['stage'] == 'PS')
    shaders = sum(g['n'] for g in gs)
    var = [g for g in gs if g['variant']]
    names = sorted({g['variant'] for g in var})
    dd, du = sum(dcnt[g['gid']][0] for g in gs), sum(dcnt[g['gid']][1] for g in gs)
    tc = collections.Counter(tool[g['gid']] for g in gs if g['gid'] in tool)
    o = ['## unit %d  family F%04d  %s' % (f['unit'], f['n'], f['key']),
         'groups: %d (%d VS, %d PS; %d shaders)' % (len(gs), nvs, nps, shaders),
         'our variant: %d of %d groups have a variant of ours%s' % (
             len(var), len(gs), (' (%d distinct: %s%s; groups %s)' % (len(names), ' '.join(names[:VARIANT_NAMES_SHOWN]),
                                                                       ' +%d more' % (len(names) - VARIANT_NAMES_SHOWN) if len(names) > VARIANT_NAMES_SHOWN else '',
                                                                       'all' if len(var) == len(gs) else ' '.join('G%04d' % g['gid'] for g in var))) if var else ''),
         'shader gamediff rows: %d (%d DIFFERS, %d UNREAD)' % (dd + du, dd, du),
         'tool readings: %d of %d groups (%s); hand-written group readings: %d' % (
             sum(tc.values()), len(gs), ' '.join('%s %d' % (k, tc.get(k, 0)) for k in ('high', 'medium', 'low')), sum(1 for g in gs if hand.get(g['gid']))),
         ]
    if ans is None:
        o.append('family reading: none stored')
    else:
        o.append('family reading (best of %d, read %s by %s):' % (nans, ans['when'], ans['model'] or '?'))
        o.append('purpose: %s (%s)' % (ans['purpose'], ans['confidence']))
        o.append('because: %s' % ans['because'])
        o.append('system: %s' % (ans['system'] or '(not stated)'))
        o.append('fun: %s' % (ans['fun'] or 'none'))
        o.append('missing: %s' % ans['missing'])
        o.append('listing needed: %s' % ('yes' if ans['listing'] else 'no'))
    o.append('')
    return o


def library_lines(lib):
    """the section that lists the library families apart: they are not game shader families and no part of the counts above"""
    o = ['==== LIBRARY, UNUSED BY THE GAME  (%d families, %d shaders; not game shader families: no sheet, no reading, no gap)' % (len(lib), sum(x['shaders'] for x in lib)),
         'The XEX image also holds the XDK\'s own WMV9 / VC-1 decoder helpers and the XMedia / XMV player\'s presenter; the game plays its movies through Bink. '
         'Each is tagged by the debug name it stores inside its container (and, for an unnamed one, by its place beside the XMedia strings: a lead).', '']
    return o + ['family F%04d (unit %d) %s: %d groups, %d shaders | %s' % (x['n'], x['unit'], x['key'], x['groups'], x['shaders'], x['evidence']) for x in lib] + ['']


def build(c, fams, groups, dcnt, lost, tool, hand, lib=()):
    """the bundle text from loaded inputs (the selftest feeds planted ones). c: the shader store (read only). lib: load_library rows (listed apart)."""
    import qreadsys
    lat = qreadsys.latest_units(c)
    nans = collections.Counter(u for (u,) in c.execute('select unit_id from unit_read where unit_id>=10000'))
    by_kind = collections.defaultdict(list)
    for f in fams:
        by_kind[kind_of(f['effect'])].append(f)
    rows_all = sum(v[0] + v[1] for v in dcnt.values())
    read = sum(1 for f in fams if f['unit'] in lat)
    o = ['SYSTEM: %s   (the game shader map: what the game\'s shaders are, by effect family)' % NAME,
         '%d families in %d effect kinds, %d groups (%d tool readings, %d hand-written group readings), %d family readings stored; %d shader gamediff rows '
         '(%d belong to no group).%s' % (len(fams), sum(1 for k in KINDS if by_kind.get(k)), sum(1 for g in groups.values() if not g.get('library')), len(tool), sum(hand.values()), read, rows_all + lost, lost,
                                          ' %d library families (%d shaders) are listed apart at the end and are in none of these counts.' % (len(lib), sum(x['shaders'] for x in lib)) if lib else ''),
         'A family is one effect (the XDK\'s own shaders in the XEX image are not game families: they are tagged by shader_library.py and listed apart at the end). A group is a set of '
         'shaders of one stage with the same facts. A reading is a model reader\'s reading of a tool-made family sheet: a LEAD, not a fact.',
         'Not carried: the `look:` and `inputs:` lines of a family reading (the store keeps purpose, because, system, fun, missing, listing needed), the tool '
         'readings\' bodies (counts only) and any listing line.',
         'effect kinds (from the effect names): ' + '; '.join('%s %d' % (k, len(by_kind[k])) for k in KINDS if by_kind.get(k)), '']
    page = qreadsys.stored_page(c, NAME)
    if page:
        o += ['== THE STORED PAGE', page.rstrip('\n'), '']
    for k in KINDS:
        fs = by_kind.get(k)
        if not fs:
            continue
        o.append('==== EFFECT KIND: %s  (%d families, %d groups)' % (k, len(fs), sum(len(f['gids']) for f in fs)))
        o.append('')
        for f in fs:
            o += family_lines(f, groups, dcnt, tool, hand, lat.get(f['unit']), nans.get(f['unit'], 0))
    if lib:
        o += library_lines(lib)
    return '\n'.join(o) + '\n'


def bundle_text(c, od=None, rows=None):
    """the bundle of the shader store connection c. od: out\\shadermap (default: the main checkout's); rows: shader diff rows (default: diff.json, not rebuilt)"""
    import qreadshader
    import qshaderdiff
    import shader_groups
    od = od or qreadshader.out_dir()
    fams = load_families(os.path.join(od, 'families'))
    groups = shader_groups.load(od)
    if rows is None:
        rows, _notes = qshaderdiff.collect(os.path.join(od, 'diff.json'))
    dcnt, lost = diff_counts(rows, member_hashes(os.path.join(od, 'sheets')))
    tool, hand = tool_counts(c)
    return build(c, fams, groups, dcnt, lost, tool, hand, load_library(os.path.join(od, 'families')))
