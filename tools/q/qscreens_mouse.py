r"""qscreens_mouse (lane MOUSECENSUS): `q screens --mouse [--missing]`: which of the menu screens `q screens` knows have the mouse, from OUR source.

    py tools\q\q.py screens --mouse [--missing] [--all] [--screen RX] [--json]
    py tools\q\q.py screens --mouse --lbrb [--json]

Our mouse sources (tools\q\mouse_modules.toml `scan`: src\mouse_*.h, menu_scroll.h, ui_list_rules.h) are read with comments stripped: every game function a file
names in code is a hook (REX_HOOK*(sub_X)) or a reference (any other sub_X token). The toml says what each file does to the screens it reaches:
click, hover-select (the pointer moves the GAME's own cursor, so the game draws its own highlight), hover-highlight (a highlight of our own; no module today).
A screen's units are the ones `q screens` lists (its best-matching 6, `--all` = every unit); the screen's state is the union of what our modules do to the
functions of those units (qunits: unit -> functions). `none` = no unit's function is named by any module. The widget kind comes from the hooked function
(toml), else the screen's kind (editor / list), else the unit purpose's words (list, grid, legend, slider, picker, tab bar, 3D preview, editor), else `unknown`.
Limits, stated in the output: a unit is a cluster by link order, so a SHARED helper a module only reads can colour an unrelated unit (the toml `ignore` list drops
the known ones); a hook is certain, a reference is `ref`.
Pure functions: a test passes its own toml data, source text and unit map.

S111 LBRBTABS: the `lbrb` column says whether a screen's LB / RB indicator icons (its page / tab step) take a click today: `native` (the press goes into the
owning input mixin's press word, mouse_press.h), `virtual` (an XInput LB / RB press on the mouse player's pad), `no` (the screen steps pages on LB / RB but
no mouse code presses them), `-` (no LB / RB page row of the toml names the screen). The rows are the toml's [lbrb.ID] blocks (a screens regex, the kind,
the mixin vtables / handlers they claim, the indicator, `ours` = the [file, token] pairs whose presence in that file's CODE makes the path real).
`--lbrb` prints the class census instead: every input-mixin vtable of the image (slot 1 = the shared tick sub_823BD358, slot 8 = the per-pad fill
sub_823BD788) whose LB slot 14 or RB slot 17 is not the empty stub sub_82A2CB80, with the row that claims it, or `unclaimed`.
"""
import collections
import glob
import os
import re

try:
    import tomllib
except ImportError:                     # pragma: no cover
    tomllib = None

HERE = os.path.dirname(os.path.abspath(__file__))
MODULES = os.path.join(HERE, 'mouse_modules.toml')
ROOT = os.path.dirname(os.path.dirname(HERE))
SUB = re.compile(r'\bsub_([0-9A-Fa-f]{8})\b')
HOOK = re.compile(r'\bREX_HOOK\w*\s*\(\s*sub_([0-9A-Fa-f]{8})\b')
STATES = ('click+hover-select', 'click', 'hover-select', 'hover-highlight', 'none')
WIDGET_WORDS = (('slider', r'\bslider|\bvolume bar|\bsliders\b'), ('picker', r'\bpicker|\bpalette|\bselector\b'), ('tab bar', r'\btab(s| bar| row)?\b'),
                ('3D preview', r'\b3d\b|\bpreview|\bmodel view|\bturntable'), ('editor', r'\beditor|\bedit(s|ing)\b|\bcreate\b'),
                ('legend', r'\blegend\b|\bbutton prompts?\b'), ('grid', r'\bgrid|\btiles?\b|\bportraits?\b'), ('list', r'\blist|\bmenu\b|\brows?\b|\bitems?\b'))
WIDGET_KIND = {'editor': 'editor', 'editor page': 'editor', 'list': 'list'}
# S111 LBRBTABS: the input mixin's image words (docs\systems\menus.md section 5: tick slot 1, per-pad fill slot 8, dispatch slot 3 over the action table
# 0x8200F580, whose LB entry calls slot 14 and RB entry slot 17; the base vtable 0x8200F5E8 holds the empty stub in both)
IMAGE = os.path.join(ROOT, 'out', 'harness', 'index', 'image.bin')
IMAGE_BASE = 0x82000000
MIXIN_TICK, MIXIN_FILL, MIXIN_STUB = 0x823BD358, 0x823BD788, 0x82A2CB80
SLOT_TICK, SLOT_FILL, SLOT_LB, SLOT_RB = 1, 8, 14, 17
LBRB_STATES = ('native', 'virtual', 'no', '-')
LBRB_KINDS = ('page', 'other', 'sound', 'none')


def strip_comments(text):
    """C++ source without // and /* */ comments (string and char literals kept); newlines kept"""
    out, i, n, mode = [], 0, len(text), None
    while i < n:
        c, d = text[i], text[i + 1] if i + 1 < n else ''
        if mode is None:
            if c == '/' and d == '/':
                mode = 'line'
                i += 2
            elif c == '/' and d == '*':
                mode = 'block'
                i += 2
            elif c in '"\'':
                mode = c
                out.append(c)
                i += 1
            else:
                out.append(c)
                i += 1
        elif mode == 'line':
            if c == '\n':
                mode = None
                out.append(c)
            i += 1
        elif mode == 'block':
            if c == '*' and d == '/':
                mode = None
                i += 2
            else:
                out.append('\n' if c == '\n' else ' ')
                i += 1
        else:
            out.append(c)
            if c == '\\':
                out.append(d)
                i += 2
                continue
            if c == mode:
                mode = None
            i += 1
    return ''.join(out)


def scan_text(text):
    """{func addr: 'hook' | 'ref'} of the game functions named in the CODE of one source text"""
    code = strip_comments(text)
    found = {int(m.group(1), 16): 'ref' for m in SUB.finditer(code)}
    for m in HOOK.finditer(code):
        found[int(m.group(1), 16)] = 'hook'
    return found


def load_toml(path=MODULES):
    with open(path, 'rb') as f:
        return tomllib.load(f)


def touches(cfg, files):
    """-> ({func: [(file, acts, how, widget)]}, [unclassified files]); files = {base name: text}"""
    out = collections.defaultdict(list)
    skipped = []
    for name in sorted(files):
        fc = cfg.get('file', {}).get(name)
        if fc is None:
            skipped.append(name)
            continue
        for fn, how in scan_text(files[name]).items():
            fcfg = cfg.get('func', {}).get('sub_%08X' % fn, {})
            if fcfg.get('ignore'):
                continue
            out[fn].append((name, tuple(fc.get('acts', ())), how, fcfg.get('widget')))
    return dict(out), skipped


def read_files(cfg, root=ROOT):
    files = {}
    for pat in cfg.get('scan', []):
        for p in sorted(glob.glob(os.path.join(root, pat))):
            with open(p, encoding='utf-8', errors='replace') as f:
                files[os.path.basename(p)] = f.read()
    return files


def widget_of(screen, hooked, purposes):
    """the widget kind: the hooked function's, else the screen's kind, else the words of the units' purposes"""
    for w in hooked:
        if w:
            return w
    if screen.get('kind') in WIDGET_KIND:
        return WIDGET_KIND[screen['kind']]
    blob = ' '.join([screen.get('name', '')] + [p for p in purposes if p]).lower()
    for kind, rx in WIDGET_WORDS:
        if re.search(rx, blob):
            return kind
    return 'unknown'


def state_of(acts):
    c, hs, hh = 'click' in acts, 'hover-select' in acts, 'hover-highlight' in acts
    if c and hs:
        return 'click+hover-select'
    return 'click' if c else 'hover-select' if hs else 'hover-highlight' if hh else 'none'


def classify(joined, tch, unit_funcs, purposes, show_all=False, top=6, classes=None):
    """-> [{name, kind, widget, state, via [(unit, func, file, how)], nunits}] in the screens' order.
    classes = the toml's [class.KIND] rules: a screen of that kind (an atlas list page: the SmartMenu list the generic list hook serves) takes the rule's acts and
    widget whatever its units are (the join of a list page to units is by its row labels and mostly reaches unrelated units); its via row says `class`."""
    rows = []
    for s in joined:
        us = s['units'] if show_all else s['units'][:top]
        acts, via, hooked = set(), [], []
        rule = (classes or {}).get(s.get('kind'))
        if rule:
            acts |= set(rule.get('acts', ()))
            via.append((None, 0, rule.get('note', 'class rule'), 'class'))
            hooked.append(rule.get('widget'))
        for e in us:
            for fn in sorted(unit_funcs.get(e['unit'], ())):
                for fl, a, how, w in tch.get(fn, ()):
                    acts |= set(a)
                    via.append((e['unit'], fn, fl, how))
                    if how == 'hook':
                        hooked.append(w)
        rows.append({'name': s['name'], 'kind': s['kind'], 'widget': widget_of(s, hooked, [purposes.get(e['unit'], '') for e in us]),
                     'state': state_of(acts), 'via': via, 'nunits': len(us)})
    return rows


def totals(rows):
    st = collections.Counter(r['state'] for r in rows)
    wd = collections.Counter(r['widget'] for r in rows)
    lb = collections.Counter(r.get('lbrb', '-') for r in rows)
    both = collections.defaultdict(collections.Counter)
    for r in rows:
        both[r['widget']][r['state']] += 1
    return {'screens': len(rows), 'state': {k: st.get(k, 0) for k in STATES}, 'widget': dict(sorted(wd.items(), key=lambda kv: (-kv[1], kv[0]))),
            'widget_state': {w: dict(c) for w, c in both.items()}, 'lbrb': {k: lb.get(k, 0) for k in LBRB_STATES}}


def totals_line(t):
    lb = t.get('lbrb') or {}
    return ('mouse totals: %d screens; by state: %s; by widget kind: %s; LB / RB indicators: %s'
            % (t['screens'], ', '.join('%s %d' % (k, t['state'][k]) for k in STATES), ', '.join('%s %d' % (k, v) for k, v in t['widget'].items()),
               ', '.join('%s %d' % (k, lb.get(k, 0)) for k in LBRB_STATES)))


# ---------------------------------------------------------------- S111 LBRBTABS: the LB / RB indicators
def image_word(data, base=IMAGE_BASE):
    """addr -> the big-endian u32 of the image at addr (None outside it)"""
    def word(addr):
        i = addr - base
        return int.from_bytes(data[i:i + 4], 'big') if 0 <= i <= len(data) - 4 else None
    return word


def lbrb_mixins(data, base=IMAGE_BASE):
    """[(vtable, LB handler, RB handler)] of every input-mixin vtable (slot 1 = the shared tick, slot 8 = the per-pad fill) whose LB slot 14 or RB slot 17
    is not the empty stub, in image order. A data word equal to the fill whose slot 1 is not the tick is no mixin vtable (dropped)."""
    word = image_word(data, base)
    pat = MIXIN_FILL.to_bytes(4, 'big')
    out, i = [], data.find(pat)
    while i >= 0:
        if i % 4 == 0:
            vt = base + i - 4 * SLOT_FILL
            lb, rb = word(vt + 4 * SLOT_LB), word(vt + 4 * SLOT_RB)
            if word(vt + 4 * SLOT_TICK) == MIXIN_TICK and lb is not None and rb is not None and (lb != MIXIN_STUB or rb != MIXIN_STUB):
                out.append((vt, lb, rb))
        i = data.find(pat, i + 1)
    return out


def read_image(path=IMAGE):
    """the guest image bytes, or None when the index has no image (a fresh worktree)"""
    if not os.path.exists(path):
        return None
    with open(path, 'rb') as f:
        return f.read()


def lbrb_today(row, files):
    """the row's path ('native' / 'virtual') when every [file, token] of its `ours` is a whole word in that file's CODE (comments stripped), else 'no'"""
    ours = row.get('ours') or []
    if not ours:
        return 'no'
    for name, tok in ours:
        if name not in files or not re.search(r'(?<!\w)%s(?!\w)' % re.escape(tok), strip_comments(files[name])):
            return 'no'
    return row.get('path', 'virtual')


def lbrb_of(name, cfg, files):
    """one screen's LB / RB state: '-' when no page row's `screens` regex matches its name, else the weakest of the matching rows (no < virtual < native)"""
    st = [lbrb_today(r, files) for _, r in sorted(cfg.get('lbrb', {}).items())
          if r.get('kind') == 'page' and r.get('screens') and re.search(r['screens'], name, re.I)]
    if not st:
        return '-'
    return 'no' if 'no' in st else 'virtual' if 'virtual' in st else 'native'


def add_lbrb(rows, cfg, files):
    for r in rows:
        r['lbrb'] = lbrb_of(r['name'], cfg, files)
    return rows


def lbrb_census(mixins, cfg, files):
    """-> (rows, unclaimed, stale): rows = [{id, kind, mark, today, indicator, screens, classes [(vt, lb, rb)], note}] of the toml's [lbrb.ID] blocks in id order
    (a row claims a vtable it names, or any vtable whose LB or RB handler it names; a named vtable wins over a named handler); unclaimed = the image's
    LB / RB mixins no row claims; stale = (id, vt) of a vtable a row names that the image does not hold as an LB / RB mixin (a wrong toml row)."""
    blocks = cfg.get('lbrb', {})
    by_vt, by_h = {}, {}
    for rid, r in sorted(blocks.items()):
        for vt in r.get('vtables', ()):
            by_vt.setdefault(vt, rid)
        for h in r.get('handlers', ()):
            by_h.setdefault(h, rid)
    got = collections.defaultdict(list)
    unclaimed = []
    for vt, lb, rb in mixins:
        rid = by_vt.get(vt) or by_h.get(lb) or by_h.get(rb)
        if rid:
            got[rid].append((vt, lb, rb))
        else:
            unclaimed.append((vt, lb, rb))
    present = {vt for vt, _, _ in mixins}
    stale = [(rid, vt) for rid, r in sorted(blocks.items()) for vt in r.get('vtables', ()) if vt not in present]
    rows = []
    for rid, r in sorted(blocks.items()):
        kind = r.get('kind', 'page')
        rows.append({'id': rid, 'kind': kind, 'mark': r.get('mark', 'U'), 'today': lbrb_today(r, files) if kind == 'page' else '-',
                     'indicator': r.get('indicator', ''), 'screens': r.get('screens', ''), 'classes': got.get(rid, []), 'note': r.get('note', '')})
    return rows, unclaimed, stale


def lbrb_lines(rows, unclaimed, stale, nmixins):
    lines = ['LB / RB census: %d input-mixin vtables with an LB slot 14 or RB slot 17 handler (image words: slot 1 sub_%08X, slot 8 sub_%08X, not sub_%08X)'
             % (nmixins, MIXIN_TICK, MIXIN_FILL, MIXIN_STUB)]
    for r in rows:
        cls = ', '.join('0x%08X (LB sub_%08X / RB sub_%08X)' % c for c in r['classes'][:4]) + (' (+%d)' % (len(r['classes']) - 4) if len(r['classes']) > 4 else '')
        lines.append('%-18s %-5s [%s] today %-7s screens %s' % (r['id'], r['kind'], r['mark'], r['today'], r['screens'] or '(none in q screens)'))
        if r['indicator']:
            lines.append('    indicator: %s' % r['indicator'])
        lines.append('    classes: %s' % (cls or '(no mixin slot: the page input reads the press word itself)'))
        if r['note']:
            lines.append('    note: %s' % r['note'])
    for vt, lb, rb in unclaimed:
        lines.append('unclaimed: vtable 0x%08X LB sub_%08X RB sub_%08X (no [lbrb] row names it: read its handlers, then add a row)' % (vt, lb, rb))
    for rid, vt in stale:
        lines.append('STALE: [lbrb.%s] names vtable 0x%08X, which the image does not hold as an LB / RB input mixin' % (rid, vt))
    k = collections.Counter(r['kind'] for r in rows)
    t = collections.Counter(r['today'] for r in rows if r['kind'] == 'page')
    lines.append('lbrb totals: %d rows (%s); page rows today: %s; %d classes claimed, %d unclaimed, %d stale'
                 % (len(rows), ', '.join('%s %d' % (x, k.get(x, 0)) for x in LBRB_KINDS), ', '.join('%s %d' % (x, t.get(x, 0)) for x in LBRB_STATES[:3]),
                    sum(len(r['classes']) for r in rows), len(unclaimed), len(stale)))
    return lines


def lacks(r):
    """what a screen lacks of the pair (click, hover-select): [] when it has both"""
    return [x for x in ('click', 'hover-select') if x not in r['state'] and r['state'] != 'click+hover-select']


def row_line(r):
    via = ''
    if r['via']:
        best = sorted(r['via'], key=lambda v: (v[3] != 'class', v[3] != 'hook', v[0] or 0, v[1]))[:3]
        via = '  via ' + '; '.join(('class rule: %s' % fl) if how == 'class' else 'unit %d sub_%08X %s %s' % (u, fn, how, fl) for u, fn, fl, how in best) \
            + (' (+%d)' % (len(r['via']) - 3) if len(r['via']) > 3 else '')
    return '%-34s %-11s %-20s lbrb %-8s%s' % (r['name'], r['widget'], r['state'], r.get('lbrb', '-'), via)


def render(rows, missing, skipped):
    view = [r for r in rows if lacks(r)] if missing else rows
    lines = [row_line(r) + ('  lacks ' + ' + '.join(lacks(r)) if missing else '') for r in view]
    if skipped:
        lines.append('mouse sources with no toml block (skipped): %s' % ', '.join(skipped))
    lines.append('shown %d of %d screens (state from the best-matching units of each screen; a shared helper a module only reads can colour a unit: see qscreens_mouse.py)' % (len(view), len(rows)))
    lines.append(totals_line(totals(rows)))
    return lines, view


def run(joined, units, purpose_of, c, rx, missing, show_all, as_json, top=6, lbrb=False):
    """the `screens --mouse` verb over the joined screens; purpose_of(c, unit) = the stored purpose. Prints; returns 0"""
    import json
    cfg = load_toml()
    files = read_files(cfg)
    if lbrb:
        data = read_image()
        if data is None:
            print('q screens --mouse --lbrb: no guest image at %s (the index build writes it)' % IMAGE)
            return 1
        mix = lbrb_mixins(data)
        rows, unclaimed, stale = lbrb_census(mix, cfg, files)
        if as_json:
            print(json.dumps({'rows': rows, 'unclaimed': unclaimed, 'stale': stale, 'mixins': len(mix)}, default=list))
        else:
            print('\n'.join(lbrb_lines(rows, unclaimed, stale, len(mix))))
        return 0
    tch, skipped = touches(cfg, files)
    view = [s for s in joined if not rx or rx.search(' | '.join([s['name']] + [h[0] for h in s['hits']]))]
    want = {e['unit'] for s in view for e in (s['units'] if show_all else s['units'][:top])}
    purposes = {u: purpose_of(c, u) for u in want}
    rows = add_lbrb(classify(view, tch, real_unit_funcs(units, want), purposes, show_all, top, cfg.get('class')), cfg, files)
    lines, shown = render(rows, missing, skipped)
    if as_json:
        print(json.dumps({'screens': shown, 'totals': totals(rows)}, default=list))
    else:
        print('\n'.join(lines))
    return 0


def real_unit_funcs(units, ids):
    ids = sorted(set(ids))
    out = collections.defaultdict(list)
    for i in range(0, len(ids), 500):
        part = ids[i:i + 500]
        for f, u in units.execute('select func,unit_id from units where unit_id in (%s)' % ','.join('?' * len(part)), part):
            out[u].append(f)
    return out
