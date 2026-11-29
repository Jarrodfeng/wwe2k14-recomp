r"""qreadnew (S111 lane PRERUN): what is new since a stored page, and the page built mechanically from it.

    py tools/q/q.py read system NAME --writer            (qreadwriter calls new_since_lines / skeleton_lines: the sections NEW SINCE THIS PAGE and SKELETON)
    py tools/q/q.py read page-build NAME --out FILE      the delta input a model needs ("unchanged" when nothing is new)
    py tools/q/q.py read page-build NAME --apply ANSWER [--model M]   merge the model's paragraphs into the mechanical page and store it (store-system)

NEW SINCE: every live claim of a member unit whose date (qclaimview.date_of) is later than the newest stored page's `when_`, and every stored reading
of a member unit with `when_` later than it. Each is marked by a PLAIN TEXT TEST, a lead for the writer, not a verdict:
  touches   the page's prose paragraphs it shares a strong token (sub_XXXXXXXX / 0xADDR) or 2+ content words (4+ letters, no stop words) with, or
            1 content word with a paragraph whose `(unit N)` citation names its unit
  contradicts-page   it touches a paragraph AND (names `supersedes` or carries a correction cue word: not, never, wrong, actually, instead ...)
  extends-page       it touches a paragraph and is not a contradiction
  new                it touches none
The page builder keeps the stored page's paragraphs verbatim except those a NEW SINCE item touches (the marked ones); a model rewrites only those and
adds a paragraph for new material. Mechanical parts are rebuilt from the store each time: `Corrected since the last page:` (the contradicts-page items),
`Members:` (unit, best purpose, [C] count), `facts:` (live [C] claims, one per unit round robin, 6 at most) and `open:` (open rows only, 5 at most).
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qclaimview  # noqa: E402
import qpagesize  # noqa: E402
import qreadsys  # noqa: E402

CORR_HEAD = 'Corrected since the last page:'
MEM_HEAD = 'Members:'
MAX_FACTS, MAX_OPEN = 6, 5
READ_CUT = 120          # a listed reading is one line, its purpose cut to this many characters
DELTA_MAX = 40000       # a delta file over this many bytes is split into one file per marked paragraph
STOP = set('that this with from have been were also then than they them their there which when what where into only does done will would '
           'such each both over under about after before while these those other more most some very same used uses using call calls called '
           'function functions unit units page value values field fields data'.split())
CUE = re.compile(r"\b(not|never|no longer|wrong|actually|instead|rather than|contrary|isn't|doesn't|does not|is not|false|incorrect|mistaken)\b", re.I)
STRONG = re.compile(r'sub_[0-9A-Fa-f]{8}|0x[0-9A-Fa-f]{6,8}')


def words(text):
    return {w for w in re.findall(r'[a-z][a-z0-9_]{3,}', text.lower()) if w not in STOP}


def strong(text):
    return {s.lower().replace('0x', 'sub_') if len(s) == 10 else s.lower() for s in STRONG.findall(text)}


def stored_raw(c, name):
    """(explain, model, when_) of the newest stored page, or None"""
    return c.execute('select explain,model,when_ from system_read where system=? order by id desc limit 1', (name,)).fetchone()


def paragraphs(explain):
    """the stored page's prose paragraphs: the open list and the mechanical blocks (Corrected / Members) cut off"""
    t = explain.split(qreadsys.OPEN_HEAD)[0]
    out = []
    for ln in t.split('\n'):
        if ln.startswith(CORR_HEAD) or ln.startswith(MEM_HEAD):
            break
        out.append(ln)
    return [p.strip() for p in re.split(r'\n\s*\n', '\n'.join(out)) if p.strip()]


def touches(text, unit, paras):
    tw, ts = words(text), strong(text)
    hit = []
    for i, p in enumerate(paras):
        cited = re.search(r'\bunits?\s+(?:[\d,\s]*?\b)?%d\b' % unit, p, re.I) is not None
        if (cited and tw & words(p)) or (ts & strong(p)) or len(tw & words(p)) >= 2:
            hit.append(i)
    return hit


ALSO_CLOSE = 0.75       # a second paragraph is named "also Pn" when its overlap score is at least this fraction of the primary's


def overlap(text, p):
    """word overlap score of an item with a paragraph: shared content words + 3 per shared strong token"""
    return len(words(text) & words(p)) + 3 * len(strong(text) & strong(p))


def primary(text, unit, paras, hit):
    """-> (primary paragraph index, [also indexes]): the touched paragraph with the highest overlap score (a paragraph citing the unit, then the lower
    index, breaks a tie); `also` = the other touched paragraphs whose score is >= ALSO_CLOSE of the primary's"""
    if not hit:
        return None, []
    sc = {h: overlap(text, paras[h]) for h in hit}
    p = max(hit, key=lambda h: (sc[h], cites(unit, paras[h]), -h))
    return p, [h for h in sorted(hit) if h != p and sc[h] >= ALSO_CLOSE * sc[p]]


def subject_words(name):
    toks = [t for t in re.split(r'[^a-z0-9]+', name.lower()) if t]
    return {t for t in toks if len(t) >= 3} or set(toks)


def is_own(text, unit, name, lat):
    """a claim / reading belongs on this page when its unit's best-reading system is this page (or unknown), or its own text names the page's subject words"""
    a = lat.get(unit)
    sy = (a.get('system') if a else '') or ''
    return (not sy) or sy == name or bool(subject_words(name) & set(re.findall(r'[a-z0-9]+', text.lower())))


def other_page(unit, lat):
    return ((lat.get(unit) or {}).get('system') or '?')


def pmark(i):
    """'P3' or 'P3 also P4' (primary paragraph, then close seconds)"""
    return 'P%d' % (i['prim'] + 1) + (' also ' + ','.join('P%d' % (h + 1) for h in i['also']) if i['also'] else '')


def cites(unit, p):
    return re.search(r'\bunits?\s+(?:[\d,\s]*?\b)?%d\b' % unit, p, re.I) is not None


def classify(text, unit, paras, supersedes=False):
    hit = touches(text, unit, paras)
    if hit and (supersedes or CUE.search(text)):
        return 'contradicts-page', hit
    return ('extends-page' if hit else 'new'), hit


def compute(c, name, inpage, members, unit_of, lat):
    """-> dict(when, model, paras, items). items: dicts unit, src, cls, text, hit, date. None when the page has no stored text"""
    raw = stored_raw(c, name)
    if raw is None:
        return None
    paras = paragraphs(raw[0])
    when = raw[2] or ''
    items = []
    keep, _n = qclaimview.live(inpage)
    for u in members:
        for r in qclaimview.rows_in_units(keep, [u], unit_of):
            d = qclaimview.date_of(r)
            if d and d > when:
                text = qclaimview.line(r, full=True)
                cls, hit = classify(str(r.get('claim') or ''), u, paras, bool(r.get('supersedes')))
                pr, al = primary(str(r.get('claim') or ''), u, paras, hit)
                items.append({'unit': u, 'src': 'claim', 'cls': cls, 'text': text, 'hit': hit, 'date': d, 'mark': str(r.get('mark') or '?'),
                              'cited': any(cites(u, paras[h]) for h in hit), 'prim': pr, 'also': al, 'own': is_own(text, u, name, lat),
                              'other': other_page(u, lat)})
        for pu, conf, because, w in c.execute('select purpose,confidence,because,when_ from unit_read where unit_id=? and when_>? order by id', (u, when)):
            cls, hit = classify(pu + ' ' + because, u, paras)
            pr, al = primary(pu + ' ' + because, u, paras, hit)
            items.append({'unit': u, 'src': 'reading', 'cls': cls, 'text': 'reading (%s, %s): %s' % (conf, w[:10], pu), 'hit': hit, 'date': w, 'mark': 'R',
                          'cited': any(cites(u, paras[h]) for h in hit), 'prim': pr, 'also': al, 'own': is_own(pu + ' ' + because, u, name, lat),
                          'other': other_page(u, lat)})
    return {'when': when, 'model': raw[1], 'paras': paras, 'items': items, 'explain': raw[0]}


def new_since_lines(d):
    """the NEW SINCE THIS PAGE section lines"""
    if d is None:
        return ['== NEW SINCE THIS PAGE', 'no stored page: nothing to diff against (write the page from the units below)', '']
    its = d['items']
    cnt = {k: sum(1 for i in its if i['cls'] == k) for k in ('new', 'extends-page', 'contradicts-page')}
    out = ['== NEW SINCE THIS PAGE (stored %s: %d new, %d extends-page, %d contradicts-page; marks by a plain text test = a lead for the writer, not a verdict)'
           % (d['when'], cnt['new'], cnt['extends-page'], cnt['contradicts-page'])]
    for u in sorted({i['unit'] for i in its}):
        out.append('unit %d:' % u)
        for i in (x for x in its if x['unit'] == u):
            out.append('  <%s%s> %s' % (i['cls'], (' ' + pmark(i)) if i['hit'] else '', i['text']))
    if not its:
        out.append('(nothing newer than the page)')
    out.append('')
    return out


def cnt_c(inpage, unit_of, u):
    keep, _n = qclaimview.live(inpage)
    return sum(1 for r in qclaimview.rows_in_units(keep, [u], unit_of) if str(r.get('mark') or '') == 'C')


def skeleton_lines(members, lat, inpage, unit_of):
    """the SKELETON section: the units in page order, best reading's one-line purpose, [C] claim count"""
    out = ['== SKELETON (units in page order: best reading purpose, [C] claims)']
    for u in members:
        a = lat.get(u)
        out.append('unit %d: %s  [C] %d' % (u, ' '.join(a['purpose'].split()) if a else '(no reading stored)', cnt_c(inpage, unit_of, u)))
    out.append('')
    return out


# ---------------------------------------------------------------- the page builder
def facts_of(members, inpage, unit_of):
    keep, _n = qclaimview.live(inpage)
    per = {}
    for u in members:
        cs = [r for r in qclaimview.newest_first(qclaimview.rows_in_units(keep, [u], unit_of)) if str(r.get('mark') or '') == 'C']
        if cs:
            per[u] = cs
    order = sorted(per, key=lambda u: (-len(per[u]), u))
    out = []
    k = 0
    while len(out) < MAX_FACTS and any(k < len(per[u]) for u in order):
        for u in order:
            if k < len(per[u]) and len(out) < MAX_FACTS:
                t = ' '.join(str(per[u][k].get('claim') or '').split()).replace('|', '/')
                out.append('- %s | from: unit %d | high' % (t if len(t) <= 220 else t[:217] + '...', u))
        k += 1
    return out


def open_lines(c, name):
    import qreadwriter
    return ['- ' + ' '.join(r['text'].split()) for r in qreadwriter.open_rows(c, name) if r['status'] == 'open'][:MAX_OPEN]


def listed(i):
    """an item the model must see: it touches a paragraph that cites its unit, or is a claim that contradicts the page. The rest is only counted."""
    return bool(i['hit']) and i.get('own', True) and (i.get('cited', False) or (i['src'] == 'claim' and i['cls'] == 'contradicts-page'))


def listed_items(d):
    """the listed items in file order (unit, then item order); an item's number in 'see item N' is its place here, from 1"""
    return [i for u in sorted({x['unit'] for x in d['items']}) for i in d['items'] if i['unit'] == u and listed(i)]


def marked(d):
    """{paragraph index: [listed items whose primary or also paragraph it is]}"""
    m = {}
    for i in d['items']:
        if not listed(i):
            continue
        for h in [i['prim']] + i['also']:
            m.setdefault(h, []).append(i)
    return m


def short_line(i):
    """a reading as ONE line: unit, best purpose cut to READ_CUT characters, confidence"""
    t = i['text']
    m = re.match(r'reading \(([^,]*), [^)]*\): (.*)$', t, re.S)
    conf, pu = (m.group(1), ' '.join(m.group(2).split())) if m else ('?', ' '.join(t.split()))
    return 'unit %d reading (%s): %s' % (i['unit'], conf, pu if len(pu) <= READ_CUT else pu[:READ_CUT - 3] + '...')


def summary_lines(items):
    """the counted rest: claims / readings of units the page shares with another page (one line per other page), readings in one line, claims per unit"""
    fo = {}
    for i in items:
        if not i.get('own', True) and not listed(i):
            fo[i['other']] = fo.get(i['other'], 0) + 1
    rd = [i for i in items if i['src'] == 'reading' and not listed(i) and i.get('own', True)]
    cl = {}
    for i in items:
        if i['src'] == 'claim' and not listed(i) and i.get('own', True):
            cl[i['unit']] = cl.get(i['unit'], 0) + 1
    out = ['%d claims / readings about units this page shares with %s: see %s' % (n, p, p) for p, n in sorted(fo.items())]
    if rd:
        out.append('%d new readings of units the page text does not mention (not listed)' % len(rd))
    if cl:
        out.append('%d new claims on units the paragraphs do not touch (not listed), per unit: %s; see q read system NAME --writer for the text'
                   % (sum(cl.values()), ', '.join('unit %d: %d' % (u, cl[u]) for u in sorted(cl))))
    return out


def para_part(name, d, m, idxs, head):
    """one delta file: the header, the listed items touching the paragraphs idxs, those paragraphs"""
    allx = listed_items(d)
    its = [i for i in allx if set([i['prim']] + i['also']) & set(idxs)]
    full = [i for i in its if i['prim'] in idxs]
    out = [head,
           'You rewrite ONLY the marked paragraphs P<n> below (fold in the items whose FIRST P is that paragraph; "also Pn" = a second paragraph with close word overlap; '
           '"see item N" = listed in full under its first paragraph) and add NEW: paragraphs for genuinely new material. See .claude/agents/system-writer.md, delta mode.', '']
    out.append('== NEW SINCE THIS PAGE, listed (%d items; readings cut to one line)' % len(full))
    for u in sorted({i['unit'] for i in its}):
        out.append('unit %d:' % u)
        for i in (x for x in its if x['unit'] == u):
            n = next(k for k, y in enumerate(allx) if y is i) + 1
            if i['prim'] in idxs:
                out.append('  [%d] <%s %s> %s' % (n, i['cls'], pmark(i), short_line(i) if i['src'] == 'reading' else i['text']))
            else:
                out.append('  [%d] see item %d (listed under P%d)' % (n, n, i['prim'] + 1))
    out += ['', '== MARKED PARAGRAPHS']
    for i in idxs:
        out += ['P%d (touched by %d item(s)):' % (i + 1, len(m[i])), d['paras'][i], '']
    return out


def delta_parts(name, d, limit=DELTA_MAX):
    """[(suffix, text)]: ONE delta file, or one per marked paragraph when the one file passes `limit` bytes.
    The counted rest (summary_lines) goes into the first file only."""
    m = marked(d)
    head = 'PAGE DELTA: %s   (stored %s by %s; %d paragraphs, %d marked, %d kept verbatim and not shown)' % (
        name, d['when'], d['model'] or '?', len(d['paras']), len(m), len(d['paras']) - len(m))
    rest = summary_lines(d['items'])
    tail = ['', '== COUNTED, NOT LISTED'] + rest if rest else []
    one = para_part(name, d, m, sorted(m), head) + tail
    if not m:
        one.append('(no paragraph marked: only NEW: paragraphs, if any)')
    txt = '\n'.join(one) + '\n'
    if len(txt.encode('utf-8')) <= limit or len(m) < 2:
        return [('', txt)]
    parts = []
    for k, i in enumerate(sorted(m)):
        h = head + '   SECTION %d of %d: paragraph P%d only' % (k + 1, len(m), i + 1)
        parts.append(('.p%d' % (i + 1), '\n'.join(para_part(name, d, m, [i], h) + (tail if k == 0 else [])) + '\n'))
    return parts


def delta_input(name, d):
    """the delta text in one piece (see delta_parts for the size split)"""
    return delta_parts(name, d, limit=1 << 60)[0][1]


def parse_answer(text):
    """-> ({n: text} rewritten paragraphs, [new paragraph texts], [dropped n])"""
    rew, new, drop, cur = {}, [], [], None
    for ln in text.splitlines():
        m = re.match(r'^\s*P(\d+)\s*:\s*(.*)$', ln)
        n = re.match(r'^\s*NEW\s*:\s*(.*)$', ln)
        dr = re.match(r'^\s*DROP\s+P(\d+)\b', ln)
        if m:
            cur = ('P', int(m.group(1)))
            rew[cur[1]] = [m.group(2)]
        elif n:
            cur = ('N', len(new))
            new.append([n.group(1)])
        elif dr:
            drop.append(int(dr.group(1)))
            cur = None
        elif cur and not re.match(r'^\s*#', ln):
            (rew[cur[1]] if cur[0] == 'P' else new[cur[1]]).append(ln)
    j = lambda ls: '\n'.join(ls).strip()      # noqa: E731
    return {k: j(v) for k, v in rew.items() if j(v)}, [j(v) for v in new if j(v)], drop


def assemble(name, c, d, inpage, members, unit_of, lat, answer=''):
    """the page text in the system-writer answer format (store-system parses it) + [warnings]"""
    rew, new, drop = parse_answer(answer)
    m = marked(d)
    warn = ['P%d is marked but the answer did not rewrite it: kept verbatim' % (i + 1) for i in sorted(m) if (i + 1) not in rew and (i + 1) not in drop]
    paras = []
    for i, p in enumerate(d['paras']):
        if (i + 1) in drop:
            continue
        paras.append(rew.get(i + 1, p))
    paras += new
    bad = qpagesize.over_limit(paras)             # S111 PAGESIZE: the page's prose has a size; over it the model condenses, it does not append
    if bad:
        raise qpagesize.OverLimit('%s: %s' % (name, bad))
    corr = qpagesize.capped_corrected(['- unit %d: %s' % (i['unit'], i['text']) for i in d['items'] if i['cls'] == 'contradicts-page'], name)
    out = ['## system: %s' % name, 'explain:', '\n\n'.join(paras)]
    if corr:
        out += ['', CORR_HEAD] + corr
    out += ['', MEM_HEAD]
    mrows = []
    for u in members:
        a = lat.get(u)
        k = cnt_c(inpage, unit_of, u)
        mrows.append((u, '- unit %d: %s [C] %d' % (u, ' '.join(a['purpose'].split()) if a else '(no reading)', k), k))
    out += qpagesize.capped_members(mrows, name)
    out += ['facts:'] + (facts_of(members, inpage, unit_of) or ['none'])
    out += ['open:'] + (open_lines(c, name) or ['none'])
    return '\n'.join(out) + '\n', warn


def load(c, name, rows, unit_of):
    lat = qreadsys.latest_units(c)
    members = sorted(qclaimview.page_units(c, name))
    inpage = qclaimview.rows_in_units(rows, members, unit_of)
    qclaimview.file_dates(inpage)
    return lat, members, inpage, compute(c, name, inpage, members, unit_of, lat)


def main(rest):
    import qread

    def opt(f):
        return rest[rest.index(f) + 1] if f in rest and rest.index(f) + 1 < len(rest) else None
    pos = [a for i, a in enumerate(rest) if not a.startswith('--') and (i == 0 or rest[i - 1] not in ('--out', '--apply', '--model'))]
    if not pos or not (opt('--out') or opt('--apply')):
        raise qread.ReadError('q read page-build NAME --out FILE | --apply ANSWER [--model M]')
    c = qread.open_ro()
    if c is None:
        raise qread.ReadError('nothing stored yet')
    name = qreadsys.bare_page_name(c, pos[0])
    lat, members, inpage, d = load(c, name, qclaimview.all_rows(), qclaimview.unit_index())
    if d is None:
        raise qread.ReadError('q read page-build %s: no stored page (use q read system %s --writer and write it whole)' % (name, name))
    if opt('--apply'):
        with open(opt('--apply'), encoding='utf-8', errors='replace') as fh:
            ans = fh.read()
        try:
            text, warn = assemble(name, c, d, inpage, members, unit_of=qclaimview.unit_index(), lat=lat, answer=ans)
        except qpagesize.OverLimit as e:
            c.close()
            raise qread.ReadError(str(e))
        c.close()
        r = qreadsys.store_system(text, opt('--model') or 'page-build')
        for w in warn:
            print('warning: ' + w)
        print('page-build: stored %s (%s), %d facts, skipped %s' % (name, ' '.join(r['parsed']) or 'NOTHING PARSED', r['facts'], r['skipped'] or 'none'))
        return 0 if r['parsed'] else 1
    c.close()
    if not d['items']:
        print('unchanged')
        return 0
    parts = delta_parts(name, d)
    os.makedirs(os.path.dirname(os.path.abspath(opt('--out'))), exist_ok=True)
    for suf, text in parts:
        with open(opt('--out') + suf, 'w', encoding='utf-8', newline='\n') as fh:
            fh.write(text)
        print('wrote %s: %d bytes (%d items, %d marked paragraphs)%s' % (opt('--out') + suf, len(text.encode('utf-8')), len(d['items']), len(marked(d)),
                                                                        '' if len(parts) == 1 else '  [section: one model call each; answers may be joined for --apply]'))
    return 0
