"""The picker's feasible (vertex, fragment) pairs, shared by tools\\lint\\stage_iface_lint.py and `q variantdiff --picker` (S111 PICKERDIFF).

Mirrors the filters of ChooseEffect (src\\renderer_scene\\front_end.cpp: Unsupported, the HasDefine tests, SupportedInput) over the variant rows of
src\\renderer_scene\\fx_tables.h: feasible_pairs() = every (vertex row, fragment row) of one effect that the filters let through for SOME material wants.
Samplers are not modelled, so the set is a superset of what ChooseEffect can return. One copy: change the picker's filters here.

S111 PICKTOOLS: with `table` (the game's effect-table rows, {effect lower: {(vs name, ps name): source}}) the TABLE FAMILIES (technique_pick.h AppliesTo / ReflectFamily / AllFamily:
yProp_BumpMap / Default / Reflect + LM, yBG_Reflect, yBG_Default, yBG_BumpMap, yDefault) are held to the table-row vertex rule of ChooseEffect (PROPPICK): the pair is formed only from a table
row (vs, ps): the fragment is the row's, the vertex is the row's or its twin with the same VsCore (technique_pick.h VsCore: the defines minus DrawDecidesVsOption and NotFedVsOption). The row's
technique / pass are not kept in the table the picker diff reads, so every row of the effect counts (a superset of ModelPass's rows 0 / 1). Every other family stays on the scored enumeration
(yBG_UVScroll, yBG_PSM, yProp_PSM / UVScroll, crowd, yAudience, ...), and so does every family when `table` is None (stage_iface_lint passes none: its output is unchanged)."""
import re

# ChooseEffect's wants, the dimensions that decide which variants it admits (front_end.cpp Unsupported, HasDefine tests, SupportedInput).
BLOCKED = ['FX_SHADOW', 'FX_SHADOW_LIGHT', 'FX_SCREEN_SHADOW', 'FX_LIGHT_SHADOW', 'FX_REFLECT', 'FX_REFLECT_ADD', 'FX_REFLECT_MASK', 'FX_REFLECT_MAP', 'FX_CONV_SCREEN', 'FX_SCREEN_CONVERT',
           'FX_EDGE_FADE', 'FX_NOISE', 'FX_OVERLAY', 'FX_LOGO', 'FX_PICKUP', 'FX_CAA', 'FX_CC_MASK', 'FX_SKINNED', 'FX_VELOCITY', 'VELOCITY', 'FX_VERTEX_LM', 'FX_SPEC_FADE', 'FX_PLANAR_UV',
           'FX_PLANAR_YZ', 'FX_LM_VERTEX', 'FX_FRAME', 'FX_EYE']
OK_INPUTS = {'inPosition', 'inNormal', 'inColor', 'inUv', 'inTexCoord', 'inUv2', 'inTangent', 'inBoneId'}
SKIN_INPUTS = {'inWeights', 'inBoneIds'}
WANTS = [(sk, sc, li, vl, pl, ly, rf, cc) for sk in (0, 1) for sc in (0, 1) for li in (0, 1) for vl in (0, 1) for pl in (0, 1, 2) for ly in (1, 2, 3, 4) for rf in (0, 1, 2) for cc in (0, 1)]


def layers_of(d):
    return 4 if ('FX_LAYER4' in d or 'FX_UV4' in d) else 3 if ('FX_LAYER3' in d or 'FX_UV3' in d) else 2 if ('FX_LAYER2' in d or 'FX_UV2' in d) else 1


def unsupported(d, skinned, reflect, screen, vlm, layers, planar, light, cc):
    if layers_of(d) != layers:
        return True
    for b in BLOCKED:
        if b not in d:
            continue
        if b == 'FX_SKINNED' and skinned:
            continue
        if b == 'FX_REFLECT' and reflect:
            continue
        if b in ('FX_REFLECT_ADD', 'FX_REFLECT_MASK', 'FX_REFLECT_MAP') and reflect >= 2:
            continue
        if b == 'FX_SCREEN_SHADOW' and screen:
            continue
        if b in ('FX_LIGHT_SHADOW', 'FX_SHADOW_LIGHT') and light:
            continue
        if b == 'FX_CC_MASK' and cc:
            continue
        if b in ('FX_VERTEX_LM', 'FX_LM_VERTEX') and vlm:
            continue
        if b in ('FX_PLANAR_UV', 'FX_PLANAR_YZ') and planar:
            continue
        return True
    return False


def admits_fragment(d, w):
    sk, sc, li, vl, pl, ly, rf, cc = w
    if unsupported(d, False, rf, sc, False, ly, False, li, cc):
        return False
    return (('FX_SCREEN_SHADOW' in d) == bool(sc)) and (('FX_LIGHT_SHADOW' in d) == bool(li))


def admits_vertex(d, inputs, w):
    sk, sc, li, vl, pl, ly, rf, cc = w
    if unsupported(d, sk, rf, sc, vl, ly, pl != 0, li, False):
        return False
    if ('FX_SHADOW_LIGHT' in d) != bool(li) or ('FX_SKINNED' in d) != bool(sk):
        return False
    if ('FX_PLANAR_UV' in d) != (pl != 0) or ('FX_PLANAR_YZ' in d) != (pl == 2):
        return False
    if bool(vl) != ('FX_VERTEX_LM' in d or 'FX_LM_VERTEX' in d):
        return False
    return all(n in OK_INPUTS or (sk and n in SKIN_INPUTS) for n in inputs)


def parse_header(text):
    """-> [(ident, inputs [names], interps {loc: name}, defines set)]"""
    kp, ki = {}, {}
    for m in re.finditer(r'inline constexpr Interp kP(\d+)\[\] = \{(.*?)\};', text):
        kp[m.group(1)] = {int(l): n for l, n in re.findall(r'\{(\d+), "(\w+)"\}', m.group(2))}
    for m in re.finditer(r'inline constexpr Input kI(\d+)\[\] = \{(.*?)\};', text):
        ki[m.group(1)] = [n for _l, _c, n in re.findall(r'\{(\d+), (\d+), "(\w+)"\}', m.group(2))]
    rows = []
    for m in re.finditer(r'\{"(\w+)", (?:kI(\d+)|nullptr), \d+, (?:kF\d+|nullptr), \d+, (?:kP(\d+)|nullptr), \d+, "([^"]*)"\}', text):
        rows.append((m.group(1), ki.get(m.group(2), []), kp.get(m.group(3), {}), frozenset(m.group(4).split())))
    return rows


def split_effect(ident, stems):
    for s in stems:
        if ident.startswith(s + '_'):
            return s
    return None


# technique_pick.h DrawDecidesVsOption / NotFedVsOption: the vertex options a table pick's twin may differ in.
VS_TWIN_OPTIONS = frozenset(['FX_SKINNED', 'FX_VERTEX_LM', 'FX_LM_VERTEX', 'FX_PLANAR_UV', 'FX_PLANAR_YZ', 'FX_SHADOW_LIGHT', 'FX_SPEC_FADE', 'FX_EDGE_FADE'])


def is_table_family(effect):
    """technique_pick.h AppliesTo | ReflectFamily | AllFamily (prefixes on the lower-cased name; yDefault exact)."""
    low = effect.lower()
    return low.startswith(('yprop_bumpmap', 'yprop_default', 'yprop_reflect', 'ybg_reflect', 'ybg_default', 'ybg_bumpmap')) or low == 'ydefault'


def vs_core(defines):
    return frozenset(defines) - VS_TWIN_OPTIONS


def table_reachable(vs_row, fs_row, table_e, defs):
    """is (vs_row, fs_row) a pair the table rule forms from some row (vs, ps) of the effect's table: the row's pixel variant, the row's vertex variant or its VsCore twin."""
    for (tv, tp) in table_e:
        if tp == fs_row[0] and tv in defs and vs_core(defs[tv]) == vs_core(vs_row[3]):
            return True
    return False


def feasible_pairs(rows, stems, table=None):
    """-> {effect: [(vertex row, fragment row)]} the picker's filters admit for some wants (table families: only the pairs the table-row vertex rule forms, when `table` is given)."""
    memo = {}
    defs = {r[0]: r[3] for r in rows}

    def mask(stage, row):
        key = (stage, row[3], tuple(row[1]) if stage == 'v' else ())
        if key not in memo:
            m = 0
            for i, w in enumerate(WANTS):
                if (admits_vertex(row[3], row[1], w) if stage == 'v' else admits_fragment(row[3], w)):
                    m |= 1 << i
            memo[key] = m
        return memo[key]

    by = {}
    for r in rows:
        e = split_effect(r[0], stems)
        if e:
            by.setdefault(e, ([], []))[0 if r[0].endswith('_vertex') else 1].append(r)
    out = {}
    for e, (vs, fs) in by.items():
        fs = [f for f in fs if f[0].endswith('_fragment')]
        out[e] = [(v, f) for v in vs if v[0].endswith('_vertex') for f in fs if mask('v', v) & mask('f', f)]
        if table and is_table_family(e) and table.get(e.lower()):
            out[e] = [(v, f) for v, f in out[e] if table_reachable(v, f, table[e.lower()], defs)]
    return out
