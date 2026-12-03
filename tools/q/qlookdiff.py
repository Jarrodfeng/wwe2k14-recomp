r"""q fact kind `diff` (S112 SHAPE-LOOK): the look-difference rows of `q gamediff` as library chunks, so a "drawn with the wrong look" symptom's words
(an object, effect, material, arena piece) reach the pairs where OUR draw departs from the game's.

    py -I tools\q\qlookdiff.py --selftest
    py -I tools\q\qlookdiff.py --refind --expect NAME [--top N] WORDS..   (the re-find proof on the real library index: FAILS when the index holds no
                                                                            diff chunk or NAME is not in the top N; `q fact` itself exits 0 on "no match")

The source is out\harness\index\gamediff.s1.json, the cache `q gamediff` writes (tools\q\qgamediff.py compute). It is READ as it stands, never rebuilt here
(a full gamediff run takes minutes: `py tools\q\q.py gamediff` refreshes it, and q fact re-indexes when the file changes; each chunk names the cache's time).

One chunk per lead row (DIFFERS / UNREAD / MISSING): our function and file, the game function with its db name, unit, system and stored purpose (qdrops.Join,
the join the drop sites use), the page and the differing fields / lanes / effects (one line per example group). The code names are also written split
(RimLightDepth -> rim light depth, yCh_skin -> skin) so a plain symptom word matches them. SAME / CANNOT-COMPARE rows say nothing differs and are left out.
"""
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

LEAD = ('DIFFERS', 'UNREAD', 'MISSING')
MAX_EX = 12          # example lines of one chunk (a row keeps up to 40 groups; `q gamediff --json` prints them all)
ADDR = re.compile(r'(?:sub_|0x)([0-9A-Fa-f]{8})')


def split_names(s):
    """the words inside code names (camelCase, snake_case, a::b, paths, dotted lanes), lowercase, 3+ letters, each once"""
    s = re.sub(r'([a-z0-9])([A-Z])', r'\1 \2', s or '')
    s = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1 \2', s)
    out = []
    for w in re.split(r'[^A-Za-z0-9]+', s):
        w = w.lower()
        if len(w) >= 3 and not w.isdigit() and w not in out:
            out.append(w)
    return ' '.join(out)


def _game(join, game):
    m = ADDR.search(game or '')
    if not m or join is None:
        return None
    try:
        return join.info(int(m.group(1), 16))
    except Exception:   # noqa: BLE001 - a row without its game name is still a row
        return None


def row_chunk(r, join=None, built=''):
    """one gamediff lead row -> (heading, line, [lines])"""
    g = _game(join, r.get('game'))
    gname = (g or {}).get('name') or r.get('gname') or ''
    head = 'look diff %s %s vs %s' % (r['verdict'], r.get('ours') or '(none)', r.get('game') or '-')
    body = ['%s %s (%s) vs game %s%s [page %s, rank %s]: %s; %s' % (r['verdict'], r.get('ours') or '(none)', r.get('file') or 'no file of ours',
                                                                     r.get('game') or '-', ' ' + gname if gname else '', r.get('page'), r.get('rank'),
                                                                     r.get('what') or '-', (r.get('detail') or '')[:240])]
    if g and (g.get('unit') is not None or g.get('purpose')):
        body.append('game unit %s %s: %s' % (g.get('unit'), ', '.join(g.get('systems') or [g.get('system') or '']), g.get('purpose') or ''))
    elif r.get('verdict') == 'MISSING':
        body.append('game unit %s: %s' % (r.get('unit'), (r.get('game_val') or '')[:200]))
    for e in (r.get('examples') or [])[:MAX_EX]:
        eff = e.get('effect') or ''
        body.append('  %s %s%s: game %s, ours %s%s%s' % (e.get('what') or '', e.get('label') or '-', ' (' + eff + ')' if eff else '', str(e.get('game'))[:90],
                                                          str(e.get('ours'))[:90], ' x%d' % e['n'] if e.get('n', 1) > 1 else '',
                                                          ' at ' + e['at'] if e.get('at') else ''))
    if len(r.get('examples') or []) > MAX_EX:
        body.append('  + %d more groups: py tools\\q\\q.py gamediff --json (row ours %s)' % (len(r['examples']) - MAX_EX, r.get('ours')))
    words = ' '.join([r.get('ours') or '', r.get('file') or '', gname, r.get('page') or '', r.get('family') or ''] +
                     [str(e.get('label') or '') + ' ' + str(e.get('effect') or '') for e in (r.get('examples') or [])])
    body.append('words: ' + split_names(words))
    body.append('source: q gamediff cache %s; tools %s' % (built, ','.join(r.get('tools') or [])))
    return head, 0, body


def fact_chunks(path):
    """q fact kind `diff`: [(heading, line, [lines])], one per lead row of the gamediff cache"""
    try:
        with open(path, encoding='utf-8') as f:
            d = json.load(f)
        built = time.strftime('%Y-%m-%d %H:%M', time.localtime(os.path.getmtime(path)))
    except (OSError, ValueError) as e:
        print(f'q fact: WARNING cannot read {path} ({e}): left out of the index', file=sys.stderr)
        return []
    try:
        import qdrops
        join = qdrops.Join()
    except Exception as e:   # noqa: BLE001 - the rows still index without the game names
        print(f'q fact: WARNING no game-name join for the diff rows ({e!r})', file=sys.stderr)
        join = None
    return [row_chunk(r, join, built) for r in d.get('rows', []) if r.get('verdict') in LEAD]


def refind_verdict(n_chunks, headings, expect, top, source):
    """-> (exit code, line): the re-find passes only when the index holds diff chunks AND `expect` is in one of the first `top` headings"""
    if not n_chunks:
        return 1, 'refind FAIL: the library index holds no diff chunk (source %s is absent or has no lead row): nothing was searched' % source
    rank = next((i for i, h in enumerate(headings[:top], 1) if expect in h), None)
    if rank is None:
        return 1, 'refind FAIL: %s is not in the top %d of %d diff chunks' % (expect, top, n_chunks)
    return 0, 'refind PASS: %s at rank %d of %d diff chunks' % (expect, rank, n_chunks)


def refind(argv):
    """S112 SHAPE-LOOK review: the re-find as a proof that cannot pass empty (q fact's real index and search, kind diff)"""
    import argparse
    ap = argparse.ArgumentParser(prog='qlookdiff.py --refind')
    ap.add_argument('words', nargs='+')
    ap.add_argument('--expect', required=True, help='text the heading of a top hit must hold (e.g. rdr_scene::ResolveChar)')
    ap.add_argument('--top', type=int, default=3)
    a = ap.parse_args(argv)
    import qfact
    source = os.path.join(qfact.ROOT, next(p for k, p, _w in qfact.SOURCES if k == 'diff'))
    con, _info = qfact.connect()
    n = con.execute("SELECT COUNT(*) FROM chunks WHERE kind = 'diff'").fetchone()[0]
    heads = [h['heading'] for h in qfact.search(con, a.words, a.top, 'diff')['hits']] if n else []
    for i, h in enumerate(heads, 1):
        print('%d. %s' % (i, h))
    code, line = refind_verdict(n, heads, a.expect, a.top, source)
    print(line)
    return code


def selftest():
    fails = []

    def check(name, ok, info=''):
        if not ok:
            fails.append(name)
            print('FAIL %s %s' % (name, info))
    check('split: scope and camel case', split_names('rdr_scene::ResolveChar') == 'rdr scene resolve char', split_names('rdr_scene::ResolveChar'))
    check('split: a lane and an effect', split_names('RimLightDepth.w yCh_skin') == 'rim light depth skin', split_names('RimLightDepth.w yCh_skin'))
    check('split: each word once', split_names('yCh_cloth yCh_cloth_flex') == 'cloth flex', split_names('yCh_cloth yCh_cloth_flex'))
    r = {'verdict': 'DIFFERS', 'ours': 'rdr_scene::ResolveChar', 'file': 'src/renderer_scene/char_effects.cpp', 'game': 'sub_82BAAEE8', 'page': 'textures',
         'rank': 1, 'what': 'constant', 'detail': '1 differing of 2 compared', 'family': 'all', 'tools': ['exprdiff'],
         'examples': [{'what': 'constant', 'label': 'RimLightDepth.w', 'game': 'code:g', 'ours': '0', 'effect': 'yCh_skin', 'n': 2, 'at': 'x.cpp:1'}]}
    h, _l, b = row_chunk(r, None, 'T')
    check('heading', h == 'look diff DIFFERS rdr_scene::ResolveChar vs sub_82BAAEE8', h)
    check('first line', b[0].startswith('DIFFERS rdr_scene::ResolveChar (src/renderer_scene/char_effects.cpp) vs game sub_82BAAEE8 [page textures, rank 1]'), b[0])
    check('example line', '  constant RimLightDepth.w (yCh_skin): game code:g, ours 0 x2 at x.cpp:1' in b, b)
    check('split words', any(x.startswith('words: ') and 'rim light depth' in x and ' skin' in x for x in b), b)
    check('source line', b[-1] == 'source: q gamediff cache T; tools exprdiff', b[-1])
    many = dict(r, examples=[dict(r['examples'][0], label='L%d' % i) for i in range(MAX_EX + 3)])
    _h, _l, b2 = row_chunk(many, None, 'T')
    check('cap: the cut names the call', any('+ 3 more groups: py tools\\q\\q.py gamediff --json' in x for x in b2), b2)
    import tempfile
    with tempfile.TemporaryDirectory() as td:
        p = os.path.join(td, 'gamediff.s1.json')
        with open(p, 'w', encoding='utf-8') as f:
            json.dump({'rows': [r, dict(r, verdict='SAME'), dict(r, verdict='CANNOT-COMPARE'), dict(r, verdict='UNREAD', ours='x::Y')]}, f)
        got = fact_chunks(p)
        check('only lead rows are chunks (twin: SAME / CANNOT-COMPARE are not)', [c[0].split()[2] for c in got] == ['DIFFERS', 'UNREAD'], [c[0] for c in got])
        check('a missing cache is no chunk, not a failure', fact_chunks(os.path.join(td, 'none.json')) == [])
    hs = ['look diff DIFFERS a::B vs -', 'look diff DIFFERS rdr_scene::ResolveChar vs sub_82BAAEE8', 'x', 'y']
    check('refind: no diff chunk fails (twin: the empty index that printed "no match" and passed)', refind_verdict(0, [], 'rdr_scene::ResolveChar', 3, 'S')[0] == 1)
    check('refind: the name in the top N passes', refind_verdict(4, hs, 'rdr_scene::ResolveChar', 3, 'S') == (0, 'refind PASS: rdr_scene::ResolveChar at rank 2 of 4 diff chunks'))
    check('refind: the name below the top N fails (twin)', refind_verdict(4, hs, 'rdr_scene::ResolveChar', 1, 'S')[0] == 1)
    check('refind: a name in no hit fails (twin)', refind_verdict(4, hs, 'rdr_scene::Other', 3, 'S')[0] == 1)
    print('qlookdiff selftest: %s' % ('FAIL %d' % len(fails) if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    if sys.argv[1:2] == ['--refind']:
        sys.exit(refind(sys.argv[2:]))
    sys.exit(selftest() if sys.argv[1:] == ['--selftest'] else 2)
