#!/usr/bin/env python3
r"""SHADERMAP: the GATHER step of mapping the game's shaders (S111; docs\research\s111\SHADERMAP.md). Offline, 0 game runs.

    py -I tools\shaders\shadermap\shadermap.py --build      every distinct game shader: the SDK's ucode analysis (shader_facts.exe), the effect / technique / pass
                                                            binding (effect_table), our variant's SPIR-V read set (spv_reads), the CPU setters (qfxjoin), then
                                                            facts.json, diff.json, one fact sheet per group, and the batch lists (tools\q\qbatches.py when present)
    py -I tools\shaders\shadermap\shadermap.py --sheet HASH|G<id>   print one sheet

Build the exe first: tools\shaders\shadermap\build_facts.ps1 (a host tool; the SDK's own objects, tools\env.ps1's toolchain).
The exe lives in out\tools\shadermap\ (kept by the session-end tidy); out\shadermap\ is scratch: tools\q\qshaderdiff.py runs --build again when diff.json is
missing or its `inputs` stamp (shader_gather.input_stamp) is not the current one.
RULE 1: everything game-derived (listings, facts, sheets, batch lists, diff.json) is written under out\shadermap\ of the MAIN checkout (gitignored) and nowhere else;
tools\shaders\shadermap\listing_lint.py (a lint row) fails a tracked file that holds listing-shaped lines. SHEET_MAX_BYTES (a sheet's size) is in shader_sheet.py;
the batch size is the shared splitter's (qbatches), not a constant here."""
import collections
import glob
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import shader_compare as sc  # noqa: E402
import shader_gather as sg  # noqa: E402
import shader_library  # noqa: E402
import shader_sheet as ss  # noqa: E402

REPO = sg.REPO
sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
FX_DIR = os.path.join(REPO, 'src', 'renderer', 'shaders', 'fx')
OUT = sg.OUT
SHEET_MAX_BYTES = ss.SHEET_MAX_BYTES
STAGE = {'vertex': 'VS', 'fragment': 'PS'}


def fx_index(only):
    """hash -> [(effect, stage, variant, fx file)] for the hashes in `only`"""
    idx = collections.defaultdict(list)
    for fn in sorted(glob.glob(os.path.join(FX_DIR, '*.fx.json'))):
        d = json.load(open(fn, encoding='utf-8'))
        for stage in ('vertex', 'fragment'):
            for v in d.get(stage, []):
                for h in v.get('hashes', []):
                    if int(h, 16) in only:
                        idx[int(h, 16)].append((d['effect'], stage, v['name'], fn))
    return idx


def swap_files(hashes):
    """the swap-era files of src\\scene / src\\post that cite a game shader hash in a comment"""
    out = collections.defaultdict(list)
    pat = re.compile(r'\b[0-9A-F]{16}\b')
    for sub in ('scene', 'post'):
        for dp, _dn, fns in os.walk(os.path.join(REPO, 'src', sub)):
            for f in fns:
                try:
                    t = open(os.path.join(dp, f), encoding='utf-8', errors='replace').read()
                except OSError:
                    continue
                for m in set(pat.findall(t)):
                    if int(m, 16) in hashes:
                        out[int(m, 16)].append(os.path.relpath(os.path.join(dp, f), REPO).replace('\\', '/'))
    return out


def bindings(shaders):
    """hash -> ['<effect> T<i> <technique> p<pass> <stage>' ...] from the player's effect files (effect_table.load_all)"""
    import effect_table
    res = effect_table.load_all()
    bind = collections.defaultdict(list)
    for e in res.values():
        for t in e['techniques']:
            for p in t['passes']:
                for side, nm in (('vs', 'vs'), ('ps', 'ps')):
                    s = p[side]
                    if s:
                        txt = '%s T%d %s p%d %s' % (e['effect'], t['index'], t['name'], p['pass'], nm)
                        h = int(s['hash'], 16)
                        if txt not in bind[h]:
                            bind[h].append(txt)
    return bind


def xdk_fields(rec):
    """facts.json fields of the XDKTAG tag: `xex` = the image blobs (offset, debug name, library); `library` only for a shader no game effect names"""
    if not rec.get('blobs'):
        return {}
    d = {'xex': rec['blobs']}
    lib = shader_library.library_only(rec['blobs'], rec['effects'])
    if lib:
        d['library'] = lib
    return d


def ours_text(r):
    sm = ' '.join('tf%s %s x%d%s' % (k, v['kind'], v['fetches'], ' in a loop' if v.get('in_loop') else '') for k, v in sorted(r['samplers'].items(), key=lambda kv: int(kv[0])))
    return 'float %s | samplers %s | in %s out %s%s%s' % (ss.ranges(r['floats']), sm or '-', r['inputs'], r['outputs'], ' depth' if r['depth'] else '', ' kill' if r['kill'] else '')


def build(args):
    t0 = time.time()
    if not os.path.exists(sg.EXE):
        print('shader_facts.exe is missing: run tools\\shaders\\shadermap\\build_facts.ps1 first', file=sys.stderr)
        return 2
    import spv_reads
    import qfxjoin
    import q as Q
    stamp = sg.input_stamp()          # before reading anything: an input edited during the build makes the next q gamediff rebuild again
    shaders = sg.enumerate_shaders()
    print('enumerated %d shaders, %.0f s' % (len(shaders), time.time() - t0))
    facts = sg.run_facts(shaders)
    of, groups = sg.groups_of(shaders)
    libt = shader_library.library_table(shaders, of, groups)       # XDKTAG: the XDK's own shaders in the XEX image are not game shaders
    libh = {r['hash'] for r in libt['shaders']}
    hashes = {k[1] for k in shaders}
    fxi = fx_index(hashes)
    bind = bindings(shaders)
    swap = swap_files(hashes)
    con = Q.connect(Q.DB)
    k = qfxjoin.collect(con)
    rows_by = collections.defaultdict(list)
    for r in k.rows:
        rows_by[(r['effect'], r['stage'])].append(r)

    def row_of(effect, stage, reg):
        for r in rows_by.get((effect, stage), ()):
            if r['reg'] <= reg < r['reg'] + max(r['count'], 1):
                return r
        return None
    # ours: the read set of every variant that names a game hash (cached per variant)
    reads = {}
    problems = []
    for h, vs in fxi.items():
        for eff, stage, var, fn in vs:
            kk = (fn, stage, var)
            if kk not in reads:
                try:
                    r = spv_reads.reads(fn, stage, var)
                    r['samplers'] = {str(a): b for a, b in r['samplers'].items()}
                    reads[kk] = r
                except Exception as e:  # noqa: BLE001 - one variant that does not compile is a problem line, not the end of the map
                    problems.append('%s %s %s: %s: %s' % (os.path.basename(fn), stage, var, type(e).__name__, str(e)[:160]))
    print('read sets of %d variants (%d did not compile), %.0f s' % (len(reads), len(problems), time.time() - t0))
    picked, ours_t, setters, sites, diff_rows = {}, {}, {}, {}, []
    listing_dir = os.path.join(OUT, 'listing')
    tfc = {}
    for key, f in facts.items():
        h = key[1]
        lst = open(os.path.join(listing_dir, '%016X.txt' % h), encoding='utf-8', errors='replace').read()
        tfc[key] = ss.tf_counts(lst)
        dead = ss.dead_const_reads(lst)
        rec = shaders[key]
        pk = None
        for eff, stage, var, fn in fxi.get(h, ()):
            r = reads.get((fn, stage, var))
            if r is None:
                continue
            ours_t.setdefault(h, []).append('%s/%s/%s %s' % (eff, var, STAGE[stage], ours_text(r)))
            nm = '%s_%s_%s' % (eff, var, stage)
            ps = (k.passes or {}).get(eff, {}).get(nm)
            if ps is not None and k.flags:
                ok = bool(ps & qfxjoin.reachable_passes(eff, k.flags))
                pk = ok if pk is None else (pk or ok)
            for d in sc.rows_for(h, eff, stage, var, os.path.relpath(fn, REPO).replace('\\', '/'), f, r, rec['ctab'], bool(rec['lits']), tfc[key], None, dead):
                diff_rows.append(d)
        picked[key] = pk
        st = []
        for r in f['float'][:64]:
            for eff in sorted(rec['effects'] | {e for e, *_ in fxi.get(h, ())}):
                row = row_of(eff, f['type'].lower(), r)
                if row:
                    g = row['game_rows'][0] if row['game_rows'] else {}
                    st.append('c%d %s %s ours %s%s' % (r, row['field'], row['game'], row['ours'], ' DIFF' if row['diff'] else ''))
                    for gr in row['game_rows']:
                        if gr.get('site'):
                            sites.setdefault(key, []).append(int(gr['site'], 16))
                    break
        setters[key] = st
    n_all = len(diff_rows)
    diff_rows = shader_library.drop_rows(diff_rows, libh)
    by_hash = {}
    for d in diff_rows:
        d['site'] = None
        by_hash.setdefault((d['hash']), []).append(d)
    # the page of a row = the unit of a CPU setter of the register (when qfxjoin names one)
    pager = None
    try:
        import qourspages
        pager = qourspages.Pager.real()
    except Exception as e:  # noqa: BLE001
        problems.append('pages: %s' % str(e)[:120])
    pages = {}
    for key, ad in sites.items():
        if pager and ad:
            c = pager.count(sorted(set(ad))[:24])
            pages[key] = ', '.join(str(p) for p in sorted(c)[:4])
    key_of = {'%016X' % x[1]: x for x in facts}
    for d in diff_rows:
        key = key_of.get(d['hash'])
        d['picked'] = picked.get(key)
        if d['check'] in ('REG-UNREAD', 'REG-EXTRA') and key:
            row = row_of(d['effect'], 'vs' if d['stage'] == 'vertex' else 'ps', d['reg'])
            if row:
                d['setter'] = '%s %s' % (row['field'], row['game'])
                for gr in row['game_rows']:
                    if gr.get('site'):
                        d['site'] = int(gr['site'], 16)
                        break
    diff_txt = {}
    for key in facts:
        ds = by_hash.get('%016X' % key[1], [])
        diff_txt[key] = ['%s %s' % (d['check'], d['game'] if d['check'] != 'REG-EXTRA' else d['ours']) for d in ds][:6]
    ctx = {'shaders': shaders, 'facts': facts, 'bind': bind, 'ours': ours_t, 'setters': setters, 'diff': diff_txt, 'pages': pages,
           'listing_dir': listing_dir, 'swap': swap, 'picked': picked}
    sdir = os.path.join(OUT, 'sheets')
    os.makedirs(sdir, exist_ok=True)
    for f in glob.glob(os.path.join(sdir, '*')):
        os.remove(f)
    sizes, refused, gsize = [], [], {}
    for gid, g in sorted(groups.items()):
        try:
            text = ss.make_sheet(gid, g, ctx)
        except ss.SheetTooBig as e:
            refused.append('G%04d %s' % (gid, e))
            continue
        open(os.path.join(sdir, 'G%04d.txt' % gid), 'w', encoding='utf-8', newline='\n').write(text)
        sizes.append(len(text.encode('utf-8')))
        gsize[gid] = sizes[-1]
    # facts.json: numbers and names only, no microcode
    fj = {}
    for key, f in facts.items():
        fj['%016X' % key[1]] = dict(f, group=of[key], effects=sorted(shaders[key]['effects']), pacs=sorted(shaders[key]['pacs']), literals=len(shaders[key]['lits']),
                                    ctab=shaders[key]['ctab'], picked=picked.get(key), tfetch=tfc[key], **xdk_fields(shaders[key]))
    json.dump(fj, open(os.path.join(OUT, 'facts.json'), 'w', encoding='utf-8'), separators=(',', ':'))
    shader_library.write_table(OUT, libt)
    cls = collections.Counter(d['check'] for d in diff_rows)
    dpath = os.path.join(OUT, 'diff.json')
    with open(dpath + '.tmp', 'w', encoding='utf-8') as fh:
        json.dump({'built': time.strftime('%Y-%m-%d %H:%M:%S'), 'inputs': stamp, 'rows': diff_rows, 'problems': problems, 'by_check': dict(cls)}, fh, separators=(',', ':'))
    os.replace(dpath + '.tmp', dpath)      # a q gamediff reading it meanwhile sees the old file or the new one, never half
    nb = write_batches(sdir, {g: n for g, n in gsize.items() if g not in set(libt['gids'])})      # a library group is not a group to label
    sz = sorted(sizes)
    print('shaders %d, groups %d, sheets %d (refused %d), bytes min/median/max %d/%d/%d, batches %s' % (
        len(shaders), len(groups), len(sizes), len(refused), sz[0], sz[len(sz) // 2], sz[-1], nb))
    print('diff rows %d: %s' % (len(diff_rows), ', '.join('%s %d' % kv for kv in sorted(cls.items()))))
    print('library (XDKTAG): %d shaders in %d groups, %s; diff rows dropped %d of %d' % (
        len(libt['shaders']), len(libt['gids']), dict(collections.Counter(r['lib'] for r in libt['shaders'])), n_all - len(diff_rows), n_all))
    for x in refused[:5] + problems[:5]:
        print('  note:', x)
    print('done %.0f s' % (time.time() - t0))
    return 0


def write_batches(sdir, sizes):
    """the batch lists by the shared splitter (tools\\q\\qbatches.py write_lists(outdir, rows), rows = [(line, nbytes)]; first tab column = the sheet file)"""
    import qbatches
    rows = [('G%04d.txt\t%d' % (g, g), n) for g, n in sorted(sizes.items())]
    return len(qbatches.write_lists(sdir, rows))


def show(arg):
    sdir = os.path.join(OUT, 'sheets')
    if re.fullmatch(r'G\d+', arg):
        p = os.path.join(sdir, 'G%04d.txt' % int(arg[1:]))
    else:
        h = int(arg, 16)
        fj = json.load(open(os.path.join(OUT, 'facts.json'), encoding='utf-8'))
        p = os.path.join(sdir, 'G%04d.txt' % fj['%016X' % h]['group'])
    print(open(p, encoding='utf-8').read())
    return 0


def main(argv=None):
    a = list(sys.argv[1:] if argv is None else argv)
    if a[:1] == ['--build']:
        return build(a[1:])
    if a[:1] == ['--sheet'] and len(a) == 2:
        return show(a[1])
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main())
