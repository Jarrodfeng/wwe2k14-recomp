#!/usr/bin/env python3
r"""S115 CENSUS: what a CHANGE costs the compiler, from logs that already exist (0 compiles, 0 game runs).

  py -I tools\compile\census.py [--logs-root DIR] [--repo DIR] [--json FILE] [--md FILE] [--git-log FILE] [--deps-dump FILE]
                                [--deps-tree DIR] [--now EPOCH] [--recent N]

Inputs (all read only; nothing is run inside a build tree):
  - every `.ninja_log` under <logs-root>\out\ (and <logs-root>\.claude\worktrees\*\out\): per unit and tree, the median of the unit's
    last --recent entries (end - start). A tree counts when its CMakeCache's CMAKE_HOME_DIRECTORY is one of our checkouts (it holds
    src\ and is not under thirdparty); PC and Android (a tree path holding `android`) are kept apart. Our units = sources under
    src\ tools\ probes\ equiv\; generated\ recomp units are kept one by one for the fan-in and shown as ONE row "generated".
  - include fan-in: the binary `.ninja_deps` (v3 / v4) of the newest stream-free PC game tree (WWE2K14_KEEP_STREAM:BOOL=OFF, or no such
    entry: S115 STREAMDEL, a tree configured since has no stream option and is the one game build), parsed
    here (no ninja is run), or a text `ninja -t deps` dump (--deps-dump).
  - git churn: commits per file in the last 30 / 90 days (`git log --format=@%ct --name-only`, or --git-log FILE in that format).
  - proof step times: every out\prove\<stamp>\result.json (main checkout, out\wt\*, worktrees) and out\s112\proof_census.txt;
    the release split from out\release\make_v*.log / android_v*.log; lines of out\s112\lane_time_audit.txt; out\s112\lane_classes.txt.
  - stream-only marks (S115 STREAMDEL: the keep_stream lists are gone): tools\q\qfeedstream.py's set, the files only the command stream's units
    reach (the units the frame viewer still compiles, tools\fview\session_deps.txt, and src\renderer_adapter\): its .cpp are the units, the rest the headers.
Cost model:
  compile(u) = the median over the COMPARABLE trees (PC, stream-free, not a coverage build) of u's per-tree medians, else the median
  over all its PC trees (S115 CENSUS review: one tree's last 1-2 entries swing with whatever else the machine ran; a recompacted
  .ninja_log keeps about one entry per output, so "the last N" is mostly one or two; the coverage build is instrumented).
  Stream-only units (qfeedstream's set: the game build does not compile them) are left out of the share
  totals, the pinning list and the units table (still in census.json).
  header h: serial = sum compile(u) over the units including h; critical = the max single unit; monthly = churn_30d(h) x serial.
  unit u: monthly = churn_30d(u) x compile(u).
  attributable(u) = compile(u) x (churn_30d(u) + sum churn_30d(h) over the headers u includes): the pinning rank and main.cpp's share.
  per-commit (beside it): each commit of the last 30 days recompiles each reached unit ONCE, however many of its headers it touched.
Outputs: --json (default <logs-root>\out\s115\census.json) and --md (default <repo>\docs\research\s115\CENSUS.md)."""
import argparse
import glob
import json
import os
import re
import statistics
import struct
import subprocess
import sys
import time

OURS = ('src', 'tools', 'probes', 'equiv')
UNIT_EXT = ('.cpp', '.cc', '.c', '.cxx')
BIG_LO, BIG_HI = 230 * 1024, 350 * 1024
NAMED_BIG = ('src/renderer_scene/front_end.cpp', 'src/assets/view/viewer_main.cpp',
             'src/launcher_mobile/mobile_main.cpp')
MAIN = 'src/main.cpp'


def norm(p):
    return p.replace('\\', '/')


def med(xs):
    return float(statistics.median(xs)) if xs else 0.0


# ---------------------------------------------------------------- build trees and .ninja_log

def read_cache(tree):
    out = {}
    p = os.path.join(tree, 'CMakeCache.txt')
    if not os.path.isfile(p):
        return out
    with open(p, encoding='utf-8', errors='replace') as f:
        for line in f:
            m = re.match(r'^(CMAKE_HOME_DIRECTORY|WWE2K14_KEEP_STREAM):[A-Z]+=(.*)$', line.strip())
            if m:
                out[m.group(1)] = m.group(2)
    return out


def find_ninja_logs(logs_root, max_depth=7):
    starts = [os.path.join(logs_root, 'out')] + glob.glob(os.path.join(logs_root, '.claude', 'worktrees', '*', 'out'))
    found = []
    for s in starts:
        base = s.rstrip('\\/').count(os.sep)
        for dp, dns, fns in os.walk(s):
            if '.ninja_log' in fns:
                found.append(os.path.join(dp, '.ninja_log'))
            depth = dp.rstrip('\\/').count(os.sep) - base
            dns[:] = [] if depth >= max_depth else [d for d in dns if d not in ('CMakeFiles', 'generated', '_deps', 'prove')]
    return sorted(set(found))


def checkout_of(home):
    """The checkout a tree's CMAKE_HOME_DIRECTORY lies in (itself or up to 3 parents holding src\\ and tools\\), or None
    (a third-party project). A sub-project of ours (src\\launcher_mobile) gives its checkout and the prefix 'src/launcher_mobile'."""
    if not home:
        return None
    h = norm(home).lower()
    if '/thirdparty/' in h + '/' or '/third_party/' in h + '/':
        return None
    d = os.path.normpath(home)
    for _ in range(4):
        if os.path.isdir(os.path.join(d, 'src')) and os.path.isdir(os.path.join(d, 'tools')):
            return d
        d = os.path.dirname(d)
    return None


def unit_of_output(out, prefix=''):
    """`CMakeFiles/<t>.dir/<src>.obj|.o` of the top project -> ('ours', 'src/x.cpp') | ('generated', 'generated/x.cpp') | None.
    prefix: the project's folder in the checkout when the project is a sub-project of ours ('src/launcher_mobile')."""
    m = re.match(r'^CMakeFiles/[^/]+\.dir/(.+)\.(obj|o)$', norm(out))
    if not m:
        return None
    rest = m.group(1)
    if prefix and not re.match(r'^[A-Za-z]_/', rest):
        rest = prefix + '/' + rest
    if re.match(r'^[A-Za-z]_/', rest):                     # an absolute path, mangled by cmake (C_/Users/...)
        low = '/' + rest
        if '/thirdparty/' in low or '/third_party/' in low:
            return None
        mm = re.search(r'/(src|tools|probes|equiv|generated)/', low)
        if not mm:
            return None
        rest = low[mm.start() + 1:]
    if '/third_party/' in '/' + rest.lower() or '/thirdparty/' in '/' + rest.lower():
        return None                                         # a sub-project's third-party object (cmake's hashed folder for a long path)
    top = rest.split('/', 1)[0]
    if top == 'generated':
        return ('generated', rest)
    if top in OURS and rest.lower().endswith(UNIT_EXT):
        return ('ours', rest)
    return None


def parse_ninja_log(path, recent, prefix=''):
    """-> {unit: [ms of its last `recent` entries]} for our units and generated units."""
    entries = {}
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            if line.startswith('#'):
                continue
            parts = line.rstrip('\n').split('\t')
            if len(parts) < 4:
                continue
            try:
                ms = int(parts[1]) - int(parts[0])
            except ValueError:
                continue
            u = unit_of_output(parts[3], prefix)
            if u:
                entries.setdefault(u[1], []).append(ms)
    return {u: v[-recent:] for u, v in entries.items()}


def load_trees(logs_root, recent):
    trees = []
    for lp in find_ninja_logs(logs_root):
        tree = os.path.dirname(lp)
        cache = read_cache(tree)
        home = cache.get('CMAKE_HOME_DIRECTORY', '')
        rel = norm(os.path.relpath(tree, logs_root))
        entry = {'tree': rel, 'path': tree, 'home': home, 'stream': cache.get('WWE2K14_KEEP_STREAM', 'OFF'),   # S115 STREAMDEL: no entry = configured since: the one (stream-free) build
                 'platform': 'android' if 'android' in rel.lower() else 'pc', 'mtime': os.path.getmtime(lp),
                 'deps_mtime': os.path.getmtime(os.path.join(tree, '.ninja_deps')) if os.path.isfile(os.path.join(tree, '.ninja_deps')) else 0}
        co = checkout_of(home)
        if not co:
            entry['skipped'] = 'not our project (CMAKE_HOME_DIRECTORY %s)' % (home or 'missing')
            trees.append(entry)
            continue
        prefix = norm(os.path.relpath(os.path.normpath(home), co))
        entry['prefix'] = '' if prefix == '.' else prefix
        units = parse_ninja_log(lp, recent, entry['prefix'])
        entry['units'] = {u: med(v) / 1000.0 for u, v in units.items()}
        entry['n_units'] = len(units)
        trees.append(entry)
    return trees


# ---------------------------------------------------------------- deps

def parse_ninja_deps(path):
    """The binary .ninja_deps (v3 / v4) -> {output path: [input paths]} (the last record of each output wins)."""
    with open(path, 'rb') as f:
        data = f.read()
    sig = b'# ninjadeps\n'
    if not data.startswith(sig):
        raise ValueError('%s: not a ninja deps log' % path)
    ver = struct.unpack_from('<i', data, len(sig))[0]
    if ver not in (3, 4):
        raise ValueError('%s: deps log version %d (3 / 4 known)' % (path, ver))
    mt = 8 if ver == 4 else 4
    pos = len(sig) + 4
    paths, deps = [], {}
    while pos + 4 <= len(data):
        head = struct.unpack_from('<I', data, pos)[0]
        pos += 4
        size = head & 0x7FFFFFFF
        if pos + size > len(data):
            break                                           # a torn tail (ninja killed while writing): stop
        rec = data[pos:pos + size]
        pos += size
        if head & 0x80000000:
            out_id = struct.unpack_from('<i', rec, 0)[0]
            n = (size - 4 - mt) // 4
            ids = struct.unpack_from('<%di' % n, rec, 4 + mt) if n > 0 else ()
            deps[out_id] = ids
        else:
            paths.append(rec[:-4].rstrip(b'\0').decode('utf-8', 'replace'))
    out = {}
    for oid, ids in deps.items():
        if 0 <= oid < len(paths):
            out[paths[oid]] = [paths[i] for i in ids if 0 <= i < len(paths)]
    return out


def parse_deps_dump(path):
    """`ninja -t deps` text: `OUT: #deps N, deps mtime M (VALID)` then indented inputs."""
    out, cur = {}, None
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            if not line.strip():
                cur = None
                continue
            if not line[0].isspace():
                cur = line.split(':', 1)[0] if ': #deps' in line else line.rsplit(':', 1)[0]
                out[cur] = []
            elif cur is not None:
                out[cur].append(line.strip())
    return out


def repo_files(repo):
    """lower-case repo-relative path -> real path, for our tops (a deps path may come lower-cased)."""
    m = {}
    for top in OURS:
        base = os.path.join(repo, top)
        for dp, dns, fns in os.walk(base):
            dns[:] = [d for d in dns if d not in ('__pycache__', '.git')]
            for fn in fns:
                rel = norm(os.path.relpath(os.path.join(dp, fn), repo))
                m[rel.lower()] = rel
    return m


def rel_to_home(p, tree, home, files):
    p = norm(p)
    if not re.match(r'^[A-Za-z]:/', p) and not p.startswith('/'):
        p = norm(os.path.normpath(os.path.join(tree, p)))
    h = norm(os.path.normpath(home)).lower().rstrip('/') + '/'
    if not p.lower().startswith(h):
        return None
    r = p[len(h):]
    if r.split('/', 1)[0].lower() not in OURS:
        return None
    return files.get(r.lower(), r)


def fan_in(deps, tree, home, files):
    """-> (closure {unit: set(headers)}, inv {header: set(units)})."""
    closure, inv = {}, {}
    for out, ins in deps.items():
        u = unit_of_output(out)
        if not u:
            continue
        unit = u[1]
        hs = set()
        for i in ins:
            r = rel_to_home(i, tree, home, files)
            if r and r.lower() != unit.lower() and not r.lower().endswith(UNIT_EXT):
                hs.add(r)
        closure[unit] = hs
        for h in hs:
            inv.setdefault(h, set()).add(unit)
    return closure, inv


# ---------------------------------------------------------------- churn

def git_log_text(repo, now):
    since = int(now - 90 * 86400)
    r = subprocess.run(['git', '-C', repo, 'log', '--no-merges', '--since=%d' % since, '--format=@%ct', '--name-only'],
                       capture_output=True, text=True, encoding='utf-8', errors='replace')
    if r.returncode != 0:
        raise RuntimeError('git log failed: %s' % r.stderr.strip())
    return r.stdout


def parse_git_log(text, now):
    """-> (churn {file: [c30, c90]}, commits30 [set(files)])."""
    churn, commits30, cur, ts = {}, [], None, 0
    for line in text.splitlines():
        line = line.strip()
        if line.startswith('@'):
            ts = int(line[1:])
            cur = set()
            if now - ts <= 30 * 86400:
                commits30.append(cur)
            continue
        if not line or cur is None or now - ts > 90 * 86400:
            continue
        f = norm(line)
        if f in cur:
            continue
        cur.add(f)
        c = churn.setdefault(f, [0, 0])
        c[1] += 1
        if now - ts <= 30 * 86400:
            c[0] += 1
    return churn, commits30


# ---------------------------------------------------------------- proof / release / rig

def proof_steps(logs_root):
    pats = [os.path.join(logs_root, 'out', 'prove', '*', 'result.json'),
            os.path.join(logs_root, 'out', 'wt', '*', 'out', 'prove', '*', 'result.json'),
            os.path.join(logs_root, '.claude', 'worktrees', '*', 'out', 'prove', '*', 'result.json')]
    files = sorted(set(sum((glob.glob(p) for p in pats), [])))
    steps = {}
    for fp in files:
        try:
            with open(fp, encoding='utf-8') as f:
                res = json.load(f).get('results', [])
        except (OSError, ValueError):
            continue
        for r in res:
            raw = ' '.join(str(r.get('raw', '')).split())
            if not raw or raw == 'lints' or r.get('verdict') == 'SKIP' or r.get('secs') is None:
                continue
            raw = re.sub(r'^(serial:\s*|timeout \d+:\s*|expect-fail:\s*)+', '', raw)
            steps.setdefault(raw, []).append(float(r['secs']))
    rows = []
    for raw, xs in steps.items():
        kind = 'BUILD' if re.search(r'build|compile|cmake|game_syntax', raw, re.I) else 'TEST'
        rows.append({'step': raw, 'kind': kind, 'n': len(xs), 'median_s': round(med(xs), 1), 'max_s': round(max(xs), 1),
                     'total_s': round(sum(xs), 1)})
    rows.sort(key=lambda r: -r['total_s'])
    return {'files': len(files), 'rows': rows}


def s112_inputs(logs_root):
    d = os.path.join(logs_root, 'out', 's112')
    out = {'found': [], 'missing': []}
    pc = os.path.join(d, 'proof_census.txt')
    if os.path.isfile(pc):
        out['found'].append('out/s112/proof_census.txt')
        rows = []
        with open(pc, encoding='utf-8', errors='replace') as f:
            for line in f:
                m = re.match(r'^(BUILD|TEST)\s+([\d.]+)\s+([\d.]+)\s+(\d+)\s+(.*)$', line.rstrip())
                if m:
                    rows.append({'kind': m.group(1), 'max_s': float(m.group(2)), 'median_s': float(m.group(3)),
                                 'n': int(m.group(4)), 'step': m.group(5)})
        out['proof_census'] = rows
    else:
        out['missing'].append('out/s112/proof_census.txt')
    la = os.path.join(d, 'lane_time_audit.txt')
    if os.path.isfile(la):
        out['found'].append('out/s112/lane_time_audit.txt')
        keep = []
        with open(la, encoding='utf-8', errors='replace') as f:
            for line in f:
                if re.match(r'^\s+(sh:(game_syntax|py prove\.py|build|selftest/test|py land_note\.py)\s|(cc\.\w+|syntax\.worker|cvar\.pp)\s+grants)', line):
                    keep.append(' '.join(line.split()))
        out['lane_time_audit'] = keep
    else:
        out['missing'].append('out/s112/lane_time_audit.txt')
    lc = os.path.join(d, 'lane_classes.txt')
    if os.path.isfile(lc):
        out['found'].append('out/s112/lane_classes.txt')
        with open(lc, encoding='utf-8', errors='replace') as f:
            out['lane_classes'] = [l.rstrip() for l in f if l.strip()]
    else:
        out['missing'].append('out/s112/lane_classes.txt')
    return out


def release_split(logs_root):
    d = os.path.join(logs_root, 'out', 'release')
    rows = []
    for fp in sorted(glob.glob(os.path.join(d, 'make_v*.log')) + glob.glob(os.path.join(d, 'android_v*.log'))):
        name = os.path.basename(fp)
        with open(fp, encoding='utf-8', errors='replace') as f:
            for line in f:
                line = line.strip()
                for rx, what in ((r'^build: (\S+) passed in (\d+) s', 'build {0}'), (r'^build: (\d+) s$', 'build (both exes)'),
                                 (r'^(sdk|game) android build exit: \d+\s+elapsed: (\d+)s', '{0} android build'),
                                 (r'^launcher build \((\w+)\) exit: \d+\s+elapsed: (\d+)s', 'launcher build ({0})'),
                                 (r'^apk: .*\((\d+) s\)$', 'apk')):
                    m = re.match(rx, line)
                    if m:
                        g = m.groups()
                        rows.append({'log': name, 'step': what.format(*g[:-1]), 'secs': int(g[-1])})
                        break
    return rows


# ---------------------------------------------------------------- the census

def list_file(repo, rel, prefix=''):
    p = os.path.join(repo, rel)
    if not os.path.isfile(p):
        return None
    with open(p, encoding='utf-8', errors='replace') as f:
        return set(prefix + norm(l.strip()) for l in f if l.strip() and not l.strip().startswith('#'))


def pick_deps_tree(trees, forced):
    if forced:
        f = norm(os.path.abspath(forced)).lower()
        for t in trees:
            if norm(os.path.abspath(t['path'])).lower() == f:
                return t
        return None
    cands = [t for t in trees if 'units' in t and t['platform'] == 'pc' and t['stream'] == 'OFF' and t['deps_mtime']
             and any(u == MAIN for u in t['units'])]
    return max(cands, key=lambda t: t['deps_mtime']) if cands else None


def census(a):
    now = a.now or time.time()
    missing, found = [], []
    trees = load_trees(a.logs_root, a.recent)
    used = [t for t in trees if 'units' in t]
    found.append('%d .ninja_log (%d of our trees, %d other projects skipped)' % (len(trees), len(used), len(trees) - len(used)))
    if not used:
        missing.append('no .ninja_log of our project under out\\')

    # per-unit times
    per_unit = {}
    for t in used:
        for u, s in t['units'].items():
            per_unit.setdefault(u, {'pc': {}, 'android': {}})[t['platform']][t['tree']] = round(s, 2)
    dt = pick_deps_tree(trees, a.deps_tree)
    if dt is None:
        missing.append('no stream-free PC tree with a .ninja_deps (include fan-in)')

    comparable = {t['tree'] for t in used if t['platform'] == 'pc' and t['stream'] == 'OFF' and 'coverage' not in t['tree'].lower()}

    def compile_s(u):
        d = per_unit.get(u)
        if not d or not d['pc']:
            return 0.0
        xs = [s for t, s in d['pc'].items() if t in comparable]
        return med(xs) if xs else med(list(d['pc'].values()))

    # fan-in
    files = repo_files(a.repo)
    closure, inv = {}, {}
    if a.deps_dump:
        home = dt['home'] if dt else a.repo
        closure, inv = fan_in(parse_deps_dump(a.deps_dump), dt['path'] if dt else a.repo, home, files)
        found.append('deps: text dump %s' % a.deps_dump)
    elif dt:
        closure, inv = fan_in(parse_ninja_deps(os.path.join(dt['path'], '.ninja_deps')), dt['path'], dt['home'], files)
        found.append('deps: %s/.ninja_deps (%d units, %d of our headers)' % (dt['tree'], len(closure), len(inv)))

    # churn
    try:
        text = open(a.git_log, encoding='utf-8').read() if a.git_log else git_log_text(a.repo, now)
        churn, commits30 = parse_git_log(text, now)
        found.append('git churn: %d files touched in 90 days, %d commits in 30 days' % (len(churn), len(commits30)))
    except (OSError, RuntimeError) as e:
        churn, commits30 = {}, []
        missing.append('git churn: %s' % e)

    c30 = lambda f: churn.get(f, [0, 0])[0]
    c90 = lambda f: churn.get(f, [0, 0])[1]
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'q'))
    import qfeedstream   # S115 STREAMDEL: the files only the command stream's units reach (the keep_stream lists are gone)
    so = qfeedstream.stream_only_files(a.repo)
    ss = {f for f in so if f.endswith('.cpp')}
    sh = {f for f in so if not f.endswith('.cpp')}
    if not ss:
        missing.append('stream-only units (tools/q/qfeedstream.py found none)')
    if not sh:
        missing.append('stream-only headers (tools/q/qfeedstream.py found none)')

    def size_kb(f):
        p = os.path.join(a.repo, f)
        return round(os.path.getsize(p) / 1024.0, 1) if os.path.isfile(p) else None

    # units (ours; generated folded into one row)
    units = []
    gen = {'n': 0, 'pc_s': 0.0, 'android_s': 0.0}
    for u, d in per_unit.items():
        pc = compile_s(u)
        an = med(list(d['android'].values())) if d['android'] else 0.0
        if u.startswith('generated/'):
            gen['n'] += 1
            gen['pc_s'] += pc
            gen['android_s'] += an
            continue
        hs = closure.get(u, set())
        attrib = pc * (c30(u) + sum(c30(h) for h in hs))
        units.append({'unit': u, 'pc_s': round(pc, 2), 'android_s': round(an, 2), 'pc_trees': d['pc'], 'android_trees': d['android'],
                      'size_kb': size_kb(u), 'headers': len(hs), 'churned_headers': sum(1 for h in hs if c30(h)),
                      'churn30': c30(u), 'churn90': c90(u), 'monthly_s': round(c30(u) * pc, 1), 'attributable_s': round(attrib, 1),
                      'stream_only': u in ss, 'pc_logged': bool(d['pc']), 'android_logged': bool(d['android']), 'in_deps': u in closure})
    gen = {k: (round(v, 1) if isinstance(v, float) else v) for k, v in gen.items()}

    # headers
    headers = []
    for h, us in inv.items():
        costs = [compile_s(u) for u in us]
        serial = sum(costs)
        headers.append({'header': h, 'units': len(us), 'serial_s': round(serial, 1), 'critical_s': round(max(costs) if costs else 0, 1),
                        'churn30': c30(h), 'churn90': c90(h), 'monthly_s': round(c30(h) * serial, 1),
                        'main_in': MAIN in us, 'stream_only': h in sh, 'generated_units': sum(1 for u in us if u.startswith('generated/'))})
    for h in sh:
        if h not in inv:
            headers.append({'header': h, 'units': 0, 'serial_s': 0.0, 'critical_s': 0.0, 'churn30': c30(h), 'churn90': c90(h),
                            'monthly_s': 0.0, 'main_in': False, 'stream_only': True, 'generated_units': 0,
                            'note': 'not in the stream-free tree'})
    headers.sort(key=lambda r: (-r['monthly_s'], -r['serial_s'], r['header']))

    # main.cpp share
    total_attr = sum(r['attributable_s'] for r in units if not r['stream_only']) + sum(
        compile_s(g) * sum(c30(h) for h in closure.get(g, ())) for g in per_unit if g.startswith('generated/'))
    main_row = next((r for r in units if r['unit'] == MAIN), None)
    per_commit_total, per_commit_main = 0.0, 0.0
    for files_c in commits30:
        reached = set()
        for f in files_c:
            if f in per_unit:
                reached.add(f)
            reached |= inv.get(f, set())
        reached -= ss
        per_commit_total += sum(compile_s(u) for u in reached)
        if MAIN in reached:
            per_commit_main += compile_s(MAIN)
    share = {'model_total_s': round(total_attr, 1), 'model_main_s': main_row['attributable_s'] if main_row else 0.0,
             'per_commit_total_s': round(per_commit_total, 1), 'per_commit_main_s': round(per_commit_main, 1),
             'commits30_reaching_main': sum(1 for fc in commits30 if MAIN in fc or any(MAIN in inv.get(f, ()) for f in fc)),
             'commits30': len(commits30)}
    share['model_share'] = round(share['model_main_s'] / total_attr, 3) if total_attr else 0.0
    share['per_commit_share'] = round(per_commit_main / per_commit_total, 3) if per_commit_total else 0.0

    big = sorted(set(NAMED_BIG) | {r['unit'] for r in units if r['size_kb'] and BIG_LO / 1024 <= r['size_kb'] <= BIG_HI / 1024})
    big_rows = []
    for b in big:
        r = next((x for x in units if x['unit'] == b), None)
        big_rows.append(r if r else {'unit': b, 'size_kb': size_kb(b), 'note': 'no ninja_log entry'})

    proofs = proof_steps(a.logs_root)
    if not proofs['files']:
        missing.append('no out\\prove\\*\\result.json')
    s112 = s112_inputs(a.logs_root)
    missing += s112['missing']
    found += s112['found']
    rel = release_split(a.logs_root)
    if not rel:
        missing.append('no out\\release\\make_v*.log / android_v*.log time lines')
    rig = [r for r in proofs['rows'] if 'build_rig' in r['step'] or 'build_host_rig' in r['step'] or 'build_post_rig' in r['step']]
    rig += [dict(r, source='s112') for r in s112.get('proof_census', []) if 'rig' in r['step'] and 'build' in r['step']]
    missing.append('build_rig.ps1 writes no timing log of its own: its time only comes from proof steps')

    return {'generated_at': time.strftime('%Y-%m-%d %H:%M', time.localtime(now)), 'recent': a.recent,
            'deps_tree': dt['tree'] if dt else None, 'inputs_found': found, 'inputs_missing': missing,
            'trees': [{k: v for k, v in t.items() if k not in ('units', 'path')} for t in trees],
            'units': sorted(units, key=lambda r: -r['pc_s']), 'generated': gen, 'headers': headers,
            'main_share': share, 'big_units': big_rows,
            'pinning': sorted((r for r in units if not r['stream_only']), key=lambda r: -r['attributable_s'])[:40],
            'comparable_trees': sorted(comparable),
            'proof_steps': proofs, 's112': s112, 'release': rel, 'rig': rig}


# ---------------------------------------------------------------- markdown

def _secs(r, plat):
    """A unit's seconds on one platform, '-' when no tree of that platform logged it (not 0: the unit costs, we have no number)."""
    return '%.1f' % r[plat + '_s'] if r.get(plat + '_logged', True) else '-'


def _fan(r, key):
    """A unit's header count, '-' when the unit is not in the deps tree (its fan-in is unknown, not 0)."""
    return '%d' % r[key] if r.get('in_deps', True) else '-'


def render_md(c, top=40):
    L = ['# S115 CENSUS: what a change costs the compiler (from existing logs, 0 compiles)', '',
         'Made by `py -I tools\\compile\\census.py` at %s; every number in `out\\s115\\census.json`. Unit times: the median of the last %d '
         'entries per build tree (`.ninja_log`; a recompacted log keeps about one entry per output, so mostly one or two), then compile(u) = '
         'the median over the comparable trees (PC, stream-free, not coverage: %s), else over all its PC trees. One tree alone swings '
         'with what else the machine ran (main.cpp per tree: %s). Fan-in: the deps tree `%s`; a unit outside it (the phone launcher, tools) shows "-" for its headers, a unit with no PC '
         '.ninja_log (the viewer: tools\\assets\\build_viewer.ps1 keeps none) shows "-" for PC s. "stream" = stream-only today '
         '(tools\\scene\\keep_stream_sources.txt / keep_stream_headers.txt): the stream-free build does not compile those units, so they are '
         'left out of the units table, the pinning list and the share totals (%d of them, still in census.json). Churn = non-merge '
         'commits on this branch\'s history touching the file (lane commits each count once; a lane lands as one merge, so a real tip '
         'sees fewer rebuilds: read the per-commit figure and the ranks, not the absolute seconds).'
         % (c['generated_at'], c['recent'], ', '.join(c.get('comparable_trees', [])) or 'none',
            ', '.join('%s %.0f s' % (t, s) for r in c['units'] if r['unit'] == MAIN for t, s in sorted(r['pc_trees'].items())) or 'no entry',
            c['deps_tree'],
            sum(1 for r in c['units'] if r['stream_only'])), '']
    s = c['main_share']
    L += ['## main.cpp share', '',
          '- Model (per file: churn_30d x the units it reaches): all units %.0f s / month, of it main.cpp %.0f s = **%.0f%%**.'
          % (s['model_total_s'], s['model_main_s'], 100 * s['model_share']),
          '- Per commit (each unit once per commit): %.0f s over %d commits of the last 30 days; main.cpp %.0f s = **%.0f%%** '
          '(%d of the %d commits reach main.cpp).' % (s['per_commit_total_s'], s['commits30'], s['per_commit_main_s'],
                                                     100 * s['per_commit_share'], s['commits30_reaching_main'], s['commits30']), '']
    L += ['## Top %d units by compile seconds (PC)' % top, '',
          '| # | unit | PC s | Android s | KB | our headers | churned hdrs | churn 30/90 | attributable s/month | stream |',
          '|---|---|---|---|---|---|---|---|---|---|']
    g = c['generated']
    rows = [r for r in c['units'] if not r['stream_only']]
    for i, r in enumerate(rows[:top], 1):
        L.append('| %d | %s | %s | %s | %s | %s | %s | %d/%d | %.0f | %s |' % (
            i, r['unit'], _secs(r, 'pc'), _secs(r, 'android'), r['size_kb'] if r['size_kb'] is not None else '-', _fan(r, 'headers'),
            _fan(r, 'churned_headers'), r['churn30'], r['churn90'], r['attributable_s'], 'stream' if r['stream_only'] else ''))
    L += ['', '"generated" (the recomp units, one row): %d units, PC %.0f s serial, Android %.0f s serial.' % (g['n'], g['pc_s'], g['android_s']), '']
    L += ['## Top %d headers by monthly recompile seconds' % top, '',
          '| # | header | units | serial s | critical s | churn 30/90 | monthly s | main.cpp | stream |', '|---|---|---|---|---|---|---|---|---|']
    for i, r in enumerate(c['headers'][:top], 1):
        L.append('| %d | %s | %d | %.1f | %.1f | %d/%d | %.0f | %s | %s |' % (
            i, r['header'], r['units'], r['serial_s'], r['critical_s'], r['churn30'], r['churn90'], r['monthly_s'],
            'yes' if r['main_in'] else '', 'stream' if r['stream_only'] else ''))
    L += ['', '## Pinning units (attributable monthly seconds = compile x (own churn + churn of every header it includes))', '',
          '| # | unit | PC s | churned headers | attributable s/month | share |', '|---|---|---|---|---|---|']
    tot = s['model_total_s'] or 1
    for i, r in enumerate(c['pinning'][:15], 1):
        L.append('| %d | %s | %.1f | %d | %.0f | %.0f%% |' % (i, r['unit'], r['pc_s'], r['churned_headers'], r['attributable_s'],
                                                          100 * r['attributable_s'] / tot))
    L += ['', '## The 230-350 KB units', '', '| unit | KB | PC s | Android s | our headers | churn 30/90 | own monthly s | attributable s | stream |',
          '|---|---|---|---|---|---|---|---|---|']
    for r in c['big_units']:
        if 'pc_s' not in r:
            L.append('| %s | %s | - | - | - | - | - | - | %s |' % (r['unit'], r.get('size_kb'), r.get('note', '')))
            continue
        known = r.get('pc_logged', True)   # no PC time: its PC seconds per month are unknown, not 0
        L.append('| %s | %s | %s | %s | %s | %d/%d | %s | %s | %s |' % (
            r['unit'], r['size_kb'], _secs(r, 'pc'), _secs(r, 'android'), _fan(r, 'headers'), r['churn30'], r['churn90'],
            '%.0f' % r['monthly_s'] if known else '-', '%.0f' % r['attributable_s'] if known else '-', 'stream' if r['stream_only'] else ''))
    L += ['', '## Rig / release / proof step split', '', '### Release (out\\release\\make_v*.log, android_v*.log)', '',
          '| log | step | s |', '|---|---|---|']
    for r in c['release']:
        L.append('| %s | %s | %d |' % (r['log'], r['step'], r['secs']))
    L += ['', '### Rig build (from proof steps; build_rig keeps no timing log)', '', '| step | source | n | median s | max s |', '|---|---|---|---|---|']
    for r in c['rig']:
        L.append('| `%s` | %s | %d | %.1f | %.1f |' % (r['step'], r.get('source', 'prove'), r['n'], r['median_s'], r['max_s']))
    p = c['proof_steps']
    L += ['', '### Proof steps (%d prove.py result.json files; top 25 by total seconds)' % p['files'], '',
          '| step | kind | n | median s | max s | total s |', '|---|---|---|---|---|---|']
    for r in p['rows'][:25]:
        L.append('| `%s` | %s | %d | %.1f | %.1f | %.0f |' % (r['step'][:90], r['kind'], r['n'], r['median_s'], r['max_s'], r['total_s']))
    la = c['s112'].get('lane_time_audit')
    if la:
        L += ['', '### S112 lane time audit (out\\s112\\lane_time_audit.txt, build / proof lines)', '']
        L += ['- `%s`' % l for l in la]
    L += ['', '## Inputs', '']
    L += ['- found: %s' % x for x in c['inputs_found']]
    L += ['- missing: %s' % x for x in c['inputs_missing']]
    L += ['- trees: ' + '; '.join('%s (%s, stream %s%s)' % (t['tree'], t['platform'], t['stream'],
                                                           ', skipped' if 'skipped' in t else ', %d units' % t.get('n_units', 0))
                                  for t in c['trees'])]
    return '\n'.join(L) + '\n'


def main_checkout(repo):
    r = subprocess.run(['git', '-C', repo, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True)
    if r.returncode == 0 and r.stdout.strip():
        return os.path.dirname(os.path.normpath(r.stdout.strip()))
    return repo


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    here = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap.add_argument('--repo', default=here, help='the checkout whose files, git history and lists are read (default: this one)')
    ap.add_argument('--logs-root', help='the checkout whose out\\ holds the logs (default: the main checkout)')
    ap.add_argument('--json')
    ap.add_argument('--md')
    ap.add_argument('--git-log', help='a `git log --format=@%%ct --name-only` dump instead of running git')
    ap.add_argument('--deps-dump', help='a `ninja -t deps` text dump instead of the deps tree\'s .ninja_deps')
    ap.add_argument('--deps-tree', help='the build tree for fan-in (default: the newest stream-free PC game tree)')
    ap.add_argument('--now', type=float, help='epoch seconds for the churn windows (default: now)')
    ap.add_argument('--recent', type=int, default=5)
    a = ap.parse_args(argv)
    a.logs_root = a.logs_root or main_checkout(a.repo)
    a.json = a.json or os.path.join(a.logs_root, 'out', 's115', 'census.json')
    a.md = a.md or os.path.join(a.repo, 'docs', 'research', 's115', 'CENSUS.md')
    c = census(a)
    for p in (a.json, a.md):
        os.makedirs(os.path.dirname(os.path.abspath(p)), exist_ok=True)
    with open(a.json, 'w', encoding='utf-8') as f:
        json.dump(c, f, indent=1)
    with open(a.md, 'w', encoding='utf-8', newline='\n') as f:
        f.write(render_md(c))
    s = c['main_share']
    print('census: %d units, %d headers, deps tree %s; main.cpp share %.0f%% (model) / %.0f%% (per commit); missing %d'
          % (len(c['units']), len(c['headers']), c['deps_tree'], 100 * s['model_share'], 100 * s['per_commit_share'], len(c['inputs_missing'])))
    print('wrote %s and %s' % (a.json, a.md))
    return 0


if __name__ == '__main__':
    sys.exit(main())
