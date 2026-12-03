r"""qheldback (S112 step 0): the frozen held-back set of renderer probe notes for the RENDER100 remap's hit-rate test (SESSION112_PLAN guard rails 1-2).

    py -I tools\q\qheldback.py --dry            the pool and the split, nothing written
    py -I tools\q\qheldback.py --freeze         writes tools\q\heldback_s112.json (refuses when it exists)
    py -I tools\q\qheldback.py --check          the frozen file's own sha256 and every note's sha256 still match (exit 1 if not)
    py -I tools\q\qheldback.py --env            the WWE_QROUTE_EXCLUDE value that hides the held set (qholdout)
    py -I tools\q\qheldback.py --list held|built

Question kind served: none directly; it fixes the test set for step 4 (every kind's hit rate is measured on it) before step 1 reads any note.

Pool rule (mechanical, decided before any note was read for the inventory):
  1. a note = docs\research\s101 .. s111\*.md (the dated probe-note folders); summaries / plans / briefs / mapping-programme notes are out
     by name (EXCLUDE_RX) because they hold no single question;
  2. it carries at least one [C] mark and at least MIN_ADDR game addresses (sub_XXXXXXXX or 0x82000000..0x83FFFFFF in its text, plus the
     address / function of its db\claims\s<N>_<STEM>.json rows);
  3. RENDERER when at least MIN_R of those addresses fall in a unit (units.s1.db) that read.s2.db's system_unit puts in a render100* system
     and in no menu-side system (MENU_RX: menus, ui, screens, create_*, superstar_threads, mywwe_edit, creation; RENDER100's ui_2d units are
     shared with the menus), they outnumber the addresses in menu-side units, and they are at least R_SHARE of the addresses that map to a unit.
Split: a renderer note is HELD BACK when the first byte of sha256("s112:" + session + "/" + stem) is even, else BUILT. No note is moved by hand.
"""
import bisect
import hashlib
import json
import os
import re
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
RESEARCH = os.path.join(ROOT, 'docs', 'research')
INDEX = os.path.join(ROOT, 'out', 'harness', 'index')
OUT = os.path.join(HERE, 'heldback_s112.json')
SESSIONS = tuple('s%d' % n for n in range(101, 112))
EXCLUDE_RX = re.compile(r'(?i)^(?:.*_(?:BRIEF|PLAN|SUMMARY|INDEX|LEDGER|AUDIT)$|R100_.*|READAUDIT.*|PAGEVOTE.*|UNITROLE.*|QMISS.*|BRIEF.*|.*COMMON.*)$')
MIN_ADDR, MIN_R, R_SHARE = 2, 2, 0.25
MENU_RX = re.compile(r'^(?:menus|ui|screens|create_.*|superstar_threads|mywwe_edit|creation)$')
RX_ADDR = re.compile(r'\bsub_([0-9A-Fa-f]{8})\b|\b0x(8[23][0-9A-Fa-f]{6})\b')


def _sha(path):
    with open(path, 'rb') as fh:
        return hashlib.sha256(fh.read()).hexdigest()


def load_units():
    c = sqlite3.connect('file:%s?mode=ro' % os.path.join(INDEX, 'units.s1.db'), uri=True)
    rows = sorted(c.execute('select func, unit_id from units'))
    r = sqlite3.connect('file:%s?mode=ro' % os.path.join(INDEX, 'read.s2.db'), uri=True)
    rend, menu = set(), set()
    for s, u in r.execute('select system, unit_id from system_unit'):
        if s.startswith('render100'):
            rend.add(u)
        elif MENU_RX.match(s):
            menu.add(u)
    return [a for a, _ in rows], [u for _, u in rows], rend - menu, menu


def unit_of(addr, starts, uids):
    i = bisect.bisect_right(starts, addr) - 1
    return uids[i] if i >= 0 else None


def note_addrs(sess, stem, text):
    out = {int(a or b, 16) for a, b in RX_ADDR.findall(text)}
    cf = os.path.join(ROOT, 'db', 'claims', '%s_%s.json' % (sess, stem))
    if os.path.isfile(cf):
        try:
            d = json.load(open(cf, encoding='utf-8'))
            for row in (d if isinstance(d, list) else d.get('claims', [])):
                for k in ('address', 'function'):
                    v = row.get(k) if isinstance(row, dict) else None
                    if isinstance(v, str) and re.fullmatch(r'0x8[23][0-9A-Fa-f]{6}', v):
                        out.add(int(v, 16))
        except (OSError, ValueError):
            pass
    return out


def pool():
    starts, uids, rend, menu = load_units()
    notes = []
    for sess in SESSIONS:
        d = os.path.join(RESEARCH, sess)
        if not os.path.isdir(d):
            continue
        for f in sorted(os.listdir(d)):
            if not f.endswith('.md'):
                continue
            stem = f[:-3]
            if EXCLUDE_RX.match(stem):
                continue
            p = os.path.join(d, f)
            text = open(p, encoding='utf-8', errors='replace').read()
            if '[C]' not in text:
                continue
            addrs = note_addrs(sess, stem, text)
            if len(addrs) < MIN_ADDR:
                continue
            mapped = [unit_of(a, starts, uids) for a in addrs]
            mapped = [u for u in mapped if u is not None]
            nr = sum(1 for u in mapped if u in rend)
            nm = sum(1 for u in mapped if u in menu)
            if nr >= MIN_R and nr > nm and mapped and nr / len(mapped) >= R_SHARE:
                h = hashlib.sha256(('s112:%s/%s' % (sess, stem)).encode()).digest()[0]
                notes.append({'note': 'docs/research/%s/%s' % (sess, f), 'stem': stem, 'sha256': _sha(p),
                              'addrs': len(addrs), 'render100_addrs': nr, 'set': 'held' if h % 2 == 0 else 'built'})
    return notes


def sample(n, arc=False):
    """S112 step 4 blind timed answers: the first N held notes, ordered by sha256('s112-sample:' + stem), that ended in a build (a
    `Sites the build will touch` section) and state a question (a `Question` paragraph, qbrief_coverage.question_of). Fixed before any is read.
    arc=True (`--sample-arc N`, S112 22:3x): the first draw was 4 of 6 mouse / menu / tool questions (the pool counts RENDER100's 2-D UI
    units as renderer), so the renderer stratum is: held notes of the renderer-arc sessions s101..s110 with an explicit `Question`
    paragraph whose heading + question run past 80 characters, same order; no Sites requirement (those sessions rarely wrote one)."""
    sys.path.insert(0, HERE)
    import qbrief_coverage
    d = json.load(open(OUT, encoding='utf-8'))
    held = sorted((n_ for n_ in d['notes'] if n_['set'] == 'held'), key=lambda x: hashlib.sha256(('s112-sample:' + x['stem']).encode()).hexdigest())
    out = []
    for x in held:
        t = open(os.path.join(ROOT, x['note']), encoding='utf-8', errors='replace').read()
        q = qbrief_coverage.question_of(t)
        has_q = re.search(r'(?m)^(?:#+ )?(?:Lane \S+.*?)?Question\b|^Question', t)
        if arc:
            if x['note'].split('/')[2] != 's111' and has_q and len(q) > 80:
                out.append((x['note'], q))
        elif 'Sites the build will touch' in t and re.search(r'(?m)^(?:#+ )?(?:Lane \S+.*?)?Question\b|^Question', t) and len(q) > 80:
            out.append((x['note'], q))
        if len(out) >= n:
            break
    return out


def main(argv):
    if '--sample' in argv or '--sample-arc' in argv:
        k = '--sample-arc' if '--sample-arc' in argv else '--sample'
        for note, _q in sample(int(argv[argv.index(k) + 1]), arc=(k == '--sample-arc')):
            print(note)
        return 0
    if '--check' in argv or '--env' in argv or '--list' in argv:
        if not os.path.isfile(OUT):
            print('qheldback: no frozen set (%s); run --freeze' % OUT)
            return 1
        d = json.load(open(OUT, encoding='utf-8'))
        body = json.dumps(d['notes'], sort_keys=True).encode()
        if '--env' in argv:
            print(','.join(sorted(n['stem'] for n in d['notes'] if n['set'] == 'held')))
            return 0
        if '--list' in argv:
            want = argv[argv.index('--list') + 1] if len(argv) > argv.index('--list') + 1 else 'held'
            for n in d['notes']:
                if n['set'] == want:
                    print(n['note'])
            return 0
        bad = []
        if hashlib.sha256(body).hexdigest() != d['notes_sha256']:
            bad.append('the note list itself changed')
        for n in d['notes']:
            p = os.path.join(ROOT, n['note'])
            if not os.path.isfile(p):
                bad.append('missing ' + n['note'])
            elif _sha(p) != n['sha256']:
                bad.append('edited ' + n['note'])
        print('qheldback check: %s (%d notes, %d held, frozen %s)' % ('OK' if not bad else 'CHANGED: ' + '; '.join(bad),
              len(d['notes']), sum(1 for n in d['notes'] if n['set'] == 'held'), d['frozen']))
        return 1 if bad else 0
    notes = pool()
    held = [n for n in notes if n['set'] == 'held']
    print('renderer probe notes: %d (held %d, built %d)' % (len(notes), len(held), len(notes) - len(held)))
    by = {}
    for n in notes:
        by.setdefault(n['note'].split('/')[2], [0, 0])[n['set'] == 'held'] += 1
    print('  per session (built / held): ' + ', '.join('%s %d/%d' % (k, v[0], v[1]) for k, v in sorted(by.items())))
    if '--dry' in argv:
        for n in notes:
            print('  %-5s %-40s addrs=%3d r100=%3d' % (n['set'], n['note'], n['addrs'], n['render100_addrs']))
        return 0
    if '--freeze' in argv:
        if os.path.exists(OUT):
            print('qheldback: %s exists; the set is frozen (never re-frozen)' % OUT)
            return 1
        import time
        body = json.dumps(notes, sort_keys=True).encode()
        d = {'frozen': time.strftime('%Y-%m-%d %H:%M'), 'rule': __doc__.split('Pool rule')[1].strip(),
             'notes_sha256': hashlib.sha256(body).hexdigest(), 'notes': notes}
        with open(OUT, 'w', encoding='utf-8') as fh:
            json.dump(d, fh, indent=1)
        print('frozen: %s  notes_sha256 %s' % (OUT, d['notes_sha256']))
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
