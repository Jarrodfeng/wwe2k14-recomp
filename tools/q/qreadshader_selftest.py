r"""qreadshader selftest (S112 SHADERREAD2): the planted twins of the shader-store guard (tools\q\qreadshader.py).

    py -I tools\q\qreadshader_selftest.py [--plant old]       exit 0 all twins hold, 1 one failed

Fixtures (tools\q\shader_guard_fixtures\, our labelling agents' own answer text, the first 30 blocks of each, no listing line in any):
  scripted_*.md            the answer files of six labelling batches that were built by a script (gen.py per agent), then stored
  handwritten_shader_01.md the one batch that was written by hand (it is what is stored in shader_read.s1.db)
  game_*.md                three game-code labelling batches of read.s2.db (s111), in answer format
--plant old: the pre-SHADERREAD2 store check (qreadguard.check, the CPU-unit rules) stands in for the shader guard: the scripted twins must then be MISSED (exit 1)."""
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qread  # noqa: E402
import qreadguard  # noqa: E402
import qreadshader as qs  # noqa: E402

FIX = os.path.join(HERE, 'shader_guard_fixtures')
CAUGHT = ('a460', 'a4e5', 'a5d0', 'a838', 'aabb')       # the five the skeleton rule separates from the hand-written batch
LIMIT = 'a68f'                                           # the sixth: a per-family prose table, no skeleton measure separates it (qreadshader doc)


def fixture(name):
    return open(os.path.join(FIX, name), encoding='utf-8').read()


def run(plant):
    res = []

    def twin(name, ok):
        res.append((name, ok))

    def refuses(text, pages=None):
        blocks = qread.parse_answer(text)[0]
        if plant == 'old':
            return qreadguard.check(blocks)[0], ['old guard']
        if pages is None:       # isolate the template rule: every unit may name the page it names
            pages = {b['unit_id']: {b['system']} for b in blocks if b['system']}
        r, lines = qs.check(text, blocks, pages)
        return r, lines
    for k in CAUGHT:
        r, lines = refuses(fixture('scripted_%s.md' % k))
        twin('scripted %s refused (template)' % k, r and any('REFUSED (template)' in ln for ln in lines) if plant != 'old' else r)
    r, _ = refuses(fixture('scripted_%s.md' % LIMIT))
    twin('scripted %s: known limit, the skeleton rule does not claim it (score %.3f < %.2f)' % (LIMIT, qs.template_refusal(fixture('scripted_%s.md' % LIMIT))[0], qs.TEMPLATE_MAX),
         qs.template_refusal(fixture('scripted_%s.md' % LIMIT))[2] is None)
    r, lines = refuses(fixture('handwritten_shader_01.md'))
    twin('hand-written shader_01 accepted', not r)
    for g in ('match_rumble', 'create_story', 'mywwe_edit'):
        r, lines = refuses(fixture('game_%s.md' % g))
        twin('game-code batch %s accepted' % g, not r)
    # the planted switch: the same refusal with the plant off stores (the twin of the twin)
    saved = qs.PLANT
    qs.PLANT = 'off'
    r, lines = qs.check(fixture('scripted_a838.md'), qread.parse_answer(fixture('scripted_a838.md'))[0], {})
    qs.PLANT = saved
    twin('plant off: the refusal prints but does not refuse', plant == 'old' or (not r and any('would refuse' in ln for ln in lines)))
    # pages rule: named render100_* must be one of the sheet's pages; the old render rule's CPU-unit misfire is gone
    blk = lambda sy, pu='Mixes a second map into the base colour': qread.parse_answer('## G1\nunit: 1\npurpose: %s | confidence: medium | because: the constant table names a blend weight\nsystem: %s\n' % (pu, sy))[0]
    pages = {1: {'render100_textures', 'render100_targets_post'}}
    twin('pages: a render100_* page outside the sheet pages is refused', len(qs.pages_misfits(blk('render100_scene_light_0'), pages)) == 1)
    twin('pages: a page the sheet reaches is accepted', not qs.pages_misfits(blk('render100_textures'), pages))
    twin('pages: unknown is accepted', not qs.pages_misfits(blk('unknown'), pages))
    twin('pages: a render100_* page on a unit with no pages line is refused', len(qs.pages_misfits(blk('render100_textures'), {1: set()})) == 1)
    odd = blk('render100_textures', 'Scales the colour by a term and adds the second map')     # no drawing / GPU word: the CPU-unit render rule refuses it, the shader store must not
    twin('pages: the CPU-unit render rule is not applied (old rule refuses, new does not)', bool(qreadguard.render_misfits(odd)) and not qs.pages_misfits(odd, pages))
    r, lines = qs.check('## G1\nunit: 1\npurpose: x | confidence: low | because: y\nsystem: render100_textures\n', odd, {1: {'render100_textures'}}) if plant != 'old' else (False, [])
    twin('pages: the whole check passes a single in-pages block', plant == 'old' or not r)
    # sheet_pages reads the `pages:` line of G / F sheets (units 91 and 10007)
    with tempfile.TemporaryDirectory() as d:
        gd, fd = os.path.join(d, 'sheets'), os.path.join(d, 'families')
        os.makedirs(gd)
        os.makedirs(fd)
        open(os.path.join(gd, 'G0091.txt'), 'w').write('G0091  PS  group 1 of effect yFoo  1 shader(s)\nbind: x\npages: render100_textures, render100_targets_post\n---\nnot a page line\n')
        open(os.path.join(fd, 'F0007.txt'), 'w').write('F0007  family yFoo  unit 10007\npages: render100_textures\n')
        got = qs.sheet_pages(((gd, 'G', 0), (fd, 'F', qs.FAMILY_UNIT_BASE)))
    twin('sheet_pages: G0091 -> unit 91, F0007 -> unit 10007', got == {91: {'render100_textures', 'render100_targets_post'}, 10007: {'render100_textures'}})
    # the store hook: `q read store --db shader_read...` is refused by the template rule and writes nothing; the game-code store is not touched by it
    with tempfile.TemporaryDirectory() as d:
        db = os.path.join(d, 'shader_read.s1.db')
        p = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'read', 'store', os.path.join(FIX, 'scripted_a838.md'), '--batch', 't', '--model', 'x', '--db', db],
                           capture_output=True, text=True, timeout=300)
        wrote = os.path.exists(db)
        twin('hook: q read store --db shader_read.s1.db refuses a scripted batch, exit 1, no store written',
             plant == 'old' or (p.returncode == 1 and 'REFUSED (template)' in p.stdout and not wrote))
    fails = 0
    for name, ok in res:
        fails += not ok
        print('%-4s %s' % ('ok' if ok else 'FAIL', name))
    s = qs.template_refusal(fixture('handwritten_shader_01.md'))[0]
    print('measures: shader_01 (30 blocks) %.3f; scripted %s; limit %.2f' % (s, ' '.join('%s %.3f' % (k, qs.template_refusal(fixture('scripted_%s.md' % k))[0]) for k in CAUGHT + (LIMIT,)), qs.TEMPLATE_MAX))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(run('old' if '--plant' in sys.argv and sys.argv[sys.argv.index('--plant') + 1] == 'old' else ''))
