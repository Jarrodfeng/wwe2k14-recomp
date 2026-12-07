r"""S111 TOOLBATCH1: every cache a q tool writes under out\harness\index must key on a stamp of the CODE that builds it (a hash of the builder module(s): tools\q\qcodestamp.py,
qoursmap.code_stamp, qdecomp._code_sha, qpach DEPS), not only on a hand-bumped SCHEMA / VERSION: a builder edited and the number forgotten leaves a stale cache that answers
wrongly (S111 PAIRMEAN: qpairs_rel.VERSION was hand-bumped for the same reason).

The CACHES table below names each cache, its builder module(s), how it is keyed, and (kind 'code') the text that proves the builder keys on its code. The lint:
  FAIL  a 'code' cache whose builder no longer holds its proof text (the stamp was taken out);
  FAIL  a 'hand' cache (keyed on a number / the inputs only) that tools\lint\qcache_known.txt does not list (a NEW hand-bumped cache); a listed name that is no cache or is now 'code'
  FAIL  a tools\q module that writes a pickle / json / sqlite file under the index folder and is in no table row (a new cache: add its row, with its stamp)
  INFO  the known hand-keyed caches (the debt; each is a heavy rebuild, its builder module also holds query code: the fix is a builder-only module to stamp)

  py -I tools\lint\qcache_lint.py --root . [--list]     --selftest (planted twins)       0 game runs."""
import argparse
import os
import re
import sys

CODE, HAND, STORE = 'code', 'hand', 'store'
# (cache name, files, builder modules (tools\q), kind, proof regex in builder[0] (code) / how it is keyed (hand, store))
CACHES = [
    ('oursmap_*.pkl', 'out\\harness\\index\\oursmap_<kind>.p<N>.pkl', ['qoursmap.py'], CODE, r'def code_stamp\('),
    ('pach.s1.json', 'pach.s1.json', ['qpach.py'], CODE, r'DEPS\s*='),
    ('decomp/*.json', 'decomp\\<addr>.<sha>.v<N>.<code>.json', ['qdecomp.py'], CODE, r'_code_sha\(\)\[:10\]'),
    ('slice/*.json', 'slice\\<addr>.<sha>.v<N>.<code>.json', ['qslice.py'], CODE, r'code_sha\(\)\[:10\]'),
    ('slice/*.dec.bin', 'slice\\<addr>.<sha>.v<N>.<code>.dec.bin', ['qsrcfast.py'], CODE, r"qcodestamp\.stamp\('qsrcfast\.py'\)"),   # S112 QOBJFAST: the decoded facts (the slice key + this module's stamp in the header)
    ('gstate.<key>.json', 'gstate.<key>.json', ['qgstate.py'], CODE, r'qdecomp\._code_sha\(\)'),
    ('pairs.s3.db', 'pairs.s<SCHEMA>.db', ['qpairs.py', 'qpairs_rel.py'], CODE, r'qcodestamp\.stamp\('),
    ('ours.s1.db', 'ours.s<SCHEMA>.db', ['qoursdb.py', 'qoursclass.py'], CODE, r'qcodestamp\.stamp\('),
    ('rjoin.s1.json', 'rjoin.s1.json', ['qrjoin.py'], CODE, r'qcodestamp\.stamp\('),
    ('gamediff.s1.json', 'gamediff.s1.json', ['qgamediff.py'], CODE, r'qcodeclosure\.stamp\('),
    ('oursfor_reads.json', 'oursfor_reads.json', ['qoursfor.py'], CODE, r'qcodestamp\.stamp\('),
    ('structs.s1.pkl', 'structs.s1.pkl', ['qfieldjoin.py'], CODE, r"qcodeclosure\.stamp\('qfieldstructs\.py'\)"),   # S112 QLOOKFAST
    ('ours_fields.s1.pkl', 'ours_fields.s1.pkl', ['qfieldjoin.py'], CODE, r"qcodeclosure\.stamp\('qfieldjoin\.py'\)"),   # S112 QLOOKFAST
    ('qanswer_oursfor.s1.json', 'qanswer_oursfor.s1.json', ['qanswer_game.py'], CODE, r'qcodestamp\.stamp\('),
    ('qtools_cache.pkl', 'qtools_cache.pkl', ['qtools.py'], CODE, r'qcodestamp\.stamp\('),
    ('android_files.json', 'android_files.json', ['qx5.py'], CODE, r'qcodestamp\.stamp\('),
    ('order.s2.json', 'order.s<VERSION>.json', ['qorder.py'], CODE, r'qcodestamp\.stamp\('),
    ('fact.db', 'fact.db', ['qfact.py'], CODE, r'qcodestamp\.stamp\('),
    ('route.s1.db', 'route.s1.db', ['qroute.py'], CODE, r'qcodestamp\.stamp\('),
    ('xdk.s1.db', 'xdk.s1.db', ['qxdk.py'], CODE, r'def code_stamp\('),
    ('flow.s1.*.db', 'flow.s<VERSION>.<stamp>.db', ['qflow_db.py'], CODE, r'def stamp\('),
    ('flow_census.*.json', 'flow_census.<fingerprint>.<stamp>.json', ['qflow_census_lint.py'], CODE, r'qcodestamp\.stamp\('),
    ('coverage.s1.pkl', 'coverage.s1.pkl', ['qreadcoverage.py'], CODE, r'qcodestamp\.stamp\('),
    ('computed.s2.db', 'computed.s<VERSION>.db', ['qcomputed.py'], HAND, 'VERSION (the file name) + the listing fingerprint (qx7._fingerprint)'),
    ('index.db', 'index.db', ['build_index.py'], HAND, 'SCHEMA_VERSION + index_key (the image and generated\\ inputs)'),
    ('fields.s2.db', 'fields.s<SCHEMA>.db', ['build_fields.py'], HAND, 'SCHEMA (the file name) + the codegen signature'),
    ('asset.s6.db', 'asset.s<SCHEMA>.db', ['qasset.py', 'qasset_cov.py', 'qasset_mods.py'], HAND, 'SCHEMA (the file name) + pac stat walk'),
    ('sdk.s6.db', 'sdk.s<SCHEMA>.db', ['qsdk.py'], HAND, 'SCHEMA (the file name) + file stats'),
    ('fnfacts.s1.db', 'fnfacts.s<SCHEMA>.db', ['qfnfacts.py'], HAND, 'SCHEMA + input stamps'),
    ('feedseen.s2.db', 'feedseen.s2.db', ['qfeedseen.py'], HAND, 'SCHEMA + input stamps'),
    ('names.s2.db', 'names.s2.db', ['qnames.py'], HAND, 'SCHEMA (the file name) + index.db stamp'),
    ('seen.s1.*.db', 'seen.s1.<stamp>.db', ['qseen.py'], HAND, 'SCHEMA + the vcall table\'s rule stamp (the file name) + input stamps'),
    ('stores.s2.db', 'stores.s<SCHEMA>.db', ['qstores.py'], HAND, "SCHEMA + build_fields.signature"),
    ('units.s1.db', 'units.s1.db', ['qunits.py'], HAND, 'SCHEMA (the file name) + input stamps'),
    ('lib.s1.db', 'lib.s1.db', ['qlib.py'], HAND, 'SCHEMA (the file name) + input stamps'),
    ('pattern.s1.db', 'pattern.s1.db', ['qpattern.py', 'qpattern_rules2.py'], HAND, 'SCHEMA (the file name) + input stamps'),
    ('read.s2.db', 'read.s2.db', ['qread.py'], HAND, 'SCHEMA (the file name)'),
    ('sort.s1.db', 'sort.s1.db', ['qsort.py'], HAND, 'SCHEMA (the file name) + input stamps (sha1 of the other indexes)'),
    ('vcall.s4.*.db', 'vcall.s<VERSION>.<stamp>.db', ['qx7.py'], HAND, 'VERSION + the class pass stamp (the file name) + codegen fingerprint'),
    ('hostmap.*.db', 'hostmap.<size>.<mtime>.db', ['qhostmap.py'], HAND, 'the linker map\'s size + mtime'),
    ('menu.json', 'menu.json', ['qmenu.py'], HAND, 'the index files it reads'),
    ('qconst/*.json', 'qconst\\...', ['qconst.py'], HAND, 'VERSION + the generated files\' sha1'),
    ('oursbridge_feed.s1.json', 'oursbridge_feed.s<SCHEMA>.json', ['qoursfeedtab.py'], CODE, r'qcodestamp\.stamp\('),
    ('screens_ids.json', 'screens_ids.json', ['qscreens_ids.py'], CODE, r'qcodestamp\.stamp\('),
    ('screens_input.s1.json', 'screens_input.s1.json', ['qscreens_input_src.py'], CODE, r'qcodestamp\.stamp\('),
    ('screens_classes.s1.*.json', 'screens_classes.s1.<checkout hash>.json', ['qscreens_classes.py'], CODE, r'qcodestamp\.stamp\('),   # S114 LODGE review: the input-class view (tree inputs + class table key + this stamp)
    ('consumers.s1.*.json', 'consumers.s1.<seen|static>.json', ['qreadrole_cons.py'], CODE, r'qcodestamp\.stamp\('),
    ('effect_passes.<h>.json', 'effect_passes.<repo hash>.json', ['qfxjoin.py'], HAND, '_passes_key: the files\' mtimes'),
    ('effect_rstates.<h>.json', 'effect_rstates.<repo hash>.json', ['qostate.py'], HAND, '_passes_key + the module path (not its text)'),
    ('variant_rows*.json', 'variant_rows[_edit].<repo hash>.json', ['qvariantdiff.py'], HAND, '_key: the files\' mtimes'),
    ('shaderreads/*.json', 'out\\harness\\shaderreads\\<hash>.json', ['qshader.py'], HAND, 'SCHEMA + the shader hash'),
    ('field_strides.json', 'field_strides.json', ['qfield_strides.py'], STORE, 'recorded answers of `q struct`, not derived from code (a store)'),
    ('drops.s1.json', 'drops.s1.json', ['qdrops.py'], CODE, r'qcodestamp\.stamp\('),   # S112 DROPS: the drop-site index (our src stat walk + this stamp)
    ('gates.s1.json', 'gates.s1.json', ['qgates.py'], CODE, r'qcodestamp\.stamp\('),   # S112 SHAPE-ONLYIN: the settings-gate index (index.db stamp + this stamp + match_types.md mtime)
    ('branches.s1.json', 'branches.s1.json', ['qbranches.py'], CODE, r'qcodestamp\.stamp\('),   # S112 BRANCHES: per-function effect rows (qbranches / qlisting / qdecomp / qdecomp_phi code stamp)
    ('creates.s1.json', 'creates.s1.json', ['qcreatescale.py'], CODE, r'qcodestamp\.stamp\(\*CODE_FILES\)'),   # S112 SHAPE-CREATE: one row per model create (qcreatescale / qslice / qdecomp code stamp + index meta + the ours files read)
    ('clocks.s1.json', 'clocks.s1.json', ['qclocks.py'], CODE, r'qcodestamp\.stamp\('),   # S112 SHAPE-TIMING: the clock-site index (our src stat walk + this stamp)
    ('camcuts.s1.json', 'camcuts.s1.json', ['qcamcuts.py'], CODE, r'qcodestamp\.stamp\('),   # S112 CAMIDX: the camera-cut index (qcamcuts + yanm / image_names / pac code stamp + a stat of every pac read and the guest image)
    ('elemwrites.s1.json', 'elemwrites.s1.json', ['qelem.py'], CODE, r'qcodestamp\.stamp\('),   # S112 QELEMWRITES: element run-time layout word writes (qelem / qbranches / qlisting / qdecomp / qreach code stamp + the field index signature)
    ('sound.s1.json', 'sound.s1.json', ['qsound.py'], CODE, r'qcodestamp\.stamp\('),   # S112 QSOUND: sound scenes + Wwise event actions (sound.pac / pck stamps + qsound / pac / wwise reader code stamp)
    ('baseoff.s1.json', 'baseoff.s1.json', ['qbaseoff.py'], CODE, r'qcodestamp\.stamp\('),   # S112 QBASEOFF: per function read, its rows through a derived base + offset (qbaseoff / qdecomp code stamp + build_fields.signature of generated\)
    ('jobs.s1.json', 'jobs.s1.json', ['qjobs.py'], CODE, r'qcodestamp\.stamp\('),   # S112 QJOBTHREAD: the job index of `q thread` (qjobs / qdecomp / qcallargs / qslice code stamp + index.db / image.bin size and mtime)
    ('content.s1.pkl', 'content.s1.pkl', ['qcontent.py'], CODE, r"qcodestamp\.stamp\('qcontent\.py'\)"),   # S115 QTAIL: the sha1 of each input file, memoised on (path, size, mtime)
    ('qcodeclosure.s1.pkl', 'qcodeclosure.s1.pkl', ['qcodeclosure.py'], CODE, r"qcodestamp\.stamp\('qcodeclosure\.py'\)"),   # S115 QTAIL: each q module's import parse, keyed on its bytes
    ('rangemem.s1.db', 'rangemem.s1.db', ['qrangeidx.py'], CODE, r"qcodeclosure\.stamp\('qrangeidx\.py'\)"),   # S115 QTAIL2: q range's per-function load / store / call index (index.db codegen + image + this closure)
    ('movie.s1.json', 'movie.s<CACHE_SCHEMA>.json', ['qmovie_data.py'], CODE, r"qcodestamp\.stamp\('qmovie_data\.py'\)"),   # S115 QMOVIE: q movie's sections (each keyed on its source files' size + mtime) under this module's stamp
]
# tools\q modules that write under the index folder as a PART of a cache above (their own file name is no cache), or whose write is no cache
NOT_CACHE = {
    'qpublish.py': 'the publish / attempt record of index.db (tools\\q\\qpublish.py: a state file, not derived data)',
    'qfeed.py': 'reads fields.s2.db (the builder is build_fields)',
    'slow_replay.py': 'S115 QTAIL: the replay of the slow q calls; --cold deletes a worktree\'s own index folder, --save writes the caller\'s json',
    'q.py': 'opens index.db read-only; kicks build_index',
    'qcopier.py': 'opens index.db read-only',
    'qsheet.py': 'opens the indexes read-only',
    'qx6.py': 'opens index.db read-only',
    'qreadclaim.py': 'writes the sheet file the caller names, not an index cache',
    'qfield.py': 'reads fields.s2.db',
    'qfieldsheet.py': 'S112: reads the indexes read-only; writes the sheet + json to the caller\'s --out',
    'qfieldpass.py': 'S112: reads the indexes read-only; writes sheets to the caller\'s --out and the library store db\\fields\\NAME.json (a store, rebuilt by --store)',
    'qheldback.py': 'S112: reads the indexes read-only; writes the frozen held-back set tools\\q\\heldback_s112.json (a record, never rebuilt)',
    'qhitrate.py': 'S112: reads the indexes read-only; writes the caller\'s --json report',
    'qreadcheck.py': 'S112 READCHECK: reads the indexes read-only (fields.s2.db mode=ro, the branches store); writes the --all-pages report out\\readcheck\\PREFIX.json (or --out), never read back',
}
WRITE = re.compile(r'pickle\.dump|json\.dump\(|sqlite3\.connect\((?![^\n]*mode=ro)|gzip\.open\(.*[\'"]w|open\((?!os\.devnull)[^)]*[\'"]w[bt]?[\'"]')
INDEX_TOK = re.compile(r"harness['\"]\s*,\s*['\"]index|\bIDX\b|INDEX_DIR|CACHE_DIR|\bidx_dir\b|index_db_dir")


def read(root, rel):
    try:
        with open(os.path.join(root, rel), encoding='utf-8', errors='replace') as f:
            return f.read()
    except OSError:
        return None


def known(root):
    out = {}
    txt = read(root, 'tools/lint/qcache_known.txt') or ''
    for ln in txt.splitlines():
        ln = ln.strip()
        if ln and not ln.startswith('#'):
            name, _, why = ln.partition('|')
            out[name.strip()] = why.strip()
    return out


def lint(root, caches=None, known_names=None, qdir=None):
    """-> (fails, infos)"""
    caches = CACHES if caches is None else caches
    kn = known(root) if known_names is None else known_names
    qdir = qdir or os.path.join(root, 'tools', 'q')
    fails, infos = [], []
    names = {c[0] for c in caches}
    mods = set()
    for name, files, builders, kind, proof in caches:
        mods.update(builders)
        for b in builders:
            if not os.path.isfile(os.path.join(qdir, b)):
                fails.append('FAIL %s: builder tools\\q\\%s does not exist (the table is stale)' % (name, b))
        if kind == CODE:
            txt = read(qdir, builders[0]) or ''
            if not re.search(proof, txt):
                fails.append('FAIL %s: builder %s no longer holds its code stamp (%s): the cache is keyed on a number only' % (name, builders[0], proof))
        elif kind == HAND:
            if name not in kn:
                fails.append('FAIL %s: keyed on %s, no stamp of the code that builds it (%s): add `qcodestamp.stamp(...)` of the builder modules to its key '
                             '(tools\\q\\qcodestamp.py), or list it in tools\\lint\\qcache_known.txt with the reason' % (name, proof, ', '.join(builders)))
            else:
                infos.append('known %s: %s (%s)' % (name, proof, kn[name]))
    for name in kn:
        if name not in names or next(c for c in caches if c[0] == name)[3] != HAND:
            fails.append('FAIL qcache_known.txt lists %s: it is no hand-keyed cache of the table now (remove the line)' % name)
    try:
        listing = sorted(os.listdir(qdir))
    except OSError:
        listing = []
    for fn in listing:
        if not fn.endswith('.py') or fn.endswith('_selftest.py') or fn in mods or fn in NOT_CACHE:
            continue
        txt = read(qdir, fn) or ''
        if WRITE.search(txt) and INDEX_TOK.search(txt):
            fails.append('FAIL tools\\q\\%s writes a pickle / json / sqlite file under the index folder and is in no row of qcache_lint.CACHES: add its cache with its '
                         'code stamp (qcodestamp.stamp), or, if it is no cache, to NOT_CACHE with the reason' % fn)
    return fails, infos


def selftest():
    import shutil
    import tempfile
    bad = []
    d = tempfile.mkdtemp(prefix='qcache_')
    try:
        q = os.path.join(d, 'tools', 'q')
        os.makedirs(q)
        os.makedirs(os.path.join(d, 'tools', 'lint'))
        with open(os.path.join(q, 'qa.py'), 'w') as f:
            f.write('import qcodestamp\nK = qcodestamp.stamp("qa.py")\n')
        with open(os.path.join(q, 'qb.py'), 'w') as f:
            f.write('SCHEMA = 3\n')
        with open(os.path.join(q, 'qnew.py'), 'w') as f:
            f.write('import pickle\nIDX = "x"\npickle.dump({}, open(IDX, "wb"))\n')
        table = [('a', 'a.pkl', ['qa.py'], CODE, r'qcodestamp\.stamp\('), ('b', 'b.db', ['qb.py'], HAND, 'SCHEMA')]
        f, i = lint(d, table, {'b': 'debt'})
        if not any('qnew.py' in x for x in f):
            bad.append('an unregistered cache writer must FAIL: %s' % f)
        if any(x.startswith('FAIL a') or x.startswith('FAIL b') for x in f) or len(i) != 1:
            bad.append('a stamped and a listed hand cache must not FAIL: %s %s' % (f, i))
        f, i = lint(d, table, {})
        if not any(x.startswith('FAIL b:') for x in f):
            bad.append('a hand-keyed cache not in the known list must FAIL: %s' % f)
        with open(os.path.join(q, 'qa.py'), 'w') as fh:
            fh.write('K = 1\n')   # the stamp taken out
        f, i = lint(d, table, {'b': 'debt'})
        if not any(x.startswith('FAIL a:') for x in f):
            bad.append('a code cache whose stamp is gone must FAIL: %s' % f)
        f, i = lint(d, [table[0]], {'b': 'debt'})
        if not any('lists b' in x for x in f):
            bad.append('a stale known line must FAIL: %s' % f)
    finally:
        shutil.rmtree(d, ignore_errors=True)
    for b in bad:
        print('FAIL selftest: ' + b)
    print('qcache selftest: %s' % ('FAIL' if bad else 'ok'))
    return 1 if bad else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default='.')
    ap.add_argument('--list', action='store_true', help='each cache, its builder, how it is keyed')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    root = os.path.abspath(a.root)
    if not os.path.isdir(os.path.join(root, 'tools', 'q')):
        print('qcache_lint: could not run: no tools\\q under %s' % root)
        return 2
    if a.list:
        for name, files, builders, kind, proof in CACHES:
            print('%-26s %-5s builder %-34s keyed: %s' % (name, kind, ', '.join(builders), proof if kind != CODE else 'a code stamp (%s)' % proof))
    fails, infos = lint(root)
    for x in fails:
        print(x)
    if a.list:
        for x in infos:
            print('INFO ' + x)
    print('qcache_lint: %d cache(s): %d stamped on code, %d known hand-keyed (the debt), %d FAIL' % (
        len(CACHES), sum(1 for c in CACHES if c[3] == CODE), len(infos), len(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
