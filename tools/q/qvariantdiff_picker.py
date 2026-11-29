r"""q variantdiff --picker: every vertex / fragment pair our ChooseEffect can return for an effect, against that effect's GAME technique rows (S111 PICKERDIFF).

    py tools/q/q.py variantdiff --picker [--effect NAME | --all] [--json]

The bridge OURS100 section 2 lacked: `effect_table.py --list` gives the game's (vertex, fragment) pairs of an effect, `stage_iface_lint` knows the pairs the picker's
filters let through (tools/lint/stage_pairs.py feasible_pairs, the one copy of ChooseEffect's filters over src/renderer_scene/fx_tables.h). This checks the first holds
the second:
  OK    the pair is a row of the effect's game table (any pass of any technique, any pac that carries the effect; the first source is named);
  DIFF  not a row of the table: the nearest table pair is named (the same vertex, else the same fragment, else the row sharing most name words).
An effect with no game table at all is counted NOTABLE (nothing to diff). The pair set is a superset of what the picker returns (samplers are not modelled), so a DIFF is
a pair the picker's filters admit, not proof a material reaches it; the finding is the list. Default = every effect; --effect NAME = one (case-insensitive).
S111 PICKTOOLS: the table families (yProp_BumpMap / Default / Reflect + LM, yBG_Reflect / Default / BumpMap + LM, yDefault) list only the pairs ChooseEffect's table-row vertex rule forms (a
table row's pixel variant with the row's vertex variant or its twin by the draw-decided / not-fed options: tools/lint/stage_pairs.py); every other effect stays on the scored enumeration.
"""
import hashlib
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
FX_TABLES = os.path.join('src', 'renderer_scene', 'fx_tables.h')
FX_DIR = os.path.join('src', 'renderer', 'shaders', 'fx')


def load_rows(root=REPO):
    """-> (variant rows of fx_tables.h, effect stems longest first)."""
    sys.path.insert(0, os.path.join(root, 'tools', 'lint'))
    import stage_pairs as SP
    with open(os.path.join(root, FX_TABLES), encoding='utf-8') as fh:
        rows = SP.parse_header(fh.read())
    stems = sorted((f[:-8] for f in os.listdir(os.path.join(root, FX_DIR)) if f.endswith('.fx.json')), key=len, reverse=True)
    return rows, stems


def game_rows(cache_path=None):
    """-> ({effect lower-case: {(vs name, ps name): 'file|leaf'}}, None) over every effect table of the player's shader pacs (effect_table.SHADER_FILES); (None, why).
    Cached beside the q index by the input files' size / mtime."""
    try:
        sys.path.insert(0, os.path.join(REPO, 'tools', 'shaders'))
        import effect_table
        import shaderlib
        files = [os.path.join(shaderlib.GAME, f.replace('/', os.sep)) for f in effect_table.SHADER_FILES]
        key = json.dumps([[f, os.stat(f).st_size if os.path.exists(f) else None, os.stat(f).st_mtime_ns if os.path.exists(f) else None] for f in files]
                         + [effect_table.__file__, shaderlib.__file__, os.path.abspath(__file__)])
        if cache_path is None:
            import qdecomp
            cache_path = os.path.join(os.path.dirname(qdecomp.IMAGE), f"picker_rows.{hashlib.sha1(os.path.abspath(REPO).lower().encode()).hexdigest()[:10]}.json")
        try:
            with open(cache_path, encoding='utf-8') as fh:
                c = json.load(fh)
            if c.get('key') == key:
                return {e: {tuple(k.split('\t')): v for k, v in d.items()} for e, d in c['rows'].items()}, None
        except (OSError, ValueError, KeyError, AttributeError, TypeError):
            pass
        res = effect_table.load_all()
    except Exception as e:  # noqa: BLE001 - the player's files are the game side; their absence is said by the caller
        return None, f'{type(e).__name__}: {e}'
    out = {}
    for e in res.values():
        d = out.setdefault(e['effect'].lower(), {})
        for t in e['techniques']:
            for p in t['passes']:
                vs, ps = (p['vs'] or {}).get('name'), (p['ps'] or {}).get('name')
                if vs and ps:
                    d.setdefault((vs, ps), f"{e['file']}|{e['leaf']}")
    try:
        os.makedirs(os.path.dirname(cache_path), exist_ok=True)
        with open(cache_path, 'w', encoding='utf-8') as fh:
            json.dump({'key': key, 'rows': {e: {'\t'.join(k): v for k, v in d.items()} for e, d in out.items()}}, fh)
    except OSError:
        pass
    return out, None


def _words(n):
    return set(n.split('_'))


def nearest(pair, table):
    """the table pair closest to pair: same vertex, else same fragment, else most shared name words; -> (vs, ps) or None."""
    best = None
    for t in table:
        score = (2 * (t[0] == pair[0]) + 2 * (t[1] == pair[1]), len(_words(t[0]) & _words(pair[0])) + len(_words(t[1]) & _words(pair[1])),
                 -len(_words(t[0]) ^ _words(pair[0])) - len(_words(t[1]) ^ _words(pair[1])))   # fewest extra / missing words breaks a tie
        if best is None or score > best[0]:
            best = (score, t)
    return best[1] if best else None


def judge(effect, pairs, table):
    """pairs = [(vertex name, fragment name)], table = {(vs, ps): source} -> [{'pair', 'flag', 'source' | 'nearest'}]."""
    out = []
    for p in pairs:
        if p in table:
            out.append({'effect': effect, 'pair': p, 'flag': 'OK', 'source': table[p]})
        else:
            out.append({'effect': effect, 'pair': p, 'flag': 'DIFF', 'nearest': nearest(p, table)})
    return out


def compute(rows, stems, game, effect=None):
    """-> (results, notable [effect]); results = judge rows over every feasible pair of the selected effects."""
    sys.path.insert(0, os.path.join(REPO, 'tools', 'lint'))
    import stage_pairs as SP
    res, notable = [], []
    for e, pairs in sorted(SP.feasible_pairs(rows, stems, game).items()):   # S111 PICKTOOLS: the table families hold only the pairs the table-row vertex rule forms
        if effect and e.lower() != effect.lower():
            continue
        table = game.get(e.lower())
        if not table:
            notable.append(e)
            continue
        res += judge(e, sorted({(v[0], f[0]) for v, f in pairs}), table)
    return res, notable


def report(res, notable, show_ok):
    cur = None
    for x in res:
        if x['flag'] == 'OK' and not show_ok:
            continue
        if x['effect'] != cur:
            cur = x['effect']
            print(f'== {cur}')
        if x['flag'] == 'OK':
            print(f"  OK   {x['pair'][0]} + {x['pair'][1]}  [{x['source']}]")
        else:
            n = x['nearest']
            print(f"  DIFF {x['pair'][0]} + {x['pair'][1]}  not a table row; nearest {n[0] + ' + ' + n[1] if n else '-'}")
    effs = sorted({x['effect'] for x in res})
    print('totals per effect (feasible pairs the picker admits: OK = a game table row, DIFF = not one):')
    for e in effs:
        xs = [x for x in res if x['effect'] == e]
        d = sum(x['flag'] == 'DIFF' for x in xs)
        print(f'  {e:28s} {len(xs):4d} pairs, {len(xs) - d} OK, {d} DIFF')
    nd = sum(x['flag'] == 'DIFF' for x in res)
    print(f"picker: {len(res)} pairs over {len(effs)} effects with a game table: {len(res) - nd} OK, {nd} DIFF in {len({x['effect'] for x in res if x['flag'] == 'DIFF'})} effects; "
          f"{len(notable)} effects have no game table (NOTABLE, not diffed)")


def run(a, rows=None, stems=None, game=None):
    if rows is None:
        rows, stems = load_rows()
    if game is None:
        game, err = game_rows()
        if game is None:
            print(f"q variantdiff --picker: the game's effect tables were not read: {err}", file=sys.stderr)
            return 2
    res, notable = compute(rows, stems, game, a.effect)
    if a.effect and not res:
        print(f'q variantdiff --picker: no feasible pair with a game table for effect {a.effect!r}' + (' (the effect has no game table)' if notable else ''), file=sys.stderr)
        return 2
    if a.json:
        print(json.dumps({'rows': res, 'notable': notable}, indent=1, default=str))
    else:
        report(res, notable, bool(a.effect) or a.contexts)
    return 0
