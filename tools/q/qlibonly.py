r"""The library-only switch of the sealed exam (S112 lane EXAM, tools\q\qexam.py): while it is on, q answers ONLY from the library (the stored
readings and pages, the lodged facts / claims, the db entries, the docs and db files) and REFUSES every verb that reads game code (decomp, asm,
look, branches, listing windows, callers / callees, words, field writers ...) or our own code (ours / py / find). An exam answerer then
cannot read code through q (its Read / Grep tools are not q: the answerer's rules forbid those, nothing here enforces it).

The rule is an ALLOW list, never a deny list: a verb that is not named in ALLOW below is refused, so a verb added to q later (a new
tools\q\verbs\NAME.toml) is refused under the switch until someone decides it is a library verb and adds it here. A leading option (q --json X)
is refused: the verb must be the first word. Allowed verbs with code or writer sub-commands are narrowed:
  - `read` only its read-only library views (READ_SUBS: show, system, systems, unit, open, curiosities, stats); never `read pick` (its sheets
    carry decomp), `read members` / `read open done|unreachable|reopen` / `read system --from|--callers-of` (they write the store) or `--out`;
  - `show` only files that exist under docs\ or db\ of the caller's checkout, every FILE:N-M of the call, no --root / --ref (a missing path
    would fall back to a unique basename anywhere, e.g. db\X.py -> tools\db\X.py);
  - `note` only a note that resolves under docs\ (qnote opens any path it is given);
  - `exam` only ask / answer / reask / status (never lock / unlock: the answerer cannot end its own window).
`multi` is allowed because q.py's main runs each of its questions through the same gate.

On when (the same pattern as tools\q\qholdout.py's one switch):
  - the variable WWE_Q_LIBRARY_ONLY is set to anything but '' / '0' (this process and every q process it starts), or
  - a live line of the window file out\harness\qlibonly.txt (the MAIN checkout's, found through a worktree's .git file) holds the current
    folder or this q.py's own checkout. One line per answerer: `EXPIRY<TAB>SCOPE` (unix seconds, a folder). `q exam lock NAME --minutes M
    [--dir PATH]` adds its line, `q exam unlock [--dir PATH]` removes it (all lines without --dir): an answering agent's own q calls cannot
    carry an environment variable, the window covers them.
The scope rule (Jarrod's parallel code-readers run q in the main checkout and in other worktrees): a scope must lie inside a git WORKTREE (an
ancestor holds a `.git` FILE), never the main checkout (its `.git` is a folder) nor a folder that holds the main checkout; scope_refusal says
why, lock refuses it, and window() ignores such a line even when written by hand. Paths are compared by realpath + normcase (case, junctions,
symlinks, / or \), so a lock never covers the main checkout or another worktree, and a junction into the locked worktree is still inside it.

The hook: q.py main calls refusal(argv) once per call before any dispatch (multi's questions pass through main, so each is checked).

    py -I tools\q\qexam_selftest.py      (every verb of q's verb list is refused under the switch; the planted twin, the switch off, must be caught)
"""
import os
import re
import sys
import time

ENV = 'WWE_Q_LIBRARY_ONLY'
HERE = os.path.dirname(os.path.abspath(__file__))


def main_root(here=HERE):
    """the MAIN checkout's root (a worktree's out\\ is not where the exams and the window live). A worktree's `.git` is a file naming
    MAIN\\.git\\worktrees\\X (also for a worktree outside the main checkout); else the .claude\\worktrees marker (qcalllog.log_path's rule)"""
    root = os.path.dirname(os.path.dirname(here))
    try:
        with open(os.path.join(root, '.git'), encoding='utf-8') as fh:
            gd = fh.read().strip()
        if gd.startswith('gitdir:'):
            g = gd[len('gitdir:'):].strip().replace('\\', '/')
            k = g.lower().find('/.git/worktrees/')
            if k > 0:
                return os.path.normpath(g[:k])
    except OSError:
        pass
    marker = os.sep + os.path.join('.claude', 'worktrees') + os.sep
    if marker in root:
        root = root.split(marker)[0]
    return root


MAIN = main_root()
FILE = os.path.join(MAIN, 'out', 'harness', 'qlibonly.txt')
PLANT = ''          # selftest twin only: 'off' = the switch never turns on (a code verb then answers; the selftest must catch it)

LIBRARY = ('read', 'fact', 'db', 'note')        # the library verbs: the only answers here; refused under the blind switch (tools\q\qblind.py refusal)
OUR_CODE = ('ours', 'py', 'find')               # our own code / docs (find searches docs and facts too): refused here (not on ALLOW) and under blind
ALLOW = ('multi',) + LIBRARY + ('show', 'exam', 'missed')
READ_SUBS = ('show', 'system', 'systems', 'unit', 'open', 'curiosities', 'stats')
EXAM_SUBS = ('ask', 'answer', 'reask', 'status')
SHOW_ROOTS = ('docs', 'db')
WHERE_OPTS = ('--where', '--context')      # q.py's --where REGEX [--context N] (tools\q\qwhere.py): their values are no positional words


# ---------------------------------------------------------------------------------------------------------------- paths and the scope rule
def canon(p):
    """realpath + normcase: case, junctions, symlinks and / vs \\ all compare equal"""
    return os.path.normcase(os.path.realpath(os.path.abspath(p)))


def inside(p, top):
    """True when canon path p is top or below it (both canon)"""
    return p == top or p.startswith(top.rstrip('\\/') + os.sep)


def scope_refusal(scope, main=None):
    """-> why a lock scope is refused, or None. Refused: empty, the main checkout or a folder holding it, a folder in no git worktree"""
    if not scope or not str(scope).strip():
        return 'an empty scope would cover every q call'
    s, m = canon(scope), canon(main or MAIN)
    if inside(m, s):
        return '%s is the main checkout or holds it: other agents read code there in parallel; lock from the answerer\'s own worktree' % scope
    if not os.path.isdir(s):
        return '%s is not a folder' % scope
    d = s
    while True:
        g = os.path.join(d, '.git')
        if os.path.isfile(g):
            return None                      # a worktree's .git is a file
        if os.path.isdir(g):
            return '%s is inside a main checkout (%s has a .git folder), not a worktree: the answerer runs in a worktree' % (scope, d)
        up = os.path.dirname(d)
        if up == d:
            return '%s is in no git worktree: the answerer runs in a worktree' % scope
        d = up


def read_window(path=None):
    """[(expiry, scope)] of the window file (bad lines skipped); [] when there is none"""
    try:
        with open(path or FILE, encoding='utf-8') as fh:
            lines = fh.read().splitlines()
    except OSError:
        return []
    out = []
    for ln in lines:
        exp, _t, scope = ln.partition('\t')
        try:
            out.append((float(exp), scope.strip()))
        except ValueError:
            continue
    return out


def window(path=None, now=None, cwd=None, here=None, main=None):
    """True when a live line of the window file holds cwd or this q.py's checkout, and its scope passes the scope rule"""
    rows = read_window(path)
    if not rows:
        return False
    t = time.time() if now is None else now
    at = [canon(cwd or os.getcwd()), canon(here or HERE)]
    for exp, scope in rows:
        if exp <= t or scope_refusal(scope, main):
            continue
        s = canon(scope)
        if any(inside(a, s) for a in at):
            return True
    return False


def on():
    if PLANT == 'off':
        return False
    v = os.environ.get(ENV, '')
    if v not in ('', '0'):
        return True
    return window()


def _write(rows, path):
    p = path or FILE
    if not rows:
        try:
            os.remove(p)
        except OSError:
            pass
        return
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = p + '.tmp'
    with open(tmp, 'w', encoding='utf-8') as fh:
        fh.write(''.join('%d\t%s\n' % (e, s) for e, s in rows))
    os.replace(tmp, p)


def write_window(minutes, scope, path=None, main=None):
    """adds (or renews) the line of scope; the other live lines stay. ValueError when the scope rule refuses it"""
    why = scope_refusal(scope, main)
    if why:
        raise ValueError(why)
    s = os.path.realpath(os.path.abspath(scope))
    now = time.time()
    rows = [(e, x) for e, x in read_window(path) if e > now and x and canon(x) != canon(s)]
    exp = now + 60 * float(minutes)
    _write(rows + [(exp, s)], path)
    return exp


def clear_window(scope=None, path=None):
    """-> the number of lines removed (scope None: all of them)"""
    rows = read_window(path)
    keep = [] if scope is None else [(e, x) for e, x in rows if not x or canon(x) != canon(scope)]
    if not os.path.exists(path or FILE):
        return 0
    _write(keep, path)
    return len(rows) - len(keep)


# ---------------------------------------------------------------------------------------------------------------- the gate
def _strip_where(rest):
    out, i = [], 0
    while i < len(rest):
        a = rest[i]
        if a in WHERE_OPTS:
            i += 2
            continue
        if a.startswith(tuple(o + '=' for o in WHERE_OPTS)):
            i += 1
            continue
        out.append(a)
        i += 1
    return out


def _first_pos(rest):
    for a in rest:
        if not a.startswith('-'):
            return a
    return None


def _under(root, rel, tops):
    """True when root\\rel is an existing file below one of root's tops (realpath; a .. / an absolute path / a junction cannot leave)"""
    if os.path.isabs(rel) or re.match(r'^[A-Za-z]:', rel):
        return False
    full = os.path.join(root, rel)
    if not os.path.isfile(full):
        return False
    f = canon(full)
    return any(inside(f, canon(os.path.join(root, t))) for t in tops)


def _show_ok(rest):
    if '--root' in rest or '--ref' in rest:
        return False
    specs = [a for a in rest if not a.startswith('-')]
    if not specs:
        return True
    import qshow
    root = qshow.checkout_of_cwd()           # the root q show reads from
    for sp in specs:
        m = qshow.SPEC.match(sp.strip())
        if not m or not _under(root, m.group('file').replace('\\', '/'), SHOW_ROOTS):
            return False
    return True


def _note_ok(rest):
    """qnote.main's own word rule (--section / --max take a value; the other words join into the name), then its own resolver"""
    words, i = [], 0
    while i < len(rest):
        a = rest[i]
        if a in ('--section', '--max'):
            i += 2
            continue
        if not a.startswith('-'):
            words.append(a)
        i += 1
    if not words:
        return True
    import qnote
    try:
        root, rel = qnote.find_note(' '.join(words))
    except qnote.NoteError:
        return True                          # qnote answers "no note", reading nothing
    return _under(root, rel, ('docs',))


def refusal(argv):
    """-> the refusal message of one q call under the switch, or None (switch off, or a library verb)"""
    if not on():
        return None
    av = list(argv)
    verb, rest = (av[0], _strip_where(av[1:])) if av else (None, [])
    if verb is None or verb in ('-h', '--help'):
        return None
    why = None
    if verb.startswith('-'):
        why = 'a leading option (%s): put the verb first, its options after it' % verb
    elif verb not in ALLOW:
        why = '`%s` reads code, not the library' % verb
    elif verb == 'read':
        sub = _first_pos(rest)
        if sub not in READ_SUBS:
            why = '`read %s` is not a library view (allowed: read %s)' % (sub or '', ' | '.join(READ_SUBS))
        elif '--out' in rest or (sub == 'system' and ('--from' in rest or '--callers-of' in rest)) or \
                (sub == 'open' and any(a in ('done', 'unreachable', 'reopen') for a in rest[rest.index(sub) + 1:])):
            why = '`read %s` here writes the store or a file (read-only views only)' % sub
    elif verb == 'show' and not _show_ok(rest):
        why = '`show` reads only existing docs\\ and db\\ files here (every FILE:N-M; no --root / --ref)'
    elif verb == 'note' and not _note_ok(rest):
        why = '`note` reads only notes under docs\\ here'
    elif verb == 'exam':
        sub = _first_pos(rest)
        if sub not in EXAM_SUBS:
            why = '`exam %s` is not an answerer\'s command (allowed: exam %s)' % (sub or '', ' | '.join(EXAM_SUBS))
    if why is None:
        return None
    return ('q: REFUSED (library-only exam switch %s=1 / out\\harness\\qlibonly.txt is on): %s. Answer from the library: q read show|system|unit, '
            'q fact, q db, q note, q show docs\\..., the docs\\systems pages (tools\\q\\qlibonly.py)' % (ENV, why))


if __name__ == '__main__':
    print(__doc__)
    sys.exit(0)
