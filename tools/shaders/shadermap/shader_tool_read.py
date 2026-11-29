r"""SHADERREAD2 item 1: the MECHANICAL READING of every shader group, made by the tool from the sheet's own facts and stored openly in the shader store.

    py -I tools\shaders\shadermap\shader_tool_read.py [--db PATH] [--dry]      store one reading per group (idempotent: the group's earlier `tool` rows are replaced)

Why: most of what a group sheet asks a labeller for (effect, technique, variant, constants, samplers, interpolants, kill, pages) is already a FACT on the sheet, so
writing it as prose is a script's job. Eight of nine labelling batches did exactly that with a gen.py of their own and then edited answers past the guard. Here the tool
does it once, labelled as what it is: model `tool`, batch `shader_tool`, confidence never above medium, `because:` naming the facts used. The model readings (family
sheets, shader_families.py) are for what a tool cannot say: what the shader computes, and what it looks like.

A reading holds ONLY facts the sheet and facts.json carry: <stage> of <effect>, the variant of ours that stands in (and its flag words), the CTAB constants and samplers
read by name, interpolants / outputs, kill, depth, the passes' technique names, picked. No listing text, no guess of purpose.
  confidence  medium when the group has a bind AND our variant AND (constants or samplers) -- else low. Never high.
  system      the group's `pages:` line when it names exactly ONE page; several pages = `unknown` (the code that feeds the constants is spread over them; picking one
              would be a rule, and the first of an alphabetical list is no reading); no bind or no page = `unknown`. The `because:` names the pages.
  rerun       model `tool`, batch `shader_tool` rows are deleted first, so a second run stores the same 894 rows (qreadbest ranks `tool` below every model reading)
Stored through qread.store (the store's own path; the template / pages guard is for model answers and would rightly call a tool's output a template)."""
import argparse
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools', 'q'))
import shader_groups as sgp  # noqa: E402

BATCH = 'shader_tool'
MODEL = 'tool'
NAME_CAP = 14
DB_NAME = 'shader_read.s1.db'


def cap(items, n=NAME_CAP):
    items = list(items)
    return ', '.join(items[:n]) + (' (+%d more)' % (len(items) - n) if len(items) > n else '')


def reading(g):
    """-> dict(purpose, confidence, because, missing, system) of one group, from facts only"""
    f, st = g['f'], g['stage']
    names, samp = sgp.names_read(g), sgp.samplers_read(g)
    bits = ['%s of %s (group %d, %d shader%s)' % (st, g['effect'], g['gnum'], g['n'], '' if g['n'] == 1 else 's')]
    tech = sgp.techniques(g)
    bits.append('bound by %d pass%s%s' % (len(g['binds']), '' if len(g['binds']) == 1 else 'es', ' (technique ' + cap(tech, 4) + ')' if tech else '') if g['binds'] else 'no pass binds it')
    if g['variant']:
        bits.append('our stand-in variant %s (flag words: %s)' % (g['variant'], ' '.join(g['variant'].split('_'))))
    else:
        bits.append('no variant of ours names it')
    bits.append('reads %d constant%s: %s' % (len(names), '' if len(names) == 1 else 's', cap(names)) if names else 'reads no float constants')
    if samp:
        bits.append('fetches %s' % cap(samp, 8))
    if st == 'VS':
        vf = sorted({v['fc'] for v in f.get('vfetch', ())})
        bits.append('vertex fetch constants %s; writes interpolant mask %#x' % (' '.join(map(str, vf)) or 'none', f.get('interp_written', 0)))
    else:
        bits.append('colour target mask %#x, depth write %s, kill %s' % (f.get('color_targets', 0), 'yes' if f.get('writes_depth') else 'no', 'yes' if f.get('kills') else 'no'))
    if f.get('memexport'):
        bits.append('memory export %#x' % f['memexport'])
    bits.append('%d dwords' % f.get('dwords', 0))
    bits.append('picked by the model draw: %s' % {True: 'yes', False: 'no', None: 'unknown'}[g['picked']])
    used = ['facts.json (reads / tex / interp / outputs)']
    if g['binds']:
        used.append('the bind line (effect / technique / pass)')
    if g['variant']:
        used.append('the ours line (variant name)')
    if g['ctab']:
        used.append('the ctab (constant and sampler names)')
    if g['pages']:
        used.append('the pages line (%s)' % ', '.join(g['pages']))
    ok = bool(g['binds']) and bool(g['variant']) and bool(names or samp)
    system = g['pages'][0] if len(g['pages']) == 1 else 'unknown'
    return {'purpose': '; '.join(bits).replace('|', '/'), 'confidence': 'medium' if ok else 'low', 'system': system,
            'because': 'mechanical reading by the tool from: ' + ', '.join(used) + ('; the pages line names %d pages so system stays unknown' % len(g['pages']) if len(g['pages']) > 1 else ''),
            'missing': 'what the shader computes and what it looks like: needs a model reading of its family sheet'}


def answer_text(groups):
    out = []
    for gid in sorted(groups):
        r = reading(groups[gid])
        out.append('## G%04d\nunit: %d\npurpose: %s | confidence: %s | because: %s\nsystem: %s\nmissing: %s\nlisting needed: yes\n' % (
            gid, gid, r['purpose'], r['confidence'], r['because'], r['system'], r['missing']))
    return '\n'.join(out)


def store_all(groups, db):
    """delete the group's earlier tool rows, store the new ones; -> (rows by confidence, rows by system)"""
    import qread
    c = qread.open_rw(db)
    c.execute('delete from unit_read where model=? and batch=?', (MODEL, BATCH))
    c.commit()
    c.close()
    r = qread.store(answer_text(groups), BATCH, MODEL, db)
    if r['skipped']:
        raise SystemExit('tool readings skipped: %r' % (r['skipped'][:3],))
    c = sqlite3.connect(db)
    by_conf = dict(c.execute('select confidence,count(*) from unit_read where model=? and batch=? group by confidence', (MODEL, BATCH)))
    by_sys = dict(c.execute("select system,count(*) from unit_read where model=? and batch=? group by system", (MODEL, BATCH)))
    c.close()
    return r['parsed'], by_conf, by_sys


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--db', default=None)
    ap.add_argument('--dry', action='store_true', help='print the counts, store nothing')
    a = ap.parse_args(argv)
    od = sgp.out_dir()
    groups = sgp.load(od)
    groups = {i: g for i, g in groups.items() if not g.get('library')}      # XDKTAG: a library group (XDK decoder / XMV player) gets no reading
    db = a.db or os.path.join(os.path.dirname(od), 'harness', 'index', DB_NAME)
    if a.dry:
        import collections
        rs = [reading(g) for g in groups.values()]
        print('groups %d: confidence %s, system %s' % (len(rs), dict(collections.Counter(r['confidence'] for r in rs)), dict(collections.Counter(r['system'] for r in rs))))
        return 0
    n, by_conf, by_sys = store_all(groups, db)
    print('stored %d tool readings (model %s, batch %s) into %s' % (n, MODEL, BATCH, db))
    print('by confidence %s' % by_conf)
    print('by system %s' % dict(sorted(by_sys.items(), key=lambda kv: -kv[1])))
    return 0


if __name__ == '__main__':
    sys.exit(main())
