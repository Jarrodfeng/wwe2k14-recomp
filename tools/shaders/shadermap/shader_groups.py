"""SHADERREAD2: the group table the tool readings and the family sheets are made from. Reads out\\shadermap\\sheets\\G####.txt (the SHADERSHEETS sheets) and
out\\shadermap\\facts.json (shader_gather / shadermap.py --build); writes nothing. Game-derived data stays under out\\ (rule 1); nothing here prints a listing line.

  load(out_dir)        -> {gid: group dict}  group: gid, stage, gnum, effect, n (shaders), lead (hash text), lines {key: text of that sheet line}, f (the lead's
                          facts.json record), ctab, binds [text], variant (our variant of the lead or ''), pages [names], picked
  names_read(g)        -> [name]            the constants the lead reads, by ctab name (c<N> for a register no ctab entry names), a dynamic read says `all`
  samplers_read(g)     -> [text]            `tfN[name] 2d` for each texture the lead fetches
  family_key(g)        -> text              the family: the effect of the group's header (a group whose lead a game effect also names takes that effect); a container with no effect (`_xex_image`: 56 unbound shaders) splits by
                                            the first sampler / constant name of the shader, so the video decoder set is one family and not 56 strangers
"""
import json
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
DIM = {0: '1d', 1: '2d', 2: '3d', 3: 'cube'}
HEAD = re.compile(r'^G(\d+)\s+(VS|PS)\s+group (\d+) of effect (\S+)\s+(\d+) shader')
KEYS = ('bind', 'ctab', 'reads', 'tex', 'vfetch', 'interp', 'shape', 'picked', 'ours', 'setters', 'diff', 'pages', 'members', 'listing')


def out_dir():
    import shader_gather       # its OUT = out\shadermap of the MAIN checkout
    return shader_gather.OUT


def parse_sheet(text):
    """-> (head match, {key: line text after `key: `}) of a group sheet, up to its `---`"""
    lines = text.split('\n')
    m = HEAD.match(lines[0])
    d = {}
    for ln in lines[1:]:
        if ln.startswith('---'):
            break
        k, _, v = ln.partition(': ')
        if k in KEYS or k == 'alpha test':
            d[k] = v
        elif ln.startswith('lead '):
            d['lead'] = ln
    return m, d


def ctab_entries(f):
    return [tuple(x) for x in (f.get('ctab') or ())]


def load(od):
    facts = json.load(open(os.path.join(od, 'facts.json'), encoding='utf-8'))
    groups = {}
    sdir = os.path.join(od, 'sheets')
    for fn in sorted(os.listdir(sdir)):
        if not re.fullmatch(r'G\d+\.txt', fn):
            continue
        text = open(os.path.join(sdir, fn), encoding='utf-8', errors='replace').read()
        m, d = parse_sheet(text)
        if not m:
            continue
        gid = int(m.group(1))
        lm = re.match(r'lead ([0-9A-F]{16}) (\d+) dw', d.get('lead', ''))
        lead = lm.group(1) if lm else None
        f = facts.get(lead) or {}
        ours = d.get('ours', '')
        vm = re.match(r'([^/;\s]+)/([^/\s]+)/(?:VS|PS)\b', ours)
        pages = [p.strip() for p in d.get('pages', '').split(',') if p.strip()]
        binds = [b.strip() for b in d.get('bind', '').split(';') if b.strip() and not b.startswith('(no pass')]
        groups[gid] = {'gid': gid, 'stage': m.group(2), 'gnum': int(m.group(3)), 'effect': m.group(4), 'n': int(m.group(5)), 'lead': lead, 'lines': d, 'f': f,
                       'ctab': ctab_entries(f), 'binds': binds, 'variant': vm.group(2) if vm else '', 'pages': pages, 'picked': f.get('picked'),
                       'library': f.get('library')}
    return groups


def reg_name_map(ctab):
    """{register: (name, first register, count)} for the float4 constants"""
    out = {}
    for n, st, reg, cnt in ctab:
        if st == 'float4':
            for r in range(reg, reg + max(cnt, 1)):
                out[r] = (n, reg, max(cnt, 1))
    return out


def ranges(nums):
    nums = sorted(nums)
    out, i = [], 0
    while i < len(nums):
        j = i
        while j + 1 < len(nums) and nums[j + 1] == nums[j] + 1:
            j += 1
        out.append('c%d' % nums[i] if i == j else 'c%d-%d' % (nums[i], nums[j]))
        i = j + 1
    return out


def names_of_regs(regs, ctab):
    """[names] of the float registers `regs`: a ctab constant once however many of its registers are read, c<N> runs for the unnamed ones"""
    rm = reg_name_map(ctab)
    seen, out, loose = set(), [], []
    for r in sorted(regs):
        if r in rm:
            n = rm[r][0]
            if n not in seen:
                seen.add(n)
                out.append(n)
        else:
            loose.append(r)
    return out + ranges(loose)


def names_read(g):
    f = g['f']
    if f.get('dynamic'):
        return ['all (dynamic index)'] + names_of_regs(f.get('float', ()), g['ctab'])
    return names_of_regs(f.get('float', ()), g['ctab'])


def samplers_read(g):
    f = g['f']
    sm = {reg: n for n, st, reg, _c in g['ctab'] if st == 'sampler'}
    return ['tf%d[%s] %s' % (t['fc'], sm.get(t['fc'], '?'), DIM.get(t['dim'], t['dim'])) for t in f.get('tex', ())]


def sampler_names(g):
    sm = {reg: n for n, st, reg, _c in g['ctab'] if st == 'sampler'}
    return {(t['fc'], DIM.get(t['dim'], t['dim'])): sm.get(t['fc'], '?') for t in g['f'].get('tex', ())}


def techniques(g):
    """the technique names the group's passes belong to: `yBG_BumpMap T1 T_FillSimpleDepth p0 vs` -> T_FillSimpleDepth"""
    out = []
    for b in g['binds']:
        p = b.split()
        if len(p) >= 3 and p[2] not in out:
            out.append(p[2])
    return out


def family_key(g):
    e = g['effect']
    if not e.startswith('_'):
        return e
    named = [x for x in g['f'].get('effects', ()) if not x.startswith('_')]
    if named and not g.get('library'):
        return named[0]                 # XDKTAG: a shader the game's own effect also names (the passthrough VS yPostBase binds) is that effect's, not the container's
    sm = [n for n, st, _r, _c in g['ctab'] if st == 'sampler']
    fl = [n for n, st, _r, _c in g['ctab'] if st == 'float4']
    return '%s:%s' % (e, sm[0] if sm else (fl[0] if fl else 'plain'))
