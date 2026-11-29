"""Selftest of qreadshadermap and of the `--db` option of `q read system / systems / store-system` (S112 lane SHADERPAGE):

  py -I tools\\q\\qreadshadermap_selftest.py       all cases (exit 0 = all pass)

A planted shadermap folder (2 effect families + a container family, 4 groups, one our-variant group, a hash that only a `members:` line names, one diff
row no group owns), a planted shader store and a planted second store: the bundle's grouping / counts / member headers, and the twins: with `--db B`
the page of B is read and stored and A is untouched; without `--db` the old store (qread.READ_DB, planted) is read. Temp files only; 0 game runs.
"""
import contextlib
import io
import json
import os
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadmembers  # noqa: E402
import qreadshader  # noqa: E402
import qreadshadermap as M  # noqa: E402
import qreadsys  # noqa: E402

fails = []


def ck(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name)
    if not ok:
        fails.append(name)
        if detail:
            print('     ' + str(detail)[:300])


def run(fn, *a):
    buf = io.StringIO()
    err = None
    code = None
    with contextlib.redirect_stdout(buf):
        try:
            code = fn(*a)
        except qread.ReadError as e:
            err = str(e)
    return code, buf.getvalue(), err


d = tempfile.mkdtemp(prefix='qsm_')
od = os.path.join(d, 'shadermap')
os.makedirs(os.path.join(od, 'families'))
os.makedirs(os.path.join(od, 'sheets'))
H = {'a': 'AAAAAAAAAAAAAAA1', 'b': 'BBBBBBBBBBBBBBB2', 'c': 'CCCCCCCCCCCCCCC3', 'd': 'DDDDDDDDDDDDDDD4', 'e': 'EEEEEEEEEEEEEEE5', 'z': 'ABCDEF0123456789'}


def sheet(gid, stage, eff, n, lead, ours, members=''):
    t = ['G%04d  %s  group %d of effect %s  %d shader(s)' % (gid, stage, gid, eff, n), 'lead %s 24 dw  pacs xex  effects %s' % (lead, eff)]
    if members:
        t.append('members: %s' % members)
    t += ['ours: ' + ours, '---', 'body line that is not read']
    with open(os.path.join(od, 'sheets', 'G%04d.txt' % gid), 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(t) + '\n')


sheet(1, 'VS', 'yCh_skin', 2, H['a'], 'yCh_skin/base/VS float - | samplers -', '%s same facts; %s same facts' % (H['b'], H['c']))
sheet(2, 'PS', 'yCh_skin', 1, H['d'], 'no fx.json variant names this hash')
sheet(3, 'PS', 'yBlur', 1, H['e'], 'yBlur/h/PS float -')
sheet(4, 'PS', '_xex_image', 1, 'FFFFFFFFFFFFFFF6', 'no fx.json variant names this hash')
for n, key, gids in ((1, 'yCh_skin', 'G0001 G0002'), (2, 'yBlur', 'G0003'), (3, '_xex_image:plain', 'G0004')):
    with open(os.path.join(od, 'families', 'F%04d.txt' % n), 'w', encoding='utf-8') as fh:
        fh.write('F%04d  family %s  unit %d  VS 1 groups (1 shaders)\npages: (none)\ntechniques: x\ngroups: %s\n== rest\n' % (n, key, 10000 + n, gids))
with open(os.path.join(od, 'facts.json'), 'w', encoding='utf-8') as fh:
    json.dump({H['a']: {'picked': True}}, fh)
ROWS = [{'hash': H['b'], 'effect': 'yCh_skin', 'stage': 'vertex', 'variant': 'base', 'fx_file': 'f.fx.json', 'picked': True, 'check': 'SAMPLER', 'what': 'sampler',
         'game': '2', 'ours': '1'},
        {'hash': H['z'], 'effect': 'yCh_skin', 'stage': 'fragment', 'variant': 'base', 'fx_file': 'f.fx.json', 'picked': True, 'check': 'KILL', 'what': 'kill',
         'game': 'y', 'ours': 'n'}]
with open(os.path.join(od, 'diff.json'), 'w', encoding='utf-8') as fh:
    json.dump({'rows': ROWS, 'problems': []}, fh)

SHADER = os.path.join(d, 'shader_read.s1.db')
OLD = os.path.join(d, 'read.s2.db')
c = qread.open_rw(SHADER)
ins = 'insert into unit_read(unit_id,purpose,confidence,because,missing,listing_needed,batch,model,when_,system,fun) values (?,?,?,?,?,?,?,?,?,?,?)'
c.execute(ins, (10001, 'FAMREAD skin material, two stages', 'medium', 'BECAUSE1', 'MISSING1', 1, 'shaderfam_01', 'm', '2026-11-29 10:00:00', 'render100_x', ''))
c.execute(ins, (10002, 'FAMREAD blur', 'high', 'BECAUSE2', 'MISSING2', 0, 'shaderfam_01', 'm', '2026-11-29 10:00:00', 'unknown', 'a fun thing'))
for gid, cf in ((1, 'medium'), (2, 'low'), (3, 'high'), (4, 'high')):
    c.execute(ins, (gid, 'TOOLBODY%d' % gid, cf, 'tb', '', 0, M.TOOL_BATCH, 'tool', '2026-11-29 09:00:00', '', ''))
c.execute(ins, (1, 'HANDBODY', 'high', 'hb', '', 0, M.HAND_BATCH, 'm', '2026-11-29 09:00:00', '', ''))
c.commit()
c.close()
qread.open_rw(OLD).close()
qread.READ_DB = OLD         # the "old store" a call without --db reads

# ---------------------------------------------------------------- the bundle
conn = qread.open_ro(SHADER)
text = M.bundle_text(conn, od)
conn.close()
ck('header: 3 families, 4 groups, 2 readings, rows 2 (1 belongs to no group)', '3 families in 3 effect kinds, 4 groups (4 tool readings, 1 hand-written' in text
   and '2 family readings stored; 2 shader gamediff rows (1 belong to no group)' in text, text[:600])
ck('kinds in order, container is video', text.index('EFFECT KIND: character') < text.index('EFFECT KIND: post') < text.index('EFFECT KIND: video'))
ck('family reading in full', all(w in text for w in ('FAMREAD skin material', 'because: BECAUSE1', 'missing: MISSING2', 'fun: a fun thing', 'listing needed: yes')))
ck('family without a reading says so', 'family reading: none stored' in text)
ck('our variant 1 of 2 groups, group named', '1 of 2 groups have a variant of ours (1 distinct: base; groups G0001)' in text)
ck('a hash named only by a members line counts for its group', 'shader gamediff rows: 1 (1 DIFFERS, 0 UNREAD)' in text)
ck('tool readings as counts, not bodies', 'tool readings: 2 of 2 groups (high 0 medium 1 low 1); hand-written group readings: 1' in text and 'TOOLBODY' not in text and 'HANDBODY' not in text)
ck('## unit headers make a member file', qreadmembers.units_in_bundle(text) == [10001, 10002, 10003])
ck('no listing words from the planted body', 'body line that is not read' not in text)
# XDKTAG: a library family (library.tsv, no F file, its group flagged library) is listed apart and is in none of the counts; a folder without the file is as before
ck('no library.tsv: no library section', 'LIBRARY, UNUSED BY THE GAME' not in text)
LIBTSV = os.path.join(od, 'families', 'library.tsv')
with open(LIBTSV, 'w', encoding='utf-8') as fh:
    fh.write('family\tunit\tkey\tgroups\tshaders\tevidence\n9\t10009\t_xex_image:cDim\t10\t13\twmv_decoder | 13 shaders | 13 blobs (13 named) | image offsets 0xd9000-0xe0000 | RangeRedV9 ...\n')
conn = qread.open_ro(SHADER)
text_lib = M.bundle_text(conn, od)
conn.close()
os.remove(LIBTSV)
ck('library family: listed apart with its evidence, counted in no header number', 'LIBRARY, UNUSED BY THE GAME  (1 families, 13 shaders' in text_lib
   and 'family F0009 (unit 10009) _xex_image:cDim: 10 groups, 13 shaders | wmv_decoder | 13 shaders' in text_lib
   and '3 families in 3 effect kinds, 4 groups' in text_lib and '1 library families (13 shaders) are listed apart' in text_lib
   and qreadmembers.units_in_bundle(text_lib) == [10001, 10002, 10003])

# ---------------------------------------------------------------- --db twins
ANS = 'ZZTWIN'
page = os.path.join(d, 'ans_b.txt')
with open(page, 'w', encoding='utf-8') as fh:
    fh.write('## system: zz_page\nexplain:\nThe %s page of the second store.\n\nfacts:\n- a twin fact | from: unit 10001 | high\nopen:\n- read the next\n' % ANS)
code, out, err = run(qreadsys.main, 'store-system', [page, '--model', 'm', '--db', SHADER])
ck('store-system --db B stores into B (NO MEMBERS exit 2, as before)', code == 2 and 'systems stored: zz_page' in out, (code, out, err))
cb = sqlite3.connect(SHADER)
ca = sqlite3.connect(OLD)
ck('B holds the page, A does not', cb.execute("select count(*) from system_read where system='zz_page'").fetchone()[0] == 1
   and ca.execute('select count(*) from system_read').fetchone()[0] == 0)
code, out, err = run(qreadsys.main, 'system', ['zz_page', '--db', SHADER])
ck('system --db B reads the page of B', code == 0 and ANS in out, (code, out[:200], err))
code, out, err = run(qreadsys.main, 'system', ['zz_page'])
ck('system without --db reads the old store (no page there)', err is not None and 'no stored page' in err, (code, out[:200], err))
code, out, err = run(qreadsys.main, 'systems', ['--db', SHADER])
ck('systems --db B lists B', code == 0 and 'zz_page' in out, out[:300])
code, out, err = run(qreadsys.main, 'systems', [])
ck('systems without --db reads the old store (nothing of B)', 'zz_page' not in out, out[:300])
bundle_file = os.path.join(d, 'bundle.txt')
qreadshader.out_dir = lambda: od          # the planted folder stands in for out\shadermap
code, out, err = run(qreadsys.main, 'system', ['shader_map', '--writer', '--db', SHADER, '--out', bundle_file])
with open(bundle_file, encoding='utf-8') as fh:
    got = fh.read()
ck('system shader_map --writer --db B writes the bundle', code == 0 and got == text and 'wrote ' in out, (code, out[:200], err))
code, out, err = run(qreadsys.main, 'store-system', [page, '--model', 'm', '--db', SHADER, '--members', 'shader_map=' + bundle_file])
cb = sqlite3.connect(SHADER)
ck('store-system --db B --members records the family units in B only', cb.execute("select count(*) from system_unit where system='shader_map'").fetchone()[0] == 3
   and sqlite3.connect(OLD).execute('select count(*) from system_unit').fetchone()[0] == 0, (code, out[:300]))
code, out, err = run(qreadsys.main, 'system', ['shader_map', '--writer'])
ck('shader_map without a shader --db is not the shader bundle (old store: no such page)', err is not None and 'EFFECT KIND' not in out, (code, out[:100], err))

print('FAIL %d: %s' % (len(fails), ', '.join(fails)) if fails else 'qreadshadermap selftest: all ok')
sys.exit(1 if fails else 0)
