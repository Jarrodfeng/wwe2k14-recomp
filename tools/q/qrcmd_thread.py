"""qrcmd_thread (S111 QMISS6): the routines the render command thread's loop calls ITSELF, the rows `q rcmd` had no place for (it printed one row per opcode handler;
E1THREAD found sub_82C16178 / sub_82C16510 (the release drains) and sub_82C16B48 / sub_82C16C00 (the timing bracket, r3 = 0) by reading the loop's decomp).

THREAD_MAIN = render_cmd_thread_main sub_82BB5CC0 (db name; the replay loop sub_82BB5BE8 is one of its callees). A row per DIRECT callee (the index's call / tail
edges out of THREAD_MAIN; the register save helpers __savegprlr_N / __restgprlr_N left out): where it is called (offset, address), the argument text the decomp
prints at that site (`r3=0`, `r3=[0x8392E968]`), the `if` conditions that guard the site (from the decomp body: qdecomp_lines), and ours (a hook on it, or the game's
own code runs it). A callee that is also an opcode handler says which op. Marked `thread-direct`: it is not a record the loop replays, it is a call in the loop's
own body. Built from the index and the decomp on every call, nothing typed in by hand.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qdecomp_lines  # noqa: E402

THREAD_MAIN = 0x82BB5CC0          # render_cmd_thread_main
REPLAY = 0x82BB5BE8               # render_cmd_replay_lists (the opcode loop: its rows are the op table above)
HELPER_RE = re.compile(r'^__(save|rest)(gpr|fpr|vmx)')


def thread_rows(edges, fx, names, hooks, op_of_handler=None, helpers=()):
    """edges [(dst, site, kind)] out of THREAD_MAIN; fx = qdecomp_lines.Fx of THREAD_MAIN or None; names {addr: name}; hooks {addr: ['path:line KIND']};
    op_of_handler {handler addr: [ops]}; helpers = addresses of register save helpers -> [row] by first call site"""
    by_site = {ev['off']: ev for ev in (fx.events if fx else []) if ev['k'] in ('C', 'TAIL')}
    rows = {}
    for dst, site, kind in sorted(edges, key=lambda e: (e[1], e[0])):
        if dst in helpers or HELPER_RE.match(names.get(dst) or ''):
            continue
        ev = by_site.get(site - THREAD_MAIN)
        row = rows.setdefault(dst, {'func': dst, 'name': names.get(dst), 'sites': [], 'hooks': sorted(hooks.get(dst, [])),
                                    'ops': sorted((op_of_handler or {}).get(dst, [])), 'replay': dst == REPLAY})
        row['sites'].append({'site': site, 'off': site - THREAD_MAIN, 'kind': kind, 'args': ev['args'] if ev else None,
                             'guards': [qdecomp_lines.guard_text(c, p) for c, p in ev['guards']] if ev else None})
    return sorted(rows.values(), key=lambda r: r['sites'][0]['site'])


def arg_text(args):
    if args is None:
        return '(decomp text not available)'
    return ', '.join('%s=%s' % (k, v) for k, v in args.items()) or 'no argument'


def thread_lines(rows, names=None):
    out = ['thread-direct: %d routine(s) render_cmd_thread_main sub_%08X calls itself (index call / tail edges; not opcode records; save helpers left out)'
           % (len(rows), THREAD_MAIN)]
    for r in rows:
        nm = ' (%s)' % r['name'] if r['name'] else ''
        role = []
        if r['replay']:
            role.append('the opcode replay loop: the op rows above')
        if r['ops']:
            role.append('also the handler of op ' + ', '.join(str(o) for o in r['ops']))
        out.append('  sub_%08X%s  thread-direct%s' % (r['func'], nm, '  [%s]' % '; '.join(role) if role else ''))
        for s in r['sites']:
            g = ('  if ' + ' && '.join(s['guards'])) if s['guards'] else ''
            out.append('      +%X (0x%08X) %s  %s%s' % (s['off'], s['site'], 'tail' if s['kind'] == 'tail' else 'call', arg_text(s['args']), g))
        out.append('      ours: ' + ('hooked: ' + ', '.join(r['hooks']) if r['hooks'] else 'not hooked (the game\'s own code runs it)'))
    return out


def to_json(rows):
    return [{'func': 'sub_%08X' % r['func'], 'name': r['name'], 'thread_direct': True, 'ops': r['ops'], 'ours_hooks': r['hooks'],
             'sites': [{'site': '0x%08X' % s['site'], 'offset': s['off'], 'args': s['args'], 'guards': s['guards']} for s in r['sites']]} for r in rows]


def build(con, names, hooks, op_of_handler, decompile, helper_names=()):
    """-> rows for the real tree: the index edges + the decomp of THREAD_MAIN (a decomp that fails leaves the argument text out, never the row)"""
    edges = [(r[0], r[1], r[2]) for r in con.execute("SELECT dst, site, kind FROM edges WHERE src = ? AND kind IN ('call', 'tail') AND dst != src", (THREAD_MAIN,))]
    try:
        fx = qdecomp_lines.parse_fx(THREAD_MAIN, decompile(con, THREAD_MAIN)['lines'])
    except Exception:  # noqa: BLE001 - no generated listing here: the rows stay, the argument column says so
        fx = None
    return thread_rows(edges, fx, names, hooks, op_of_handler, set(helper_names))
