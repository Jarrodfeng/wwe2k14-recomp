"""qshaderdiff (S111 SHADERMAP): the shader-level rows of `q gamediff`, read from out\\shadermap\\diff.json of the MAIN checkout (written by
tools\\shaders\\shadermap\\shadermap.py --build: the SDK's ucode analysis of each game shader against the read set of our fx.json variant that names its hash).

  collect(path=None) -> (rows, problems)   rows {hash, effect, stage, variant, check, game, ours, fx_file, picked, site?, reg?}. With no path (q gamediff), diff.json
                                           is first brought up to date (refresh): out\\ is scratch (the session-end tidy deletes out\\shadermap), so a missing
                                           diff.json, or one whose `inputs` stamp is not shader_gather.input_stamp(), is rebuilt (shadermap.py --build, the
                                           player's files, about a minute) and one line says so. A diff.json that cannot be built is no rows and one problems
                                           line (gamediff must keep running on a PC without the player's files).
  refresh(path, build, stamp) -> [note]    the rebuild-when-stale step alone (build / stamp injectable: the selftest's twin)
  game_rows(rows, page_of) -> [gamediff row]   one row per (our variant, game hash): DIFFERS for SAMPLER / INTERP / OUTPUT / KILL / VFETCH / FETCH-COUNT and the
                                           REG-EXTRA examples (what = 'register'), UNREAD for REG-UNREAD (one example per register, at most MAX_UNREAD)
Checks are defined in tools\\shaders\\shadermap\\shader_compare.py. `game` is '-' (a shader has no address); the hash is in game_val / gname."""
import collections
import json
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
MAX_UNREAD = 12
EXTRA = ('REG-EXTRA',)
SHADER_PAGE, UNPICKED_PAGE = 'shader fx', 'fx unpicked'


def main_root():
    try:
        r = subprocess.run(['git', 'rev-parse', '--git-common-dir'], cwd=ROOT, capture_output=True, text=True, timeout=30)
        c = os.path.abspath(os.path.join(ROOT, r.stdout.strip()))
        return os.path.dirname(c) if os.path.basename(c) == '.git' else ROOT
    except (OSError, subprocess.SubprocessError):
        return ROOT


def diff_path():
    return os.path.join(main_root(), 'out', 'shadermap', 'diff.json')


SHADERMAP = os.path.join(ROOT, 'tools', 'shaders', 'shadermap')
OUT_REBUILDS = {'out/shadermap/diff.json': 'qshaderdiff.refresh'}       # tools\lint\out_reader_lint.py: out\ is scratch, refresh rebuilds it


def current_stamp():
    if SHADERMAP not in sys.path:
        sys.path.insert(0, SHADERMAP)
    import shader_gather
    return shader_gather.input_stamp(ROOT)


def run_build():
    r = subprocess.run([sys.executable, '-I', os.path.join(SHADERMAP, 'shadermap.py'), '--build'], capture_output=True, text=True, timeout=1500)
    if r.returncode:
        raise RuntimeError(((r.stderr or r.stdout).strip().splitlines() or ['exit %d' % r.returncode])[-1][:200])


def refresh(path, build=run_build, stamp=current_stamp):
    """rebuild diff.json when it is missing or its `inputs` stamp is not the current one -> [note line] (empty when it was fresh)"""
    try:
        want = stamp()
    except Exception as e:  # noqa: BLE001 - no stamp (no game files, a broken import): use diff.json as it is
        return ['shaderdiff: the input stamp failed (%s: %s): diff.json used as it is' % (type(e).__name__, str(e)[:120])]
    try:
        with open(path, encoding='utf-8') as f:
            have = json.load(f).get('inputs')
        why = 'built from other inputs'
    except (OSError, ValueError):
        have, why = None, 'missing'
    if have == want:
        return []
    t0 = time.time()
    try:
        build()
    except Exception as e:  # noqa: BLE001 - the rebuild failing is one problem line, not the end of q gamediff
        return ['shaderdiff: diff.json %s and the rebuild failed (%s: %s)' % (why, type(e).__name__, str(e)[:160])]
    line = 'shaderdiff: diff.json was %s: rebuilt by shadermap.py --build in %.0f s' % (why, time.time() - t0)
    print(line, file=sys.stderr)
    return [line]


def collect(path=None, build=None, stamp=None):
    notes = []
    if path is None or build is not None:
        notes = refresh(path or diff_path(), build or run_build, stamp or current_stamp)
    path = path or diff_path()
    try:
        with open(path, encoding='utf-8') as f:
            d = json.load(f)
    except (OSError, ValueError) as e:
        return [], notes + ['shaderdiff: %s not read (%s): no shader rows; build it with py -I tools\\shaders\\shadermap\\shadermap.py --build' % (path, type(e).__name__)]
    return d.get('rows', []), notes + ['shaderdiff: ' + p for p in d.get('problems', [])[:3]]


def game_rows(srows, page_of):
    by = collections.OrderedDict()
    for r in srows:
        by.setdefault((r['effect'], r['stage'], r['variant'], r['hash'], r['fx_file']), []).append(r)
    out = []
    for (eff, stage, var, h, fx), rs in by.items():
        ours = '%s_%s_%s' % (eff, var, stage)
        picked = rs[0].get('picked')
        site = next((r['site'] for r in rs if r.get('site')), 0)
        page = page_of(site) if site else '(no page)'
        if page == '(no page)':
            page = SHADER_PAGE if picked is not False else UNPICKED_PAGE
        for verdict, sel in (('DIFFERS', [r for r in rs if r['check'] != 'REG-UNREAD']), ('UNREAD', [r for r in rs if r['check'] == 'REG-UNREAD'])):
            if not sel:
                continue
            ex = [{'what': 'register' if r['check'] in ('REG-UNREAD', 'REG-EXTRA') else r['what'], 'label': '%s %s' % (r['check'], r.get('setter') or ''),
                   'game': r['game'], 'ours': r['ours'], 'n': 1} for r in sel]
            if verdict == 'UNREAD':
                ex = ex[:MAX_UNREAD]
            row = {'verdict': verdict, 'page': page, 'ours': ours, 'file': fx, 'game': '-', 'rel': '', 'src': 'shaderdiff', 'family': 'shader', 'ours_rank': 10,
                   'n_diff': len(ex), 'n_same': 0, 'n_unset': 0, 'tools': ['shaderdiff'], 'what': ex[0]['what'], 'game_val': 'shader %s: %s' % (h, ex[0]['game']),
                   'ours_val': ex[0]['ours'], 'detail': '%d shader-level difference(s) of %s against game %s%s' % (len(ex), ours, h, '' if picked is not False else ' (not picked by the model draw)'),
                   'unit': None, 'examples': ex, 'gname': 'shader ' + h}
            if verdict == 'UNREAD':
                row['what'], row['n_same'] = 'field', 0
            out.append(row)
    return out
