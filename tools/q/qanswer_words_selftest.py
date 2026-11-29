"""Planted twins of q answer's ANSWERWORDS (tools\\q\\qanswer_report.py, tools\\q\\qanswer_ties.py), called from qanswer_selftest.main():

  W1  a claim row + a note whose ANSWER is in other words but whose REPORT holds the player's words      -> LODGED (the note qualifies by its report at half weight)
  W2  the same note without the Report line / the report held out with the note                          -> PARTIAL (the old rule: the note holds 2 specific terms)
  W3  the same note, its answer says "ruled out / not the cause"                                          -> not LODGED (a refuting answer has no report terms)
  W4  the note alone (no agreeing row): the report never makes a lone candidate STRONG                    -> not LODGED
  T1-T4 per class (DIFFERS constant, FORMAT target role, SHADER register): the rule row names the item and the lead's field / role / register -> LODGED
        (game rule + CLASS); a lead on another item / another field-role-register -> not LODGED; a symptom that does not name the game -> no tie
    py -I tools\\q\\qanswer_selftest.py --oldwords   the module as it was before ANSWERWORDS (no report terms, no non-UNREAD tie): W1, T1, T2, T3 must FAIL (exit 1)
"""
import os
import tempfile

SYM_W = 'the wrestlers glisten with polished chrome all match.'
SYM_G = 'the lens glare star streaks on bright stage lights stay at one fixed angle all match; in the original game the star turns from frame to frame.'


def padded_note(d, stem, report, answer):
    """a note whose head runs 12 lines between the report and the answer (a real head: tree, date, the notes it follows): report and answer never share one window"""
    p = os.path.join(d, stem + '.md')
    pad = '\n'.join('Head line %d: the settle probe followed the earlier notes of the session.' % i for i in range(12))
    with open(p, 'w', encoding='utf-8') as f:
        f.write('# %s: gloss map storage (settle probe)\n\nReport: %s\n\n%s\n\n## Answer\n\n%s\n' % (stem, report, pad, answer))
    return p


def twins(S, base):
    """S = the qanswer_selftest module (run, check, row, write_note, A)"""
    A = S.A
    d = tempfile.mkdtemp(prefix='qanswer_words_')
    try:
        # ---- the report words --------------------------------------------------------------------------------------------------------------------
        crow = S.row('PLANTW1ROW', '0x83005001', 'sub_83005001 never rounds the gloss word, so the glisten of the polished chrome comes from a gloss map kept at eight bits (cause)')
        rep = 'the wrestlers glisten with polished chrome all match.'
        ans = '**[C] The gloss map is kept at eight bits and never rounded, so the polished chrome sheen stays (sub_83005001).**'
        n1 = padded_note(d, 'PLANTW1', rep, ans)
        r = S.run(SYM_W, base + [crow], A.note_cands([n1]))
        S.check('W1 a note whose answer is in other words, its report holds the player\'s words, a row agrees -> LODGED',
                r['verdict'] == 'LODGED' and any('PLANTW1' in c['where'] for c in r['top']), (r['verdict'], r['why'], [(c['where'], c['m'], round(c['c'], 2)) for c in r.get('cands', [])[:3]]))
        r = S.run(SYM_W, base + [crow], A.note_cands([n1]), env='PLANTW1')
        S.check('W2a the note held out (the report goes with it) -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
        n2 = padded_note(d, 'PLANTW2', 'the polished sheen of a body.', ans)
        r = S.run(SYM_W, base + [crow], A.note_cands([n2]))
        S.check('W2b the same note with another report (no player words) -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
        n3 = padded_note(d, 'PLANTW3', rep, '**[C] The gloss map is ruled out: this sheen is not the cause here, the gloss word is never rounded (sub_83005001).**')
        r = S.run(SYM_W, base + [crow], A.note_cands([n3]))
        S.check('W3 the answer says "ruled out / not the cause": the report adds nothing -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
        r = S.run(SYM_W, base, A.note_cands([n1]))
        S.check('W4 the note alone: a report never makes a lone candidate strong -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r['why']))
        # ---- the tie-in classes ------------------------------------------------------------------------------------------------------------------
        def leads(txt):
            p = os.path.join(d, 'l%d.txt' % len(os.listdir(d)))
            with open(p, 'w', encoding='utf-8') as f:
                f.write(txt + '\n')
            return A.G.load_leads(p)
        cases = [
            ('DIFFERS', 'the glare streak angle never advances: sub_83001300 reads the SkyDir lanes of the light block only once, so the star keeps one fixed angle all match',
             'Lead (not probed): plant::Build vs sub_83001300 [shaders, rank 1]: constant SkyDir.x differs, game code:g_f3SkyDir[0], ours 0 [x13] (q gamediff).',
             'Lead (not probed): plant::Build vs sub_83009999 [shaders, rank 1]: constant SkyDir.x differs, game code:g_f3SkyDir[0], ours 0 [x13] (q gamediff).',
             'Lead (not probed): plant::Build vs sub_83001300 [shaders, rank 1]: constant LightMinX.x differs, game code:g_f3Min[0], ours 0 [x13] (q gamediff).'),
            ('FORMAT', 'the glare streak angle is kept in the glare_map role: sub_83001300 makes it 4-bit, so the star keeps one fixed angle all match (target_format)',
             'Lead (not probed): plant::MakeMap vs sub_83001300 [textures, rank 1]: FORMAT precision glare_map differs, game k_4_4_4_4, ours RGBA8 (quantise 0 steps) (q gamediff).',
             'Lead (not probed): plant::MakeMap vs sub_83009999 [textures, rank 1]: FORMAT precision shadow_maps differs, game k_4_4_4_4, ours RGBA8 (q gamediff).',
             'Lead (not probed): plant::MakeMap vs sub_83001300 [textures, rank 1]: FORMAT precision rim_map differs, game k_4_4_4_4, ours RGBA8 (q gamediff).'),
            ('SHADER', 'the glare streak angle is never advanced in yPlant_glare_fragment: the game reads c11 there, so the star keeps one fixed angle all match',
             'Lead (not probed): yPlant_glare_fragment vs - [shader fx, rank 1]: register REG-EXTRA  differs, game never read, ours c11 read (q gamediff).',
             'Lead (not probed): yPlant_other_fragment vs - [shader fx, rank 1]: register REG-EXTRA  differs, game never read, ours c11 read (q gamediff).',
             'Lead (not probed): yPlant_glare_fragment vs - [shader fx, rank 1]: register REG-EXTRA  differs, game never read, ours c42 read (q gamediff).'),
        ]
        for i, (cls, text, hit, other_item, other_field) in enumerate(cases, 1):
            rule = S.row('PLANTT%d' % i, '0x83001300', text)
            rows = base + [rule]
            r = S.run(SYM_G, rows)
            S.check('T%d0 %s: the rule row alone is only PARTIAL' % (i, cls), r['verdict'] == 'PARTIAL', (r['verdict'], r['why']))
            r = S.run(SYM_G, rows, leads=leads(hit))
            S.check('T%d1 %s: the rule row names the item and the lead\'s field / role / register -> LODGED (game rule + %s)' % (i, cls, cls),
                    r['verdict'] == 'LODGED' and r.get('basis') == 'game rule + ' + cls, (r['verdict'], r.get('basis'), r['why']))
            r = S.run(SYM_G, rows, leads=leads(other_item))
            S.check('T%d2 %s: a lead on another item -> not LODGED' % (i, cls), r['verdict'] != 'LODGED', (r['verdict'], r.get('basis'), r['why']))
            r = S.run(SYM_G, rows, leads=leads(other_field))
            S.check('T%d3 %s: a lead on the same item, another field / role / register -> not LODGED' % (i, cls), r['verdict'] != 'LODGED', (r['verdict'], r.get('basis'), r['why']))
            r = S.run('the lens glare star streaks on bright stage lights stay at one fixed angle all match.', rows, leads=leads(hit))
            S.check('T%d4 %s: a symptom that does not name the game -> no tie' % (i, cls), not (r.get('basis') or '').startswith('game rule'), (r['verdict'], r.get('basis')))
        # T5: a REG-UNREAD lead (the game "reads" c11 only in a filler instruction that writes nothing: SHADERSHEETS review) never ties, though the rule names the shader and c11
        rule = S.row('PLANTT5', '0x83001300', cases[2][1])
        fill = 'Lead (not probed): yPlant_glare_fragment vs - [shader fx, rank 1]: register REG-UNREAD  differs, game c11 read by a filler instruction, ours never read (q gamediff).'
        r = S.run(SYM_G, base + [rule], leads=leads(fill))
        S.check('T5 SHADER: a REG-UNREAD (filler read) lead on the named shader and register -> not LODGED', r['verdict'] != 'LODGED', (r['verdict'], r.get('basis'), r['why']))
    finally:
        import shutil
        shutil.rmtree(d, ignore_errors=True)
