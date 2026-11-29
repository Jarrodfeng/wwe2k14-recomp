"""qtargetdiff (S111 FMTDIFF): the render-target format rows (class FORMAT) of `q gamediff`, read from `q targetfmt` (tools\\q\\qtargetfmt.py).

  collect(con, ref=None, read=None, sites=None) -> (rows, problems)
        rows = one dict per (role, field): the targetfmt verdict, both sides' values, our quantise step, the role's creator functions of the game and
        the function / file of ours that makes the target. targetfmt not importable, or failing, is no rows and ONE problems line (gamediff keeps running).
  game_rows(trows, page_of) -> [gamediff row]   one row per role: DIFFERS when a field is DIFF / GAME-ONLY (target_format, blend_space, precision;
        both sides and the quantise step in the detail / examples), else SAME when a field is OK / DEPARTED, else CANNOT-COMPARE.
        what = 'FORMAT'; the leads read `FORMAT <field> <role> differs, game ..., ours ...`.
RANK: the role's visibility (ROLE_RANK: scene colour / frame buffer / post chain / sweat map = 1 ... shadow / rim / strip maps = 3), the OURS100 scale.
The game unit of a row = the first creator function (sub_X) of the differing field's game sites; PAGE = the render100 page of that function."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

try:
    import qtargetfmt as T
except ImportError:             # a PC without the tool: gamediff keeps running
    T = None

BAD, GOOD = ('DIFF', 'GAME-ONLY'), ('OK', 'DEPARTED')
# the role's visibility on the OURS100 scale: scene colour, the post chain, the material / sweat maps first
ROLE_RANK = {'scene_colour': 1, 'frame_buffer': 1, 'post_chain': 1, 'post_luminance': 1, 'sweat_map': 1, 'crowd_cards': 2, 'crowd_atlas': 2,
             'plane_shadow': 3, 'shadow_maps': 3, 'rim_map': 3, 'light_strip': 3}
FORMAT_PAGE = 'target format'


def collect(con, ref=None, read=None, sites=None):
    """-> (rows, problems)"""
    if T is None:
        return [], ['targetdiff: qtargetfmt is not importable: no FORMAT rows']
    try:
        import qostate as O
        read = read or O.default_reader(ref)
        sites = sites if sites is not None else T.default_sites(con)
        try:
            import qcodediff
            marks = qcodediff.Marks(read)
        except ImportError:
            marks = None
        rows, _facts, problems, _unpaired = T.build(sites, read, marks=marks)
    except Exception as e:      # noqa: BLE001  (the index / decomp missing: said once, no rows)
        return [], ['targetdiff: targetfmt failed (%s: %s): no FORMAT rows' % (type(e).__name__, str(e)[:120])]
    meta = {r['role']: r for r in T.ROLES}
    out = []
    for r in rows:
        m = meta.get(r['role'], {})
        ours = m.get('ours') or [('', '', '')]
        out.append({'role': r['role'], 'field': r['field'], 'verdict': r['verdict'], 'detail': r['detail'], 'pair': r['pair'],
                    'game_values': r['game_values'], 'ours_values': r['ours_values'],
                    'game_fns': sorted({g['fn'] for g in r['game'] if g.get('fn')}), 'ours_file': ours[0][0], 'ours_fn': ours[0][1],
                    'ours_at': sorted({o['at'] for o in r['ours']}),
                    'quant': [{'steps': q['steps'], 'variant': q['variant'], 'at': q['at']} for q in r['quant']]})
    return out, ['targetdiff: ' + p[:200] for p in problems[:3]]


def _text(vals):
    return ' | '.join(vals) or '-'


def game_rows(trows, page_of):
    by = {}
    for r in trows:
        by.setdefault(r['role'], []).append(r)
    out = []
    for role, rs in by.items():
        bad = [r for r in rs if r['verdict'] in BAD]
        good = [r for r in rs if r['verdict'] in GOOD]
        unset = [r for r in rs if r['verdict'] not in BAD + GOOD]
        lead = (bad or good or unset)[0]
        gfn = next((f for r in (bad or rs) for f in r['game_fns']), '')
        game = int(gfn[4:], 16) if gfn.startswith('sub_') else 0
        ex = []
        for r in bad:
            ours = _text(r['ours_values'])
            if r['field'] == 'precision' and r['quant']:
                ours += ' (quantise %d steps at %s)' % (r['quant'][0]['steps'], r['quant'][0]['at'])
            elif r['field'] == 'precision':
                ours += ' (no quantise step of ours)'
            ex.append({'what': 'FORMAT ' + r['field'], 'label': role, 'game': _text(r['game_values']), 'ours': ours, 'n': 1, 'why': r['detail'],
                       'tool': 'targetfmt', 'at': ', '.join(r['ours_at'])})
        page = page_of(game) if game else '(no page)'
        if page == '(no page)':
            page = FORMAT_PAGE
        verdict = 'DIFFERS' if bad else 'SAME' if good else 'CANNOT-COMPARE'
        row = {'verdict': verdict, 'page': page, 'ours': lead['ours_fn'], 'file': lead['ours_file'], 'game': gfn or '-', 'rel': '', 'src': 'targetfmt',
               'family': 'format', 'ours_rank': ROLE_RANK.get(role, 4), 'n_diff': len(bad), 'n_same': len(good), 'n_unset': len(unset), 'tools': ['targetfmt'],
               'what': 'FORMAT', 'game_val': '', 'ours_val': '', 'unit': None, 'examples': ex, 'cclass': '', 'gname': 'role ' + role}
        if bad:
            row['game_val'], row['ours_val'] = ex[0]['game'], ex[0]['ours']
            row['detail'] = 'role %s: %d of %d format field(s) differ; first: %s: %s' % (role, len(bad), len(rs), bad[0]['field'], bad[0]['detail'] or 'values differ')
        elif good:
            row['game_val'], row['ours_val'] = _text(good[0]['game_values']), _text(good[0]['ours_values'])
            row['detail'] = 'role %s: %d format field(s) equal%s' % (role, len(good), ', %d unsettled' % len(unset) if unset else '')
        else:
            row['detail'] = 'role %s: every format field unsettled: %s' % (role, (unset[0]['detail'] or unset[0]['verdict'])[:160])
            row['cclass'] = 'unsettled format'
        out.append(row)
    return out
