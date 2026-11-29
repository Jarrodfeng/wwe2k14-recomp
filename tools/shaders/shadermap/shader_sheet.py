"""SHADERMAP sheets: the fact sheet of one shader GROUP, capped at SHEET_MAX_BYTES. A sheet holds game microcode as a slim listing, so it lives under
out\\shadermap\\sheets\\ only (rule 1); nothing here is ever written to a tracked path.

  make_sheet(gid, group, ctx) -> text   the group's lead in full (facts, slim listing cut at the cap), each other member as its fact delta
  check_sheet(text)           -> text   raises SheetTooBig when the text is over SHEET_MAX_BYTES (a sheet is refused, never truncated silently)
  slim(listing, ctab)         -> [line] mnemonic / destination / sources with CTAB names, one instruction per line, no `/* n */` margin, no literal values

ctx: {'shaders': {key: rec}, 'facts': {key: facts}, 'bind': {hash: [text]}, 'ours': {hash: [text]}, 'setters': {key: [text]}, 'diff': {key: [text]},
      'pages': {key: text}, 'listing_dir': path, 'swap': {hash: [file]}, 'picked': {key: bool}}"""
import os
import re

SHEET_MAX_BYTES = 2560
DIM = {0: '1d', 1: '2d', 2: '3d', 3: 'cube'}


class SheetTooBig(Exception):
    pass


def check_sheet(text):
    n = len(text.encode('utf-8'))
    if n > SHEET_MAX_BYTES:
        raise SheetTooBig('sheet is %d bytes, over SHEET_MAX_BYTES %d' % (n, SHEET_MAX_BYTES))
    return text


def ranges(nums):
    nums = sorted(nums)
    out, i = [], 0
    while i < len(nums):
        j = i
        while j + 1 < len(nums) and nums[j + 1] == nums[j] + 1:
            j += 1
        out.append('c%d' % nums[i] if i == j else 'c%d-%d' % (nums[i], nums[j]))
        i = j + 1
    return ' '.join(out) or '-'


MARGIN = re.compile(r'^/\*[^*]*\*/\s*')


def slim(listing, ctab):
    """one line per instruction; a `+` scalar half joins its vector half with ` ; `"""
    names = {}
    samp = {}
    for n, st, reg, cnt in ctab or ():
        if st == 'float4':
            for r in range(reg, reg + max(cnt, 1)):
                names[r] = n if cnt <= 1 else '%s+%d' % (n, r - reg)
        elif st == 'sampler':
            samp[reg] = n

    def sub(m):
        r = int(m.group(1))
        return 'c%d[%s]' % (r, names[r]) if r in names else m.group(0)

    def subtf(m):
        r = int(m.group(1))
        return 'tf%d[%s]' % (r, samp[r]) if r in samp else m.group(0)
    out = []
    for ln in listing.splitlines():
        s = MARGIN.sub('', ln.strip())
        if not s:
            continue
        s = re.sub(r'\bc(\d+)\b', sub, s)
        s = re.sub(r'\btf(\d+)\b', subtf, s)
        if s.startswith('+') and out:
            out[-1] += ' ; ' + s[1:].strip()
        else:
            out.append(s)
    return out


def counts(listing):
    low = listing
    c = {'exec': len(re.findall(r'^\s*(?:/\*[^*]*\*/\s*)?exec', low, re.M)), 'alu': 0, 'tfetch': len(re.findall(r'\btfetch', low)),
         'vfetch': len(re.findall(r'\bvfetch', low)), 'loop': len(re.findall(r'^\s*(?:/\*[^*]*\*/\s*)?loop', low, re.M)),
         'call': len(re.findall(r'^\s*(?:/\*[^*]*\*/\s*)?call', low, re.M)), 'jmp': len(re.findall(r'^\s*(?:/\*[^*]*\*/\s*)?jmp', low, re.M)),
         'pred': len(re.findall(r'^\s*(?:/\*[^*]*\*/\s*)?\w*exec\w*\s*(?:\(|!?p0)', low, re.M))}
    alu = 0
    for ln in low.splitlines():
        s = MARGIN.sub('', ln.strip()) if ln.lstrip().startswith('/*') else ln.strip()
        if ln.lstrip().startswith('/*') and not re.match(r'^(?:exec|alloc|cnop|loop|endloop|call|ret|jmp|cexec|exece|cjmp|nop|label)', s) and not s.startswith(('tfetch', 'vfetch', 'setTex', 'getBCF')):
            alu += 1
    c['alu'] = alu
    return c


INSTR = re.compile(r'^\s*(?:/\*[^*]*\*/)?\s*(\+?)\s*(?:\(!?p\d\)\s*)?(\w+)\s+([^,\s]+)\s*,(.*)$')
SIDE_EFFECT = re.compile(r'^(?:setp|kill|maxa|mova|pred)|_push$')


def dead_const_reads(listing):
    """float registers the listing reads ONLY in a vector operation that writes nothing: an empty destination mask (`max r6._, c0, c0`, the filler of a
    co-issued vector / scalar pair) and no side effect (no predicate set, kill or address-register write). The SDK's analysis counts such a register as
    read; the SPIR-V translator reads no component of it (spirv_translator_alu.cpp, the operands are taken for the used result components only). A scalar
    half (`+`) is never dead here: its result stays the previous-scalar value a later `_prev` op reads."""
    live, dead = set(), set()
    for ln in listing.splitlines():
        m = INSTR.match(ln)
        if not m:
            continue
        scalar, op, dest, src = m.groups()
        regs = {int(x) for x in re.findall(r'(?<![\w\[+])c(\d+)\b', src)}
        if not regs:
            continue
        if not scalar and re.fullmatch(r'r\d+\._+', dest) and not SIDE_EFFECT.search(op):
            dead |= regs
        else:
            live |= regs
    return dead - live


def tf_counts(listing):
    out = {}
    for m in re.finditer(r'\btfetch\w*\s+[^,\n]+,\s*[^,\n]+,\s*tf(\d+)', listing):
        out[int(m.group(1))] = out.get(int(m.group(1)), 0) + 1
    return out


def reads_line(f):
    bits = lambda v: ' '.join(str(x) for x in v) or '-'
    return 'reads: float %s%s | bool %s | loop %s | vfetch fc %s' % (ranges(f['float']), ' (dynamic: all)' if f['dynamic'] else '', bits(f['bool']), bits(f['loop']),
                                                                      bits(sorted({v['fc'] for v in f['vfetch']})))


def facts_lines(f, rec):
    L = [reads_line(f)]
    if f['tex']:
        L.append('tex: ' + ' '.join('tf%d %s%s' % (t['fc'], DIM.get(t['dim'], t['dim']), '' if (t['mag'], t['min'], t['mip'], t['aniso']) == (3, 3, 3, 7) else
                                    ' filt(%d/%d/%d/%d)' % (t['mag'], t['min'], t['mip'], t['aniso'])) for t in f['tex']))
    if f['vfetch']:
        L.append('vfetch: ' + ' '.join('fc%d fmt%d stride%d off%d comp%#x' % (v['fc'], v['fmt'], v['stride'], v['off'], v['comp']) for v in f['vfetch'][:8]))
    if f['type'] == 'VS':
        L.append('interp: writes mask %#x; special exports %#x; memexport %#x' % (f['interp_written'], f['special_exports'], f['memexport']))
    else:
        L.append('interp: register bound %d%s; out: colour mask %#x depth %s kill %s memexport %#x' % (
            f['gpr_bound'], ' (dynamic)' if f['gpr_dynamic'] else '', f['color_targets'], 'yes' if f['writes_depth'] else 'no', 'yes' if f['kills'] else 'no', f['memexport']))
    return L


def delta(f, lead):
    d = []
    if f['float'] != lead['float']:
        d.append('+%s -%s' % (ranges(set(f['float']) - set(lead['float'])), ranges(set(lead['float']) - set(f['float']))))
    ft, lt = {(t['fc'], t['dim']) for t in f['tex']}, {(t['fc'], t['dim']) for t in lead['tex']}
    if ft != lt:
        d.append('tex +%s -%s' % (sorted(ft - lt), sorted(lt - ft)))
    for k, nm in (('color_targets', 'colour'), ('interp_written', 'interp'), ('gpr_bound', 'regs')):
        if f[k] != lead[k]:
            d.append('%s %s' % (nm, hex(f[k])))
    for k in ('writes_depth', 'kills'):
        if f[k] != lead[k]:
            d.append('%s %s' % (k, f[k]))
    if f['dwords'] != lead['dwords']:
        d.append('%d dw' % f['dwords'])
    return ', '.join(d) or 'same facts'


def make_sheet(gid, g, ctx, tail_cap=60):
    shaders, facts = ctx['shaders'], ctx['facts']
    mem = sorted(g['members'])
    lead = mem[0]
    f, rec = facts[lead], shaders[lead]
    hx = '%016X' % lead[1]
    lst = open(os.path.join(ctx['listing_dir'], hx + '.txt'), encoding='utf-8', errors='replace').read()
    head = ['G%04d  %s  group %d of effect %s  %d shader(s)' % (gid, lead[0], g['g'], g['effect'], len(mem)),
            'lead %s %d dw  pacs %s  effects %s' % (hx, f['dwords'], ','.join(sorted(rec['pacs'])), ','.join(sorted(rec['effects']))[:120])]
    body = []
    body.append('bind: ' + ('; '.join(ctx['bind'].get(lead[1], [])[:3]) or '(no pass binds it)'))
    ct = rec['ctab']
    if ct is None:
        body.append('ctab: not found')
    else:
        body.append('ctab: ' + ('; '.join('c%d %s x%d' % (r, n, c) for n, st, r, c in ct if st == 'float4')[:260] or 'no float4') +
                    ' | samplers: ' + ('; '.join('s%d %s' % (r, n) for n, st, r, c in ct if st == 'sampler')[:140] or 'none'))
    body += facts_lines(f, rec)
    c = counts(lst)
    body.append('shape: cf %d labels %d | exec %d alu %d tfetch %d vfetch %d loop %d call %d jmp %d pred %d | literals %d' % (
        f['cf_pairs'], f['labels'], c['exec'], c['alu'], c['tfetch'], c['vfetch'], c['loop'], c['call'], c['jmp'], c['pred'], len(rec['lits'])))
    body.append('alpha test: CPU side (pass_state.h)')
    body.append('picked: %s' % ({True: 'yes', False: 'no (qfxjoin PASS-NEVER)', None: 'unknown'}[ctx['picked'].get(lead)]))
    body.append('ours: ' + ('; '.join(ctx['ours'].get(lead[1], [])[:3]) or 'no fx.json variant names this hash') +
                (' | swap: ' + ','.join(ctx['swap'].get(lead[1], [])[:2]) if ctx['swap'].get(lead[1]) else ''))
    if ctx['setters'].get(lead):
        body.append('setters: ' + ' | '.join(ctx['setters'][lead][:8]))
    if ctx['diff'].get(lead):
        body.append('diff: ' + ' | '.join(ctx['diff'][lead][:6]))
    if ctx['pages'].get(lead):
        body.append('pages: ' + ctx['pages'][lead][:200])
    if len(mem) > 1:
        body.append('members: ' + '; '.join('%016X %s' % (k[1], delta(facts[k], f)) for k in mem[1:7]) + (' ...(+%d)' % (len(mem) - 7) if len(mem) > 7 else ''))
    body.append('listing: out\\shadermap\\listing\\%s.txt (%d lines)' % (hx, len(lst.splitlines())))
    text = '\n'.join(head + body)
    for cut in (8, 6, 4, 2, 0):          # the mandatory part over the cap: shed lists, never the facts
        if len(text.encode('utf-8')) <= SHEET_MAX_BYTES - 40:
            break
        body = [re.sub(r'^(setters|diff|members|ours|bind|ctab): (.{%d}).*$' % max(60, cut * 20), r'\1: \2 ...', b) for b in body]
        text = '\n'.join(head + body)
    sl = slim(lst, ct)
    room = SHEET_MAX_BYTES - len(text.encode('utf-8')) - 100
    kept, used = [], 0
    for ln in sl:
        b = len(ln.encode('utf-8')) + 1
        if used + b > room:
            break
        kept.append(ln)
        used += b
    text += '\n---\n' + '\n'.join(kept) + ('\n... %d more instruction lines in the listing file' % (len(sl) - len(kept)) if len(kept) < len(sl) else '') + '\n'
    return check_sheet(text)
