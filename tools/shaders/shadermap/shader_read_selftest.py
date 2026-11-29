r"""SHADERREAD2 selftest: the tool reading (shader_tool_read.py) and the family sheet pieces (shader_families.py) on INVENTED groups; no game data is read.

    py -I tools\shaders\shadermap\shader_read_selftest.py [--plant a|b|c|d]      exit 0 all hold, 1 a twin failed
--plant a: the system rule picks the first page of several (a rule, not a reading); b: confidence is not capped; c: the rerun appends instead of replacing;
d: the delta table drops the sampler difference."""
import os
import sqlite3
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
import shader_families as sf  # noqa: E402
import shader_groups as sgp  # noqa: E402
import shader_tool_read as tr  # noqa: E402


def group(gid, stage='PS', pages=('render100_textures',), binds=('yFoo T0 Normal p0 ps',), variant='base', floats=(1, 2), tex=(), dwords=100, picked=True, n=1, effect='yFoo'):
    f = {'type': stage, 'float': list(floats), 'dynamic': False, 'tex': list(tex), 'vfetch': [], 'interp_written': 3, 'color_targets': 1, 'writes_depth': False,
         'kills': False, 'memexport': 0, 'dwords': dwords, 'picked': picked}
    return {'gid': gid, 'stage': stage, 'gnum': gid, 'effect': effect, 'n': n, 'lead': '%016X' % (0xABC000 + gid), 'lines': {}, 'f': f,
            'ctab': [('g_f4Tint', 'float4', 1, 1), ('g_f4Fade', 'float4', 2, 1), ('g_mSampBase', 'sampler', 0, 1), ('g_mSampMask', 'sampler', 4, 1)],
            'binds': list(binds), 'variant': variant, 'pages': list(pages), 'picked': picked}


def run(plant):
    res = []

    def twin(name, ok):
        res.append((name, ok))
    one = tr.reading(group(1, pages=('render100_textures',), tex=[{'fc': 0, 'dim': 1}]))
    two = tr.reading(group(2, pages=('render100_textures', 'render100_targets_post'), tex=[{'fc': 0, 'dim': 1}]))
    if plant == 'a':
        two['system'] = 'render100_textures'
    twin('system: exactly one page -> that page', one['system'] == 'render100_textures')
    twin('system: several pages -> unknown, the because names why', two['system'] == 'unknown' and 'system stays unknown' in two['because'])
    none = tr.reading(group(3, pages=(), binds=(), variant=''))
    twin('no bind, no variant, no page -> low and unknown', none['confidence'] == 'low' and none['system'] == 'unknown')
    conf = one['confidence'] if plant != 'b' else 'high'
    twin('confidence is medium at most', conf in ('medium', 'low') and conf == 'medium')
    twin('the reading names constants and samplers by ctab name, never a register run only',
         'g_f4Tint' in one['purpose'] and 'g_f4Fade' in one['purpose'] and 'g_mSampBase' in one['purpose'] and one['purpose'].count('|') == 0)
    twin('the because names the facts used', 'bind line' in one['because'] and 'ours line' in one['because'] and 'ctab' in one['because'])
    with tempfile.TemporaryDirectory() as d:
        db = os.path.join(d, 'shader_read.s1.db')
        groups = {1: group(1), 2: group(2, pages=('render100_textures', 'render100_targets_post'))}
        for _ in range(2):
            if plant == 'c' and _ == 1:
                import qread
                qread.store(tr.answer_text(groups), tr.BATCH, tr.MODEL, db)
            else:
                n, by_conf, by_sys = tr.store_all(groups, db)
        c = sqlite3.connect(db)
        rows = c.execute('select count(*), count(distinct unit_id), min(model), max(model) from unit_read').fetchone()
        c.close()
    twin('rerun is idempotent: 2 groups stored twice = 2 rows, model tool', rows == (2, 2, 'tool', 'tool'))
    # family pieces
    rep, other = group(10, tex=[{'fc': 0, 'dim': 1}, {'fc': 4, 'dim': 1}], floats=(1, 2), dwords=120), group(11, tex=[{'fc': 0, 'dim': 1}], floats=(1,), dwords=90, variant='plain', picked=False)
    row = sf.delta_row(other, rep)
    if plant == 'd':
        row = row.replace('g_mSampMask', '')
    twin('delta row: the dropped sampler and constant are named, with the dword change', 'tf4[g_mSampMask]' in row and '-g_f4Fade' in row and '90 dw (rep 120)' in row and 'ours plain' in row)
    twin('delta row: identical facts say so', 'same facts as the representative' in sf.delta_row(group(12, tex=rep['f']['tex'], floats=(1, 2), dwords=120), rep))
    gs = {10: rep, 11: other, 12: group(12, picked=True, n=5)}
    twin('representative: the picked group with the most shaders', sf.representative(gs, [10, 11, 12]) == 12)
    xex = group(20, effect='_xex_image')
    xex['ctab'] = [('inFlags', 'sampler', 1, 1)]
    xex2 = group(21, effect='_xex_image')
    xex2['ctab'] = [('cDim', 'float4', 2, 1)]
    twin('family key: a container splits by its first sampler / constant, an effect does not', sgp.family_key(xex) == '_xex_image:inFlags' and sgp.family_key(xex2) == '_xex_image:cDim' and sgp.family_key(rep) == 'yFoo')
    fails = 0
    for name, ok in res:
        fails += not ok
        print('%-4s %s' % ('ok' if ok else 'FAIL', name))
    return 1 if fails else 0


if __name__ == '__main__':
    p = sys.argv[sys.argv.index('--plant') + 1] if '--plant' in sys.argv else ''
    sys.exit(run(p))
