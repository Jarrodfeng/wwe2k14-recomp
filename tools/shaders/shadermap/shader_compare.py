"""SHADERMAP, the shader-level diff: one game shader's SDK analysis facts against what one of OUR variants reads (pure functions, no I/O).

  compare(game, ours, ctab=None, has_lits=False, tf_counts=None, dead=()) -> [row]   row = {'check', 'what', 'game', 'ours'}
  rows_for(hash, effect, stage, variant, fx_file, game, ours, ...)         the same with the identity fields diff.json holds

game  = one JSON line of shader_facts.exe (keys float, dynamic, tex [{fc, dim}], vfetch [{fc}], interp_written, gpr_bound, color_targets, writes_depth, kills, type)
ours  = spv_reads.reads(...) (keys floats, samplers {slot: {kind, fetches}}, inputs, outputs, depth, kill, attributes [(fetch, location)])

Checks (docs\\research\\s111\\SHADERMAP.md section 4):
  REG-UNREAD  a float register the game shader reads that ours never reads. A register the shader's CTAB does not name, in a shader that has literal constants,
              is one of its `def` constants (a literal in ours' source, no register): left out, never a row (S111 review: over all 1035 shaders with literals
              every such register is in c240-255 and they never outnumber the literal vec4s). A register read only by an instruction that writes nothing
              (`dead`, shader_sheet.dead_const_reads) is left out too.
  REG-EXTRA   a register ours reads that the game never does.   SAMPLER   fetch constants only one side uses, or a dimension that differs.
  FETCH-COUNT texture fetches per fetch constant (the listing's tfetch count vs ours' image samples); not compared when the game shader loops or ours samples
              the slot inside a loop (both counts are instructions, not fetches made).   INTERP  VS: interpolators written vs ours' output locations;
              PS: ours reads an input location above the game's register bound.   OUTPUT  PS colour targets / depth.   KILL  PS kill vs ours' discard.
  VFETCH      VS number of vertex fetches vs the number of fx.json `attributes` (the fetch constant is 95 for all: not comparable by index).
A game shader that addresses float registers dynamically has all 256 bits set (no register check)."""

DIM = {0: '1d', 1: '2d', 2: '3d', 3: 'cube'}


def mask_bits(m):
    return {i for i in range(32) if m >> i & 1}


def named_registers(ctab):
    """CTAB float4 rows -> set of registers they name (None when the shader has no table)"""
    if ctab is None:
        return None
    return {r for _n, st, reg, cnt in ctab if st == 'float4' for r in range(reg, reg + max(cnt, 1))}


def literal_registers(game, ctab, has_lits):
    named = named_registers(ctab)
    if named is None or not has_lits:
        return set()
    return {r for r in game['float'] if r not in named}


def compare(game, ours, ctab=None, has_lits=False, tf_counts=None, dead=()):
    """dead = the registers the game listing reads only in an instruction that writes nothing (shader_sheet.dead_const_reads): no REG-UNREAD row"""
    out = []
    ps = game['type'] == 'PS'
    lits = literal_registers(game, ctab, has_lits)
    if not game.get('dynamic'):
        g = set(game['float']) - lits - set(dead)
        o = set(ours['floats'])
        for r in sorted(g - o):
            out.append({'check': 'REG-UNREAD', 'what': 'register', 'game': 'c%d read' % r, 'ours': 'never read', 'reg': r})
        for r in sorted(o - g):
            out.append({'check': 'REG-EXTRA', 'what': 'register', 'game': 'never read', 'ours': 'c%d read' % r, 'reg': r})
    gtex = {t['fc']: DIM.get(t['dim'], str(t['dim'])) for t in game.get('tex', ())}
    otex = {int(k): v['kind'] for k, v in ours['samplers'].items()}
    for fc in sorted(set(gtex) | set(otex)):
        if fc not in otex:
            out.append({'check': 'SAMPLER', 'what': 'sampler', 'game': 'fetch constant %d (%s)' % (fc, gtex[fc]), 'ours': 'not sampled', 'fc': fc})
        elif fc not in gtex:
            out.append({'check': 'SAMPLER', 'what': 'sampler', 'game': 'not fetched', 'ours': 'slot %d (%s)' % (fc, otex[fc]), 'fc': fc})
        elif gtex[fc] != otex[fc]:
            out.append({'check': 'SAMPLER', 'what': 'sampler', 'game': 'fetch constant %d is %s' % (fc, gtex[fc]), 'ours': 'slot %d is %s' % (fc, otex[fc]), 'fc': fc})
    if tf_counts is not None and not game.get('loop'):      # a game loop repeats its tfetches: the listing's count is not the fetches made
        for fc in sorted(set(tf_counts) & set(otex)):
            s = ours['samplers'][str(fc) if str(fc) in ours['samplers'] else fc]
            if s.get('in_loop'):       # ours samples it inside a loop (ySprite's 7-tap blur loop: 3 instructions, 15 samples): not countable statically
                continue
            n = s['fetches']
            if tf_counts[fc] != n:
                out.append({'check': 'FETCH-COUNT', 'what': 'fetch count', 'game': '%d tfetch on fetch constant %d' % (tf_counts[fc], fc),
                            'ours': '%d image samples on slot %d' % (n, fc), 'fc': fc})
    if ps:
        gmask = game['color_targets']
        omask = sum(1 << i for i in ours['outputs'] if i < 4)
        if gmask != omask:
            out.append({'check': 'OUTPUT', 'what': 'colour targets', 'game': 'mask %#x' % gmask, 'ours': 'mask %#x' % omask})
        if bool(game['writes_depth']) != bool(ours['depth']):
            out.append({'check': 'OUTPUT', 'what': 'depth write', 'game': 'writes depth' if game['writes_depth'] else 'no depth write',
                        'ours': 'writes depth' if ours['depth'] else 'no depth write'})
        if bool(game['kills']) != bool(ours['kill']):
            out.append({'check': 'KILL', 'what': 'kill', 'game': 'kills pixels' if game['kills'] else 'never kills', 'ours': 'discards' if ours['kill'] else 'never discards'})
        hi = max(ours['inputs']) + 1 if ours['inputs'] else 0
        if hi > game['gpr_bound'] and not game.get('gpr_dynamic'):
            out.append({'check': 'INTERP', 'what': 'interpolants', 'game': 'register bound %d' % game['gpr_bound'], 'ours': 'reads input location %d' % (hi - 1)})
    else:
        gi, oi = mask_bits(game['interp_written']), {i for i in ours['outputs'] if i < 14}
        if gi != oi:
            out.append({'check': 'INTERP', 'what': 'interpolants', 'game': 'writes %s' % (sorted(gi) or 'none'), 'ours': 'writes %s' % (sorted(oi) or 'none')})
        # the census names one hardware fetch constant (95) for every vfetch of the shader, so fx.json's `fetch` index cannot be matched to it: the
        # compare is the number of vertex fetches (census entries, mini fetches included) against the number of attributes ours declares
        gv = len(game.get('vfetch', ()))
        ov = len(ours.get('attributes', ()))
        if gv != ov:
            out.append({'check': 'VFETCH', 'what': 'vertex fetch', 'game': '%d vertex fetches' % gv, 'ours': '%d attributes' % ov})
    return out


def rows_for(h, effect, stage, variant, fx_file, game, ours, ctab=None, has_lits=False, tf_counts=None, picked=None, dead=()):
    base = {'hash': '%016X' % h, 'effect': effect, 'stage': stage, 'variant': variant, 'fx_file': fx_file, 'picked': picked}
    return [dict(base, **r) for r in compare(game, ours, ctab, has_lits, tf_counts, dead)]
