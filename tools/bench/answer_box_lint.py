r"""S111 UNITROW: route_lint's check of every `answer_box ID BUTTON [NOTE]` row against the message-box catalogue (`q msgbox`: tools\q\qmsgbox.py, run in process).

The engine (src\box_answer_core.h RefuseWhy) refuses at run time a YES / NO box (kind 2 / 3) unless the button is A or B alone AND the cursor reads NO, and every list
box (kind 4 / 5). The lint refuses the same rows before the run, from the catalogue:
  ERROR  a YES / NO box (kind 2 / 3) answered with anything but A or B alone
  ERROR  a list box (kind 4 / 5)
  ERROR  a box whose B is 0 (B does nothing on it) answered with B
  WARN   an id the catalogue does not know (never posted by a known site, or the catalogue could not be read here)
A YES / NO row with A or B alone passes: "pressed only while the cursor reads NO" is the engine's rule (not decidable from the catalogue).
The button token is one word (`LEFT+A` is two buttons); a malformed row is the parser's to refuse (src\input_script.h)."""
import os
import re

ROW = re.compile(r'^answer_box\s+(\d+)\s+(\S+)')
_CACHE = {}


def rows_in(path, root, follow=True, _seen=None):
    """[(id, button token, file, line no)] of the file's answer_box rows; follow = `include`s too (resolved as dlc_precondition.route_answers_box does)."""
    _seen = _seen if _seen is not None else set()
    path = os.path.abspath(path)
    if path in _seen or not os.path.isfile(path):
        return []
    _seen.add(path)
    out = []
    for n, ln in enumerate(open(path, encoding='utf-8', errors='replace'), 1):
        t = ln.split('#', 1)[0].strip()
        m = ROW.match(t)
        if m:
            out.append((int(m.group(1)), m.group(2), path, n))
            continue
        m = follow and re.match(r'^include\s+(\S+)', t)
        if m:
            nm = m.group(1)
            done = False
            for base in (os.path.dirname(path), os.path.join(root, 'tools', 'input_scripts', 'nav'), os.path.join(root, 'tools', 'input_scripts')):
                for cand in (nm, nm + '.txt'):
                    p = os.path.join(base, cand)
                    if os.path.isfile(p):
                        out += rows_in(p, root, True, _seen)
                        done = True
                        break
                if done:
                    break
    return out


def judge(rows, cat):
    """(errors, warns) for rows [(id, button, file, line)] against cat {id: {'kind': set, 'B': set}} (None = the catalogue could not be read)."""
    errs, warns = [], []
    for box, button, f, n in rows:
        where = '%s:%d answer_box %d %s' % (os.path.basename(f), n, box, button)
        if cat is None:
            warns.append('%s: the box catalogue could not be read here (q msgbox), the row is not checked' % where)
            continue
        e = cat.get(box)
        if e is None:
            warns.append('%s: id %d is not in the box catalogue (q msgbox): the kind is unknown' % (where, box))
            continue
        btn = [b.upper() for b in re.split(r'[+,]', button) if b]
        alone_ab = len(btn) == 1 and btn[0] in ('A', 'B')
        kinds = {k for k in e['kind'] if isinstance(k, int)}
        if kinds & {4, 5}:
            errs.append('%s: a list box (kind %s): its answer is a row the table cannot name' % (where, '/'.join(map(str, sorted(kinds)))))
        elif kinds & {2, 3} and not alone_ab:
            errs.append('%s: a YES / NO box (kind %s) is answered only by A or B alone (the engine adds: with the cursor on NO)' % (where, '/'.join(map(str, sorted(kinds)))))
        if btn == ['B'] and e['B'] and all(isinstance(b, int) and b == 0 for b in e['B']):
            errs.append('%s: B is off on this box (B does nothing there)' % where)
    return errs, warns


def catalogue():
    """{id: {'kind': set, 'B': set}} from `q msgbox` in process (cached for the run), or None when the index / game text is not here."""
    if 'cat' in _CACHE:
        return _CACHE['cat']
    cat = None
    try:
        import sys
        qdir = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'q')
        if qdir not in sys.path:
            sys.path.insert(0, qdir)
        import q as qmod
        import qslice
        import qmsgbox
        con = qmod.connect(qmod.DB)
        rows = qmsgbox.scan(qslice.QSource(con), qmsgbox.post_sites(con), 3)
        try:
            rows += qmsgbox.layout_rows()
        except Exception:   # no game pacs here: the code rows alone
            pass
        cat = {e['id']: e for e in qmsgbox.catalogue(rows, {})}
    except Exception:   # no index / no game files: the rows are then WARNed, never judged
        cat = None
    _CACHE['cat'] = cat
    return cat


def lint(path, root, follow=True, cat=None):
    """(errors, warns) for the answer_box rows of one file (includes followed); loads the catalogue only when the file holds a row."""
    rows = rows_in(path, root, follow)
    if not rows:
        return [], []
    return judge(rows, cat if cat is not None else catalogue())


def selftest(root):
    import tempfile
    ok = True

    def check(label, got, want):
        nonlocal ok
        good = got == want
        print('  %s %s' % ('ok  ' if good else 'FAIL', label + ('' if good else ': got %r want %r' % (got, want))))
        ok &= good
    cat = {50235: {'id': 50235, 'kind': {0}, 'B': {0}}, 50331: {'id': 50331, 'kind': {2}, 'B': {0}},
           60001: {'id': 60001, 'kind': {4}, 'B': {1}}, 60002: {'id': 60002, 'kind': {0}, 'B': {1}}}

    def run(text, c=cat):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, 'r.txt')
            open(p, 'w').write(text)
            e, w = judge(rows_in(p, d), c)
            return len(e), len(w)
    check('50235 A (kind 0) passes', run('answer_box 50235 A note\n'), (0, 0))
    check('50235 B (kind 0, B off) refused: B does nothing', run('answer_box 50235 B\n'), (1, 0))
    check('60002 B (B on) passes', run('answer_box 60002 B\n'), (0, 0))
    check('50331 LEFT+A (YES/NO) refused', run('answer_box 50331 LEFT+A\n'), (1, 0))
    check('50331 A passes (the cursor rule is the engine\'s)', run('answer_box 50331 A\n'), (0, 0))
    check('50331 START refused', run('answer_box 50331 START\n'), (1, 0))
    check('60001 A (list box) refused', run('answer_box 60001 A\n'), (1, 0))
    check('unknown id 77 is a WARN', run('answer_box 77 A\n'), (0, 1))
    check('no catalogue is a WARN', run('answer_box 50235 A\n', None), (0, 1))
    check('a commented row is no row', run('# answer_box 50331 LEFT\n'), (0, 0))
    with tempfile.TemporaryDirectory() as d:   # includes are followed
        open(os.path.join(d, 'inc.txt'), 'w').write('answer_box 50331 LEFT\n')
        open(os.path.join(d, 'r.txt'), 'w').write('include inc\n')
        e, _w = judge(rows_in(os.path.join(d, 'r.txt'), d), cat)
        check('an included row is judged', len(e), 1)
    real = [r for r in rows_in(os.path.join(root, 'tools', 'input_scripts', 'nav', 'boot_boxes.txt'), root)]
    check('the boot table holds its 50235 A row', [(r[0], r[1]) for r in real], [(50235, 'A')])
    return ok
