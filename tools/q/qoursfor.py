r"""q ours for UNIT|sub_X ... (S111 OURSFOR, step 3 of a bug fix: cause -> OUR code site): every place in OUR code that depends on a game unit or function,
found mechanically, one line per site with its evidence kind.

    py tools\q\q.py ours for unit:4638 | 4638 | sub_8250E110 | 0x8250E110 [more targets] [--kind K,K] [--limit N | --all] [--per-unit N] [--json]

A target is a unit id (`unit:N` or bare digits) or a game function address (that one function). The kinds, best evidence first:
  hook      our REX_HOOK / REX_HOOK_RAW on a member function, a config\*.toml [[midasm_hook]] whose address lies in one (the hook function's name), or a comment-level
            hook pair (qpairs why `hook ...`)                                                    (qpairs rows + the toml files)
  replaces  our WWE2K14_NATIVE_FN native copy of a member, or a `T(op, Call, sub_X, ..)` row of our replay dispatch table (src\nf\replay_native.h) naming one
  reads     our guest-read site (q feed's rows: ReadWord / Ld32 / ctx.rN ...) whose game WRITER of the field / global it reads is a member (K absolute word,
            G global-rooted, T hook-argument typed; the writer function is named)                (qfeed.collect + the fields index)
  follows   our function whose newest stored `follows:` answer (q ours sheet / verdict store) names a member  (qourssheet.follows_index)
  cited     our function / constant whose comment, code or claim row names a member address (q pairs: MIRRORS > WATCHES > CITES; `(file scope)` = a comment
            above no function)
  fields    [L] our function that reads >= 2 of the guest struct fields (root + byte offset) the unit's functions read on the same struct, those being at least
            half of the smaller side (S111 FIELDJOIN, tools\q\qfieldjoin.py: the feed rows + the named offset constants of a struct header, against the field
            index). A link from shared reads, not a citation; the weakest kind; at most 8 a target, most shared first. q gamediff's UNREAD lists what such a
            function never reads.
A unit with no site prints `0 sites`. Lines name file + function, never a line number (q pairs has the line for a cited row).  Callers: q look sub_X (the
`ours` part), q read show UNIT, q brief (the `site` section).
"""
import collections
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qnames  # noqa: E402

KINDS = ('hook', 'replaces', 'reads', 'follows', 'cited', 'fields')
MAX_FIELDS = 8
PRECISE = ('comment', 'code', 'claim', 'seam-why')
RELRANK = {'MIRRORS': 0, 'WATCHES': 1, 'CITES': 2}
HOOK_TEXT = re.compile(r'REX_HOOK\w*\s*\(')
NATIVE_TEXT = re.compile(r'WWE2K14_NATIVE_FN\s*\(')
T_RE = re.compile(r'^\s*T\((\d+),\s*(Call|Fall|Exit),\s*(sub_[0-9A-Fa-f]{8})\b')
DEFAULT_LIMIT = 30


class OursForError(Exception):
    pass


# ---------------------------------------------------------------------------------------------------------------- targets
def resolve(arg):
    """-> {'label', 'uid', 'members': [addr], 'lo', 'hi'} for `unit:N` / digits (a unit) or an address (one function)"""
    import qnames
    import qunits
    m = re.fullmatch(r'(?:unit:?)?(\d{1,6})', arg.strip())
    uc = qunits.open_units()
    if m:
        uid = int(m.group(1))
        row = uc.execute('select lo, hi, n_funcs from unit where unit_id=?', (uid,)).fetchone()
        if not row:
            raise OursForError('no unit %d' % uid)
        mem = [r[0] for r in uc.execute('select func from units where unit_id=? order by func', (uid,))]
        return {'label': 'unit %d (0x%08X..0x%08X, %d functions)' % (uid, row[0], row[1], row[2]), 'uid': uid, 'members': mem, 'lo': row[0], 'hi': row[1]}
    a = qnames.parse_addr(arg)
    if a is None:
        raise OursForError('%r is neither a unit id (unit:N) nor a game function address (sub_X | 0xADDR)' % arg)
    ix = qnames.ro(qnames.INDEX_DB)
    o = qnames.owner(ix, a) or a
    return {'label': 'sub_%08X' % o, 'uid': None, 'members': [o], 'lo': o, 'hi': o}


def owner_fn():
    """-> f(addr) -> the function start holding addr (None: none)"""
    import qnames
    ix = qnames.ro(qnames.INDEX_DB)
    cache = {}

    def of(a):
        if a not in cache:
            cache[a] = qnames.owner(ix, a)
        return cache[a]
    return of


# ---------------------------------------------------------------------------------------------------------------- the five kinds
def strip_name(n):
    return re.sub(r'\(.*$', '', n or '').strip()


def pair_sites(root, members, lo, hi, owner):
    """(a) hook, (e) replaces and (c) cited: the rows of q pairs whose game address lies in a member function"""
    import qpairs
    con, _info = qpairs.update(root)
    out = []
    try:
        top = '%08X' % (hi + 0x10000)
        rows = con.execute("SELECT * FROM pairs WHERE game BETWEEN ? AND ? AND src IN (%s)" % ','.join('?' * len(PRECISE)),
                           ('%08X' % lo, top) + PRECISE).fetchall()
        for r in rows:
            f = owner(int(r['game'], 16))
            if f not in members:
                continue
            why = r['why'] or ''
            if NATIVE_TEXT.search(r['text'] or ''):
                kind = 'replaces'
            elif HOOK_TEXT.search(r['text'] or '') or why.startswith('hook'):
                kind = 'hook'
            else:
                kind = 'cited'
            out.append({'kind': kind, 'file': r['file'], 'func': strip_name(r['ours']) or '(file scope)', 'game': f, 'off': r['off'] or '',
                        'note': '%s, %s' % (r['rel'], r['src'])})
    finally:
        con.close()
    return out


def midasm_sites(root, members, owner):
    """(a) hook: config\\*.toml [[midasm_hook]] entries whose address lies in a member function; the hook function's file is the one q pairs knows"""
    import tomllib
    cfg = os.path.join(root, 'config')
    out = []
    if not os.path.isdir(cfg):
        return out
    for fn in sorted(os.listdir(cfg)):
        if not fn.endswith('.toml'):
            continue
        try:
            with open(os.path.join(cfg, fn), 'rb') as f:
                d = tomllib.load(f)
        except (OSError, ValueError):
            continue
        for h in d.get('midasm_hook', []) or []:
            a = h.get('address')
            if not isinstance(a, int):
                continue
            f = owner(a)
            if f in members:
                out.append({'kind': 'hook', 'file': 'config/' + fn, 'func': h.get('name', '?'), 'game': f, 'off': '%X' % (a - f) if a != f else '',
                            'note': 'midasm_hook at 0x%08X' % a})
    return out


def replay_sites(root, members):
    """(e) replaces: our replay dispatch table rows `T(op, Call, sub_X, ..)` whose handler is a member"""
    p = os.path.join(root, 'src', 'nf', 'replay_native.h')
    out = []
    try:
        with open(p, encoding='utf-8', errors='replace') as f:
            lines = f.read().split('\n')
    except OSError:
        return out
    for ln in lines:
        m = T_RE.match(ln)
        if m and m.group(2) == 'Call':
            h = int(m.group(3)[4:], 16)
            if h in members:
                out.append({'kind': 'replaces', 'file': 'src/nf/replay_native.h', 'func': 'replay dispatch table op %s' % m.group(1), 'game': h, 'off': '',
                            'note': 'row Call, the replay interpreter case'})
    return out


def follows_sites(root, members):
    """(d) follows: the stored `follows:` answers (OURS100 readings) that name a member"""
    import qnames
    import qourssheet
    fol = qourssheet.follows_index(root)
    if not fol and os.path.normcase(root) != os.path.normcase(qnames.MAIN):
        fol = qourssheet.follows_index(qnames.MAIN)
    out = []
    for f in members:
        for fl, nm, model in fol.get(f, ()):
            out.append({'kind': 'follows', 'file': fl, 'func': strip_name(nm), 'game': f, 'off': '', 'note': 'stored reading, %s' % model})
    return out


# ---- (b) reads: q feed's rows whose game writer is a member --------------------------------------------------------------------------------------------
def writer_funcs(W, r):
    """the set of game functions that write what the feed row r reads (status K / G / T); empty for the other statuses"""
    st = r['status']
    if not W.ok or r['off'] == '':
        return set()
    off = int(r['off'])
    if st == 'K':
        return {f for (f,) in W.con.execute("select distinct r.func from rows r where r.off=? and r.rw='W' and r.root=?", (off, W.root_id.get('K', -1)))}
    m = re.match(r'\d+@(g:[0-9A-F]{8}|vt)(?:\(sub_([0-9A-F]{8}) a(\d+)\))?$', r['writers'] or '')
    if not m or st not in ('G', 'T'):
        return set()
    how = m.group(1)
    if how.startswith('g:'):
        sql = ("select distinct r.func from rows r join roots ro on ro.id=r.root where r.off=? and r.rw='W' and (ro.text=?"
               + (" or exists (select 1 from argflow af join roots gr on gr.id=af.groot where af.func=r.func and af.argroot=r.root and gr.text=?)"
                  if W.has_flow else '') + ')')
        return {f for (f,) in W.con.execute(sql, (off, how, how) if W.has_flow else (off, how))}
    rid = W.root_id.get('a%d' % (int(m.group(3)) - 3)) if m.group(3) else None
    if rid is None or not m.group(2):
        return set()
    hook = int(m.group(2), 16)
    vts = [v for (v,) in W.con.execute('select distinct vt from objtype where root=? and (func=? or func=0)', (rid, hook))]
    if not vts:
        return set()
    sql = ("select distinct r.func from rows r where r.off=? and r.rw='W' and exists (select 1 from objtype o where o.vt in (%s) "
           "and o.root=r.root and (o.func=r.func or o.func=0))" % ','.join(str(int(v)) for v in vts))
    return {f for (f,) in W.con.execute(sql, (off,))}


def _feed_stamp(qfeed):
    """the cache key: the stamps of every feed-scope file, of the fields index, and of the code that builds the table"""
    import qcodestamp
    import qcontent     # S115 QTAIL: each feed file's bytes, not its mtime (equal in every checkout)
    parts = []
    for p in qfeed.scope_files():
        s = qcontent.stamp(p)
        parts.append('%s:%s' % (os.path.relpath(p, qfeed.ROOT), s) if s else p)
    try:
        st = os.stat(qfeed.DB)
        parts.append('db:%d:%d' % (st.st_size, st.st_mtime_ns))
    except OSError:
        parts.append('db:none')
    return '|'.join(parts) + '|code=' + qcodestamp.stamp('qoursfor.py', 'qfeed.py')


def feed_reads(root=ROOT):
    """-> {writer function: [{file, func, off, reader, status}]}: every feed row with a K / G / T status, keyed by each game function that writes it
    (12 s cold: cached in out\\harness\\index\\oursfor_reads.json of the checkout, keyed on the feed files, the fields index and this code)"""
    import hashlib
    import qfeed
    key = hashlib.sha1(_feed_stamp(qfeed).encode('utf-8')).hexdigest()
    path = os.path.join(root, 'out', 'harness', 'index', 'oursfor_reads.json')
    import qcontent     # S115 QTAIL: a worktree without the cache starts from main's copy (read only when its key matches)
    qcontent.seed(root, path)
    try:
        with open(path, encoding='utf-8') as f:
            d = json.load(f)
        if d.get('key') == key:
            return {int(k): v for k, v in d['by'].items()}
    except (OSError, ValueError, KeyError):
        pass
    rows, _files, _prims, W = qfeed.collect()
    by = collections.defaultdict(list)
    for r in rows:
        if r['kind'] != 'field' or r['status'] not in ('K', 'G', 'T'):
            continue
        for f in writer_funcs(W, r):
            by[f].append({'file': r['file'], 'func': r['func'], 'off': r['off'], 'addr': r['addr'], 'reader': r['reader'], 'status': r['status']})
    try:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        tmp = path + '.tmp%d' % os.getpid()
        with open(tmp, 'w', encoding='utf-8') as f:
            json.dump({'key': key, 'by': {str(k): v for k, v in by.items()}}, f)
        os.replace(tmp, path)
    except OSError:
        pass
    return dict(by)


def read_sites(members, reads):
    out = []
    seen = {}
    for f in members:
        for x in reads.get(f, ()):
            k = (x['file'], x['func'], f)
            if k in seen:
                seen[k]['note'] += ', ' + x['addr']
                continue
            seen[k] = {'kind': 'reads', 'file': x['file'], 'func': x['func'] or '(file scope)', 'game': f, 'off': '',
                       'note': 'writer of %s [%s %s]' % (x['addr'], x['status'], x['reader'])}
            out.append(seen[k])
    return out


# ---- (f) fields: our functions that read the same guest struct fields as the members (qfieldjoin) ---------------------------------------------------------
def fields_sites(members, join=None, cap=MAX_FIELDS):
    """[L] sites: the functions of ours linked to the members by shared (root, offset) reads, most shared first, at most `cap`"""
    import qfieldjoin
    join = join or qfieldjoin.real_join()
    out = []
    for l in join.links(sorted(members))[:cap]:
        out.append({'kind': 'fields', 'file': l['file'], 'func': l['func'], 'game': l['game'], 'off': '', 'n': len(l['shared']),
                    'note': '[L] shares %d of the %d fields the game reads of %s (%s)' % (len(l['shared']), l['n_unit'], l['root'],
                                                                                      ' '.join(qfieldjoin.fmt_off(l['root'], o) for o in l['shared'][:6]))})
    return out


# ---------------------------------------------------------------------------------------------------------------- the whole answer
def collect(root, target, owner, reads_fn=feed_reads, follows_fn=follows_sites, kinds=KINDS, fields_fn=None):
    """-> the sites of one target, deduped and ranked (kind order, then relation, then file)"""
    members, lo, hi = set(target['members']), target['lo'], target['hi']
    s = []
    if {'hook', 'replaces', 'cited'} & set(kinds):
        s += pair_sites(root, members, lo, hi, owner)
        s += midasm_sites(root, members, owner)
        s += replay_sites(root, members)
    if 'reads' in kinds:
        s += read_sites(members, reads_fn())
    if 'follows' in kinds:
        s += follows_fn(root, members)
    if 'fields' in kinds:
        s += (fields_fn or fields_sites)(members)
    seen, out = set(), []
    for x in s:
        if x['kind'] not in kinds:
            continue
        k = (x['kind'], x['file'], x['func'], x['game'])
        if k in seen:
            continue
        seen.add(k)
        out.append(x)
    rel = lambda x: RELRANK.get(x['note'].split(',')[0], 3)
    out.sort(key=lambda x: (KINDS.index(x['kind']), rel(x), -x.get('n', 0), x['func'].startswith('(file scope'), x['file'], x['func']))
    return out


def fmt_site(x):
    g = 'sub_%08X%s' % (x['game'], ('+0x' + x['off']) if x['off'] else '')
    return '  %-8s %s  %s  -> %s   [%s]' % (x['kind'], x['file'], x['func'], g, x['note'])


def render(label, sites, limit, call):
    kc = collections.Counter(x['kind'] for x in sites)
    if not sites:
        return ['ours for %s: 0 sites (no hook, replacement, read, follows or citation of ours ties to it)' % label]
    out = ['ours for %s: %d sites (%s)' % (label, len(sites), ', '.join('%s %d' % (k, kc[k]) for k in KINDS if kc[k]))]
    out += [fmt_site(x) for x in sites[:limit]]
    if len(sites) > limit:
        out.append('  ... %d more sites; all: %s' % (len(sites) - limit, call))
    return out


def sites_for(arg, root=ROOT, kinds=KINDS, reads_fn=feed_reads, follows_fn=follows_sites, owner=None, target=None):
    target = target or resolve(arg)
    return target, collect(root, target, owner or owner_fn(), reads_fn, follows_fn, kinds)


def show_lines(arg, limit=6, root=ROOT):
    """the `ours:` lines of q read show / q look: [] when the unit has no site"""
    target, sites = sites_for(arg, root)
    if not sites:
        return []
    return render(target['label'], sites, limit, 'q ours for %s --all' % arg)


def main(argv, root=ROOT):
    kinds, limit, per_unit, js = KINDS, DEFAULT_LIMIT, None, False
    targets = []
    i = 0
    while i < len(argv):
        a = argv[i]
        if a in ('--kind', '--limit', '--per-unit') and i + 1 < len(argv):
            if a == '--kind':
                kinds = tuple(k for k in argv[i + 1].split(',') if k)
                bad = [k for k in kinds if k not in KINDS]
                if bad:
                    raise OursForError('--kind %s: the kinds are %s' % (','.join(bad), ' '.join(KINDS)))
            elif not argv[i + 1].isdigit():
                raise OursForError('%s wants a number' % a)
            elif a == '--limit':
                limit = int(argv[i + 1])
            else:
                per_unit = int(argv[i + 1])
            i += 2
        elif a == '--all':
            limit = 10 ** 9
            i += 1
        elif a == '--json':
            js = True
            i += 1
        elif a in ('-h', '--help'):
            print(__doc__)
            return 0
        elif a.startswith('--'):
            raise OursForError('unknown option %s (q ours for -h)' % a)
        else:
            targets.append(a)
            i += 1
    if not targets:
        raise OursForError('give a unit (unit:N) or a function (sub_X): q ours for unit:4638 | sub_8250E110 (q ours for -h)')
    seen, res = set(), []
    owner = owner_fn()
    reads = None
    if 'reads' in kinds:
        reads = feed_reads()
    for t in targets:
        tg = resolve(t)
        key = tg['uid'] if tg['uid'] is not None else tuple(tg['members'])
        if key in seen:
            continue
        seen.add(key)
        res.append((t, tg, collect(root, tg, owner, (lambda: reads) if reads is not None else feed_reads, follows_sites, kinds)))
    if js:
        print(json.dumps([{'target': t, 'label': tg['label'], 'sites': s} for t, tg, s in res], indent=1, default=str))
        return 0
    lim = per_unit if per_unit is not None else limit
    for t, tg, s in res:
        for ln in render(tg['label'], s, lim, 'q ours for %s --all' % t):
            print(ln)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except OursForError as e:
        print('q ours for: %s' % e, file=sys.stderr)
        sys.exit(2)
