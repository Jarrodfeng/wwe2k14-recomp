"""blind_leak_scan (S111 QBLIND review): run q audit questions under `--blind`, each in its own q.py process, and list every db name and every
docs / db / claims line that still reaches the answer. Exit 1 when anything leaks.

    py -I tools\\lint\\blind_leak_scan.py                    the default audit questions (one per verb the blind switch covers)
    py -I tools\\lint\\blind_leak_scan.py "look sub_X" ...   these questions

Run it after a change to a q verb an audit uses, or to the blind switch itself (tools\\q\\qblind.py). It reads the real index, so it is not a
check.py row; it takes a minute or two. The QBLIND review found `q look` and `q unitfacts` leaking under the switch with this scan.
"""
import glob
import json
import os
import re
import shlex
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEFAULT = ['decomp sub_82260588', 'callers sub_822563F8', 'fn sub_82260588', 'look sub_82260588', 'look g:0x83930050',
           'unitfacts 138', 'range 0x8227CAA0 0x8227CB00', 'lib 10554', 'asm sub_822AA538']
PATH_RE = re.compile(r'(docs[\\/](systems|formats|research|modules)|db[\\/]claims|db[\\/][a-z0-9_]+\.json|\[C\]|\[L\])')


def db_names(root):
    names = set()
    for p in glob.glob(os.path.join(root, 'db', '*.json')):
        try:
            with open(p, encoding='utf-8') as f:
                d = json.load(f)
        except (OSError, ValueError):
            continue
        rows = d if isinstance(d, list) else (d.get('functions') or d.get('entries') or [])
        for e in rows if isinstance(rows, list) else []:
            if isinstance(e, dict) and isinstance(e.get('name'), str) and len(e['name']) >= 10 and '_' in e['name']:
                names.add(e['name'])
    return names


def main(questions):
    names = db_names(ROOT)
    env = dict(os.environ)
    env.pop('WWE_Q_BLIND', None)          # the scan passes --blind itself: a leftover variable would hide a flag bug
    print('blind_leak_scan: %d db names known' % len(names))
    leaks = 0
    for words in questions or DEFAULT:
        argv = [sys.executable, '-I', os.path.join(ROOT, 'tools', 'q', 'q.py'), '--blind'] + shlex.split(words)
        r = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding='utf-8', errors='replace', env=env, cwd=ROOT, timeout=600)
        text = r.stdout
        hits = sorted(n for n in names if re.search(r'(?<![A-Za-z0-9_])' + re.escape(n) + r'(?![A-Za-z0-9_])', text))
        plines = [ln for ln in text.split('\n') if PATH_RE.search(ln)]
        leaks += len(hits) + len(plines)
        print('== q --blind %s  exit %d, %d lines; db names leaked %d; docs / claims lines %d' % (words, r.returncode, text.count('\n'), len(hits), len(plines)))
        for n in hits[:12]:
            print('   name:', n)
        for ln in plines[:12]:
            print('   line:', ln[:220])
    print('blind_leak_scan: %s' % ('LEAKS: %d' % leaks if leaks else 'clean'))
    return 1 if leaks else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
