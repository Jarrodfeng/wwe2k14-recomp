r"""Selftest of the sheet-labeller templating guard (S111 READGUARD): py -I tools\q\qreadguard_selftest.py   (exit 0 = every case held; 0 game runs)

Planted batches: an address cutoff (the first units all `menus`), boilerplate becauses with a page nothing backs, a render100_* page on a
save-data object are each refused; honest batches pass: a diverse one, one with honest `unknown`s sharing one because, a family run that the
sheet backs (a re-page batch), a long run of near-identical purposes, a batch of `new family:` blocks (passes, with a NOTE). The twin
(WWE_QREADGUARD_PLANT=off, child run) must let the cutoff batch through. When read.s2.db holds the stored batches unpaged3_* and reread2_*
(main checkout) the per-store verdicts are printed; unpaged3_03's first store (the address cutoff) must be refused.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadguard as G  # noqa: E402

fails = []


def ok(cond, what):
    print('  %s %s' % ('ok  ' if cond else 'FAIL', what))
    if not cond:
        fails.append(what)


WORDS = ['alpha beta gamma', 'delta epsilon zeta', 'eta theta iota', 'kappa lambda mu', 'nu xi omicron', 'pi rho sigma', 'tau upsilon phi', 'chi psi omega']


def blk(i, **kw):
    b = {'unit_id': 1000 + i, 'purpose': ' '.join('w%d%s' % (i, c) for c in 'abcde'), 'confidence': 'medium',
         'because': 'fact %s number %d on the sheet' % (WORDS[(i * 5) % 8], i), 'system': 'engine', 'system_raw': 'engine'}
    b.update(kw)
    if 'system' in kw and 'system_raw' not in kw:
        b['system_raw'] = kw['system']
    return b


def honest(n=40):
    pages = ['engine', 'menus', 'pose', 'audio', 'ui', 'render100_draw_record']
    out = [blk(i, system=pages[(i * 7 + i // 3) % 6]) for i in range(n)]
    for b in out:
        if b['system'].startswith('render100_'):
            b['purpose'] += ' draws a card'
    return out


def cutoff():
    return [blk(i, system='menus' if i < 30 else 'engine') for i in range(40)]


def boiler():
    return [blk(i, because='see the sheet', system=['menus', 'pose', 'audio', 'ui'][i % 4]) for i in range(40)]


def render_misfit():
    b = honest()
    b[5] = blk(5, system='render100_d3d_device_0', purpose='save data object holding a profile record', because='vslot setter of fields')
    return b


def unknowns():
    return [blk(i, system='unknown', because='nothing on the sheet names a page') for i in range(40)]


def repage():
    """a run of one page, per-unit evidence kept OUTSIDE the text: the sheet (tool-recorded membership) backs every block"""
    return [blk(i, system='create_superstar' if i < 30 else 'engine') for i in range(40)]


def family_run():
    """40 units on one page whose purposes are one family (near-identical words): not a cutoff"""
    return [blk(i, system='create_superstar' if i < 30 else 'engine', purpose='sets a float field of the per-thread record %d' % i) for i in range(40)]


def newfam():
    return [blk(i, system='', system_raw='new family: crowd cheer synthesizer') for i in range(40)]


def rules(blocks, sheet=None, members=None):
    return sorted({r[0] for r in G.refusals(blocks, sheet, members={} if members is None else members)})


def main():
    if len(sys.argv) > 1 and sys.argv[1] == '--child-cutoff':
        refused, lines = G.check(cutoff())
        print('\n'.join(lines))
        return 1 if refused else 0
    print('planted batches')
    ok(rules(honest()) == [], 'a diverse honest batch passes: %s' % G.summary(honest()))
    ok(rules(cutoff()) == ['step'], 'an address cutoff (30 units in a row on menus, nothing backing them) is refused by step: %s' % rules(cutoff()))
    ok(rules(boiler()) == ['boiler'], 'identical `because:` plus unbacked pages is refused by boiler: %s' % rules(boiler()))
    ok(rules(render_misfit()) == ['render'], 'a save-data object on render100_d3d_device_0 is refused by render: %s' % rules(render_misfit()))
    rmb = render_misfit()
    mem = {b['system']: {b['unit_id']} for b in rmb if b.get('system', '').startswith('render100_')}
    ok(rules(rmb, members=mem) == [], 'the same blocks pass when a page build recorded each unit as a member of the page it names (D3D device setters: r100unread_10)')
    other = {p: {u + 99999 for u in us} for p, us in mem.items()}
    ok(rules(rmb, members=other) == ['render'], 'membership of OTHER units does not exempt a block')
    ok(rules(unknowns()) == [], 'honest unknowns sharing one because are exempt')
    sheet = {1000 + i: {'create_superstar' if i < 30 else 'engine'} for i in range(40)}
    ok(rules(repage()) == ['step'] and rules(repage(), sheet) == [], 'a one-page run is a cutoff on its own and passes when the sheet / page membership backs each unit')
    ok(rules(family_run()) == [], 'a long run of near-identical purposes is one family, not a cutoff')
    ok(rules(cutoff()[:6]) == [], 'under %d named blocks is not measured by step / boiler' % G.MIN_BLOCKS)
    t = [b for b in cutoff()]
    t[0]['unit_id'] = t[1]['unit_id']
    ok(len(G.dedupe(t)) == 39, 'a unit answered twice in one file counts once')
    refused, lines = G.check(newfam())
    ok(not refused and any('NOTE' in x and 'new family' in x for x in lines), 'a batch of `new family:` blocks passes, with a NOTE: %s' % lines[-1][:70])
    ok(not any('NOTE' in x for x in G.check(honest())[1]), 'no new-family note on an honest batch')
    blocks, _, _ = qread.parse_answer('## 7\nunit: 7\npurpose: p | confidence: low | because: b\nsystem: new family: crowd cheer\n')
    ok(blocks and blocks[0]['system'] == 'family_crowd_cheer' and blocks[0]['system_raw'] == 'new family: crowd cheer', 'qread.parse_answer keeps the whole system value (system_raw); a new family is stored as family_<slug>')
    ok(not G.is_named(blocks[0]), 'a family_<slug> block names no existing page (no rule counts it)')
    r = subprocess.run([sys.executable, '-I', os.path.abspath(__file__), '--child-cutoff'], capture_output=True, text=True, env=dict(os.environ))
    ok(r.returncode == 1 and 'REFUSED (step' in r.stdout and 'Nothing stored' in r.stdout, 'child run, guard on: cutoff refused (exit 1), reason and "Nothing stored" printed')
    env = dict(os.environ, WWE_QREADGUARD_PLANT='off')
    r = subprocess.run([sys.executable, '-I', os.path.abspath(__file__), '--child-cutoff'], capture_output=True, text=True, env=env)
    ok(r.returncode == 0 and 'guard OFF' in r.stdout, 'twin (rule removed): the cutoff batch goes through')
    # SHEETGPU: rule (c) with the corrected D3D count: a render100_* block whose unit's only layer-window calls are dropped ones (memset thunk) is refused
    rb = [blk(1, system='render100_draw_record', purpose='submit draw to the GPU', because='the sheet lists a D3D call')]
    ok(not G.render_misfits(rb) and G.render_misfits(rb, {1001: 0}) == rb, 'rule c: draw words pass; the same block on a unit with 0 real D3D calls (only the memset thunk) is refused (the twin without the count passes)')
    ok(not G.render_misfits(rb, {1002: 0}), 'rule c: a unit that is not in the 0-real-calls map is unchanged')
    print('stored batches (%s)' % qread.READ_DB)
    if not os.path.exists(qread.READ_DB):
        print('  (read.s2.db absent: skipped)')
    else:
        sh = G.sheet_systems()
        st = G.stored_batches(['unpaged3_', 'reread2_'])
        for (b, w), blocks in sorted(st.items()):
            refused, lines = G.check(blocks, sh)
            print('  %-12s %s  %s' % (b, w, 'WOULD REFUSE ' + ','.join(sorted(r[0] for r in G.refusals(blocks, sh))) if refused else 'passes'))
        first = sorted(k for k in st if k[0] == 'unpaged3_03')
        if first:
            ok(G.check(st[first[0]], sh)[0], 'unpaged3_03 first store (the address cutoff to menus) is refused')
        else:
            print('  (unpaged3_03 not stored here: skipped)')
    print('FAILED %d' % len(fails) if fails else 'all held')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
