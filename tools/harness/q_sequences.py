#!/usr/bin/env python3
r"""q call SEQUENCES on one target (S111 QLOOK step 1; Jarrod: "Batching could be awesome").
Mines the subagents' transcripts (the same reader as tool_calls.py: ROOT, meta_of, label, one tool_use per id, replies = distinct assistant message ids)
for the q questions an agent asks about the SAME target within a few replies: `decomp sub_X` -> `callers sub_X` -> `field 268 --writes` ...
A `q multi "a" "b"` call is its questions. Reads the transcripts only; writes nothing.

  py -I tools\harness\q_sequences.py [SESSION_ID ...] [--top N] [--gap G] [--lanes]
  default sessions: the two newest folders with 100+ subagents (S111's and S110's audited lanes). --gap G (default 3): replies between two questions of one target
  that still count as one sequence. --top N (default 15).

Target of a question: every function address it names (sub_XXXXXXXX or 0x8XXXXXXX, `sub_X+OFF` is sub_X), a field question's offset (`field 268` -> fld:268), else
its first plain word (a struct / class / name). A `field OFF` question that names no function joins the function thread asked about within the 2 replies before it
(the probe's decomp -> "the field it stores") .
Signature of a question: the verb (`ours` + its sub-verb) and its flags that change the answer (--fields --writes --reads --depth ...; not --where --context --json).
A sequence = the distinct signatures of one target's run (a run ends when the next question of that target is more than --gap replies later), in first-asked order,
shown to 4 signatures. `replies` = the distinct replies the run spans; `cover` = the signatures `q look` answers in its one call (LOOK_COVERS below, kept
equal to tools\q\qlook.py's COVERED_VERBS: imported); `saved` = replies of the run after its first that hold ONLY covered questions of that run
(a lower bound: a reply that also held a Read / an Edit is not counted).
"""
import collections
import glob
import json
import os
import re
import shlex
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import tool_calls  # noqa: E402  (ROOT, meta_of, label: the one reader of the transcripts)

# the verbs q look answers: ONE list, tools\q\qlook.py's COVERED_VERBS (qlook_selftest holds it against the parts qlook runs)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'q'))
import qlook  # noqa: E402
LOOK_COVERS = set(qlook.COVERED_VERBS)

FN = re.compile(r'(?:sub_|0x)?(8[0-9A-Fa-f]{7})(?:\+\w+)?$')
STOP = {'|', ';', '&&', '||', '>', '>>', '2>&1', '2>$null', '2>/dev/null'}
NOISE_FLAGS = {'--where', '--context', '--json', '--limit', '--all', '--in', '--range', '--branch', '--docs', '--tsv'}
FLAG_WITH_VALUE = {'--where', '--context', '--limit', '--in', '--range', '--branch', '--depth', '--class', '--arg', '--init', '--size', '--follow-callers', '--fields', '--at'}
MAXQ = 12


def words(rest):
    try:
        lx = shlex.shlex(rest, posix=True)
        lx.whitespace_split = True
        lx.escape = ''
        av = list(lx)
    except ValueError:
        return []
    out = []
    for a in av:
        if a in STOP or a.startswith(('2>', '>')):
            break
        out.append(a)
    return out


def questions_of(cmd):
    """the q questions (argv lists) of one shell command: [] for a command with no q call"""
    out = []
    for m in re.finditer(r'q[\\/]q\.py\b|\bq\.py\b', cmd):
        av = words(cmd[m.end():])
        if av and av[0] == '-I':
            av = av[1:]
        if not av:
            continue
        if av[0] == 'multi':
            for s in av[1:]:
                if s == '--json':
                    continue
                try:
                    lx = shlex.shlex(s, posix=True)
                    lx.whitespace_split = True
                    lx.escape = ''
                    q = list(lx)
                except ValueError:
                    continue
                j = 1
                while q and q[0].lower() in ('py', 'python') and j < len(q) and q[j].startswith('-'):
                    j += 1
                if q and q[0].lower() in ('py', 'python') and j < len(q) and q[j].replace('\\', '/').endswith('q.py'):
                    q = q[j + 1:]
                elif q and (q[0] == 'q' or q[0].replace('\\', '/').endswith('q.py')):
                    q = q[1:]
                if q:
                    out.append(q)
        else:
            out.append(av)
    return out


def signature(av):
    verb = av[0]
    rest = av[1:]
    if verb in ('ours', 'asset', 'sdk') and rest and not rest[0].startswith('-'):
        verb += ' ' + rest[0]
        rest = rest[1:]
    flags = sorted({a for a in rest if a.startswith('--') and a.split('=')[0] not in NOISE_FLAGS})
    return (verb + ' ' + ' '.join(flags)).strip()


def positional(av):
    """the plain words of a question after its verb (flag values skipped)"""
    out, skip = [], False
    for a in av[1:]:
        if skip:
            skip = False
            continue
        if a.startswith('--'):
            if a.split('=')[0] in FLAG_WITH_VALUE and '=' not in a:
                skip = True
            continue
        out.append(a)
    return out


def fn_targets(av):
    t = set()
    for a in av[1:]:
        for part in re.split(r'[,\s]+', a):
            m = FN.match(part[4:] if part.startswith('sub_') else part)
            if m:
                t.add('fn:' + m.group(1).upper())
    return t


def targets(av):
    verb = av[0]
    t = fn_targets(av)
    pos = positional(av)
    if verb == 'field' and pos and re.fullmatch(r'(?:0x[0-9A-Fa-f]+|\d+)', pos[0]):
        t.add('fld:%d' % int(pos[0], 0))
    elif verb in ('struct', 'class', 'enum', 'vtable', 'rtti') and pos:
        t.add('name:' + pos[0].lower())
    elif not t and verb in ('fact', 'name', 'cstr', 'str') and pos:
        t.add('name:' + ' '.join(pos).lower())
    elif not t and verb == 'ours' and len(pos) >= 2:
        t.add('name:' + pos[1].lower())
    return t


def replies_of(path):
    """-> [(reply index, [argv, ...])] of the agent's replies that made a q call, plus the number of replies with any tool call"""
    seen, order, per = set(), [], collections.OrderedDict()
    for line in open(path, encoding='utf-8', errors='replace'):
        try:
            r = json.loads(line)
        except ValueError:
            continue
        m = r.get('message') or {}
        c = m.get('content')
        if m.get('role') != 'assistant' or not isinstance(c, list):
            continue
        for b in c:
            if not (isinstance(b, dict) and b.get('type') == 'tool_use') or b.get('id') in seen:
                continue
            seen.add(b.get('id'))
            rid = m.get('id')
            row = per.setdefault(rid, [0, []])
            row[0] += 1
            inp = b.get('input') or {}
            if b.get('name') in ('Bash', 'PowerShell'):
                row[1].extend(questions_of(inp.get('command', '')))
    out = []
    for i, (rid, (ncalls, qs)) in enumerate(per.items()):
        out.append((i, ncalls, qs))
    return out


def threads_of(replies, gap):
    """-> list of runs: (target, [(reply idx, sig, ncalls_in_reply, nq_in_reply)])"""
    th = collections.defaultdict(list)
    last_fn = None            # (reply idx, target)
    for i, ncalls, qs in replies:
        for av in qs[:MAXQ]:
            if not av or av[0].startswith('-'):
                continue
            t = targets(av)
            if av[0] == 'field' and not any(x.startswith('fn:') for x in t) and last_fn and i - last_fn[0] <= 2:
                t.add(last_fn[1])
            fns = [x for x in t if x.startswith('fn:')]
            if fns and av[0] in ('decomp', 'callers', 'callees', 'asm', 'tables', 'gstate', 'slice', 'fn', 'callargs', 'fact', 'consumers'):
                last_fn = (i, sorted(fns)[0])
            sig = signature(av)
            for x in t:
                th[x].append((i, sig, ncalls, len(qs)))
    runs = []
    for t, rows in th.items():
        cur = []
        for row in rows:
            if cur and row[0] - cur[-1][0] > gap:
                runs.append((t, cur))
                cur = []
            cur.append(row)
        if cur:
            runs.append((t, cur))
    return runs


def covered(sig):
    verb = sig.split(' ')[0]
    return verb in LOOK_COVERS and (verb != 'vtable' or '--of' in sig) and (verb != 'pach' or sig == 'pach --holder') and (verb != 'ours' or sig.startswith('ours for '))   # look runs only pach --holder and `ours for` (OURSFOR)


def summarize(runs):
    seqs = collections.defaultdict(lambda: [0, 0, 0, 0])    # key -> runs, replies, saved, singles
    n_runs = 0
    for t, rows in runs:
        sigs = []
        for _, s, _, _ in rows:
            if s not in sigs:
                sigs.append(s)
        replies = sorted({r[0] for r in rows})
        kind = t.split(':')[0]
        if len(sigs) < 2:
            continue
        n_runs += 1
        key = (kind, tuple(sigs[:4]) + (('...',) if len(sigs) > 4 else ()))
        rec = seqs[key]
        rec[0] += 1
        rec[1] += len(replies)
        first = replies[0]
        by = collections.defaultdict(list)
        for i, s, nc, nq in rows:
            by[i].append((s, nc, nq))
        saved = 0
        for i in replies[1:]:
            ok = all(covered(s) for s, nc, nq in by[i]) and all(nc <= nq for s, nc, nq in by[i][:1])
            saved += 1 if ok else 0
        rec[2] += saved
    return seqs, n_runs


def pick_sessions(args):
    if args:
        return args
    cands = []
    for d in glob.glob(os.path.join(tool_calls.ROOT, '*', 'subagents')):
        n = len(glob.glob(os.path.join(d, 'agent-*.jsonl')))
        if n >= 100:
            cands.append((os.path.getmtime(d), os.path.basename(os.path.dirname(d))))
    return [s for _, s in sorted(cands)[-2:]]


def main(argv):
    top, gap, per_lane = 15, 3, '--lanes' in argv
    args, i = [], 0
    while i < len(argv):
        a = argv[i]
        if a == '--top':
            top = int(argv[i + 1])
            i += 2
        elif a == '--gap':
            gap = int(argv[i + 1])
            i += 2
        elif a.startswith('--'):
            i += 1
        else:
            args.append(a)
            i += 1
    sessions = pick_sessions(args)
    all_runs, n_agents, n_replies, n_q_replies, n_q = [], 0, 0, 0, 0
    lanes = collections.Counter()
    for s in sessions:
        for f in glob.glob(os.path.join(tool_calls.ROOT, s, 'subagents', 'agent-*.jsonl')):
            reps = replies_of(f)
            if not any(qs for _, _, qs in reps):
                continue
            n_agents += 1
            n_replies += len(reps)
            n_q_replies += sum(1 for _, _, qs in reps if qs)
            n_q += sum(len(qs) for _, _, qs in reps)
            runs = threads_of(reps, gap)
            all_runs.extend(runs)
            if per_lane:
                lanes[tool_calls.label('', *tool_calls.meta_of(f))] += sum(len(r) - 1 for _, r in runs if len(r) > 1)
    seqs, n_runs = summarize(all_runs)
    print('sessions %s: %d agents with q calls, %d replies (%d of them hold a q call), %d q questions; %d multi-signature target runs (gap %d replies)'
          % (', '.join(sessions), n_agents, n_replies, n_q_replies, n_q, n_runs, gap))
    rows = sorted(seqs.items(), key=lambda kv: (-kv[1][1], -kv[1][0]))
    print('%3s %5s %8s %6s  %-5s sequence (signatures in the order first asked)' % ('#', 'runs', 'replies', 'saved', 'on'))
    tot_rep = tot_sav = 0
    for k, (kind, sigs) in enumerate(((k[0], k[1]) for k, _ in rows[:top]), 1):
        runs_, reps_, sav_, _ = rows[k - 1][1]
        tot_rep += reps_
        tot_sav += sav_
        print('%3d %5d %8d %6d  %-5s %s' % (k, runs_, reps_, sav_, kind, '  ->  '.join(sigs)))
    print('top %d: %d replies spent, %d saved by one call (lower bound). All %d sequences: %d replies, %d saved.'
          % (min(top, len(rows)), tot_rep, tot_sav, len(rows), sum(v[1] for _, v in rows), sum(v[2] for _, v in rows)))
    # the single signatures asked most (what a section would have to answer)
    sig_count = collections.Counter()
    for t, r in all_runs:
        for s in {x[1] for x in r}:
            sig_count[(t.split(':')[0], s)] += 1
    print('signatures most asked in a run of 2+ (target kind, signature, runs): ' + '; '.join('%s %s %d' % (k[0], k[1], v) for k, v in sig_count.most_common(14)))
    if per_lane:
        print('follow-up questions per lane: ' + ', '.join('%s %d' % kv for kv in lanes.most_common(15)))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
