r"""SHADERREAD2 item 2: the FAMILY SHEETS for model reading. One sheet per effect family (the 894 groups grouped by the effect of their header; a container with no effect,
`_xex_image`, splits by the shader's first sampler / constant name so the video decoder set is one family). Offline, 0 game runs, nothing but out\ written.

    py -I tools\shaders\shadermap\shader_families.py [--build]      out\shadermap\families\F####.txt, index.tsv, batch.txt, batch_list_NN (tools\q\qbatches.py)

A family sheet holds, per stage (VS / PS) the family has:
  the REPRESENTATIVE group: the most-picked, then the largest (shaders in the group), then the longest; its facts (the group sheet's own lines) and its slim listing
  (mnemonic, destination, sources with CTAB names; capped at LISTING_BYTES per representative, the cap says how many lines were left out), and
  a DELTA table: one row per other group of that stage, from facts.json alone (no listing): the textures / constants it adds or drops against the representative
  (by name), interpolants, outputs, kill, depth, dwords, our variant, techniques, picked.
The family sheet's unit is FAMILY_UNIT_BASE (10000) + the family number: F0007 is unit 10007. Its `pages:` line is the union of its groups' pages: the guard
(qreadshader.py) lets a named render100_* system be one of those. Listing text lives ONLY under out\ (rule 1; tools\shaders\shadermap\listing_lint.py).
The question the sheet asks is in .claude\agents\shader-labeller.md; the tool-made facts the labeller does not have to retype are the tool readings (shader_tool_read.py)."""
import argparse
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
import shader_groups as sgp  # noqa: E402
import shader_sheet as ss  # noqa: E402

FAMILY_UNIT_BASE = 10000
LISTING_BYTES = 14000
ROW_KEYS = ('bind', 'ctab', 'reads', 'tex', 'vfetch', 'interp', 'shape', 'picked', 'ours', 'setters', 'diff', 'pages')


def families(groups):
    """-> [(family key, [gid])] sorted by key (the family number is the 1-based position)"""
    fam = collections.defaultdict(list)
    for gid, g in sorted(groups.items()):
        fam[sgp.family_key(g)].append(gid)
    return sorted(fam.items())


def representative(groups, gids):
    """the most-picked, then largest (shaders in the group), then longest group: the delta table is read against it"""
    return max(gids, key=lambda i: (groups[i]['picked'] is True, groups[i]['n'], groups[i]['f'].get('dwords', 0), -i))


def reg_names(g):
    return set(sgp.names_of_regs(g['f'].get('float', ()), g['ctab']))


def delta_row(g, rep):
    f, r = g['f'], rep['f']
    d = []
    st, rt = sgp.sampler_names(g), sgp.sampler_names(rep)
    add = ['tf%d[%s] %s' % (k[0], st[k], k[1]) for k in sorted(set(st) - set(rt))]
    drop = ['tf%d[%s] %s' % (k[0], rt[k], k[1]) for k in sorted(set(rt) - set(st))]
    if add or drop:
        d.append('textures ' + ' '.join(['+' + a.replace(' ', ':') for a in add] + ['-' + a.replace(' ', ':') for a in drop]))
    ra, rb = reg_names(g), reg_names(rep)
    if ra != rb:
        d.append('constants ' + ' '.join(['+' + x for x in sorted(ra - rb)] + ['-' + x for x in sorted(rb - ra)]))
    vf, rv = sorted({v['fc'] for v in f.get('vfetch', ())}), sorted({v['fc'] for v in r.get('vfetch', ())})
    if vf != rv:
        d.append('vertex fetch fc %s (rep %s)' % (vf, rv))
    if f.get('interp_written') != r.get('interp_written'):
        d.append('interpolant mask %#x (rep %#x)' % (f.get('interp_written', 0), r.get('interp_written', 0)))
    if f.get('color_targets') != r.get('color_targets'):
        d.append('colour mask %#x (rep %#x)' % (f.get('color_targets', 0), r.get('color_targets', 0)))
    for k, nm in (('kills', 'kill'), ('writes_depth', 'depth write'), ('memexport', 'memexport')):
        if bool(f.get(k)) != bool(r.get(k)):
            d.append('%s %s (rep %s)' % (nm, 'yes' if f.get(k) else 'no', 'yes' if r.get(k) else 'no'))
    if f.get('dwords') != r.get('dwords'):
        d.append('%d dw (rep %d)' % (f.get('dwords', 0), r.get('dwords', 0)))
    head = 'G%04d %s n=%d ours %s | tech %s | picked %s | ' % (g['gid'], g['lead'][:8], g['n'], g['variant'] or '-', ','.join(sgp.techniques(g)[:3]) or 'none',
                                                              {True: 'yes', False: 'no', None: '?'}[g['picked']])
    return head + ('; '.join(d) or 'same facts as the representative')


def rep_block(groups, gid, od):
    g = groups[gid]
    out = ['== %s representative G%04d  (group %d, %d shader%s, lead %s, %d dw)' % (g['stage'], gid, g['gnum'], g['n'], '' if g['n'] == 1 else 's', g['lead'], g['f'].get('dwords', 0))]
    for k in ROW_KEYS:
        if k in g['lines']:
            out.append('%s: %s' % (k, g['lines'][k]))
    lst = open(os.path.join(od, 'listing', g['lead'] + '.txt'), encoding='utf-8', errors='replace').read()
    sl = ss.slim(lst, g['ctab'])
    kept, used = [], 0
    for ln in sl:
        b = len(ln.encode('utf-8')) + 1
        if used + b > LISTING_BYTES:
            break
        kept.append(ln)
        used += b
    out.append('listing (slim; %d of %d lines%s):' % (len(kept), len(sl), '' if len(kept) == len(sl) else ', the rest is in out\\shadermap\\listing\\%s.txt' % g['lead']))
    out += kept
    return out


def family_sheet(num, key, gids, groups, od):
    pages = sorted({p for i in gids for p in groups[i]['pages']})
    by_stage = {s: [i for i in gids if groups[i]['stage'] == s] for s in ('VS', 'PS')}
    techs = []
    for i in gids:
        for t in sgp.techniques(groups[i]):
            if t not in techs:
                techs.append(t)
    head = ['F%04d  family %s  unit %d  %s' % (num, key, FAMILY_UNIT_BASE + num, '  '.join('%s %d groups (%d shaders)' % (s, len(v), sum(groups[i]['n'] for i in v)) for s, v in by_stage.items() if v)),
            'pages: ' + (', '.join(pages) or '(none)'),
            'techniques: ' + (', '.join(techs[:24]) + (' ...(+%d)' % (len(techs) - 24) if len(techs) > 24 else '') or '(no pass binds the family)'),
            'groups: ' + ' '.join('G%04d' % i for i in gids)]
    body = []
    for s in ('VS', 'PS'):
        ids = by_stage[s]
        if not ids:
            continue
        rep = representative(groups, ids)
        body += rep_block(groups, rep, od)
        others = [i for i in ids if i != rep]
        body.append('== %s variants against G%04d (%d)' % (s, rep, len(others)))
        body += [delta_row(groups[i], groups[rep]) for i in others] or ['(the representative is the only %s group)' % s]
    return '\n'.join(head + body) + '\n'


def build(od=None):
    od = od or sgp.out_dir()
    groups = sgp.load(od)
    fdir = os.path.join(od, 'families')
    os.makedirs(fdir, exist_ok=True)
    for fn in os.listdir(fdir):
        os.remove(os.path.join(fdir, fn))
    rows, index, sizes = [], [], []
    import shader_library
    table = shader_library.read_table(od)
    game, libs = shader_library.split(families(groups), table['gids'])         # XDKTAG: the unit numbers stay the position in the whole list
    with open(os.path.join(fdir, shader_library.LIBRARY_TSV), 'w', encoding='utf-8', newline='\n') as lf:
        lf.write('family\tunit\tkey\tgroups\tshaders\tevidence\n' + ''.join('%d\t%d\t%s\t%d\t%d\t%s\n' % (
            n, FAMILY_UNIT_BASE + n, k, len(g), sum(groups[i]['n'] for i in g), shader_library.evidence(table, g)) for n, k, g in libs))
    for num, key, gids in game:
        text = family_sheet(num, key, gids, groups, od)
        fn = 'F%04d.txt' % num
        open(os.path.join(fdir, fn), 'w', encoding='utf-8', newline='\n').write(text)
        nb = len(text.encode('utf-8'))
        sizes.append(nb)
        rows.append(('%s\tunit %d\t%s' % (fn, FAMILY_UNIT_BASE + num, key), nb))
        index.append('%d\t%d\t%s\t%d' % (num, FAMILY_UNIT_BASE + num, key, len(gids)))
    open(os.path.join(fdir, 'index.tsv'), 'w', encoding='utf-8', newline='\n').write('family\tunit\tkey\tgroups\n' + '\n'.join(index) + '\n')
    open(os.path.join(fdir, 'batch.txt'), 'w', encoding='utf-8', newline='\n').write(''.join(r[0] + '\n' for r in rows))
    import qbatches
    lists = qbatches.write_lists(fdir, rows)
    sz = sorted(sizes)
    print('families %d (+ %d library, listed apart in %s) (groups %d), sheet bytes min/median/max %d/%d/%d, total %d; batches %d: %s' % (
        len(rows), len(libs), shader_library.LIBRARY_TSV, len(groups), sz[0], sz[len(sz) // 2], sz[-1], sum(sz), len(lists),
        ' '.join('%d sheets/%d B' % (len(b), sum(n for _l, n in b)) for b in qbatches.split(rows))))
    return 0


def main(argv=None):
    argparse.ArgumentParser(description=__doc__.split('\n')[0]).parse_known_args(argv)
    return build()


if __name__ == '__main__':
    sys.exit(main())
