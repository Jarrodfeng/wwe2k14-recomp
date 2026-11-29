#!/usr/bin/env python3
"""S111 CENSUS reader: the `[wwe2k14][census]` lines of one game log (src\\census_host.h: --wwe2k14_census), one table per function.
  py -I tools\\census\\census_read.py LOG [--func 0x822B6378] [--label NAME]
  py -I tools\\census\\census_read.py --selftest
A line: `[wwe2k14][census] 0xADDR #n from 0xLR (frame F, thread T) label=value label=[v v v] label=N/LEN label=bad ptr 0xADDR ...`.
Prints per function: hit number, frame, then each label's value; a `bad ptr` is flagged; `armed:` / `could not read:` / `done` lines are shown as they are
(a spec the parser refused is the first thing to look for when no hit came). Exit 0 always for a log (it reads, it does not judge); 1 only on a bad call / failed selftest."""
import argparse
import re
import sys

LINE = re.compile(r'\[wwe2k14\]\[census\] (0x[0-9A-Fa-f]{8}) #(\d+) from (0x[0-9A-Fa-f]{8}) \(frame (\d+), thread (\d+)\) ?(.*)$')
NOTE = re.compile(r'\[wwe2k14\]\[census\] (armed:.*|could not read:.*|ignored.*|--wwe2k14_census ignored.*|0x[0-9A-Fa-f]{8} done .*)$')
ITEM = re.compile(r'(\w+)=(\[[^\]]*\]|bad ptr 0x[0-9A-Fa-f]+|bad len \S+|unset \w+|\S+)')


def parse_items(text):
    return [(m.group(1), m.group(2)) for m in ITEM.finditer(text)]


def read(lines):
    """-> (hits, notes): hits = [(func, n, lr, frame, thread, [(label, value)])]"""
    hits, notes = [], []
    for ln in lines:
        m = LINE.search(ln)
        if m:
            hits.append((m.group(1).upper().replace('0X', '0x'), int(m.group(2)), m.group(3), int(m.group(4)), int(m.group(5)), parse_items(m.group(6))))
            continue
        n = NOTE.search(ln)
        if n:
            notes.append(n.group(1))
    return hits, notes


def render(hits, notes, func=None, label=None):
    out = list(notes)
    for f in sorted({h[0] for h in hits}):
        if func and f.lower() != func.lower():
            continue
        rows = [h for h in hits if h[0] == f]
        out.append('%s  %d hit(s)' % (f, len(rows)))
        for h in rows:
            items = [(k, v) for k, v in h[5] if not label or k == label]
            out.append('  #%-3d frame %-6d from %s  %s%s' % (h[1], h[3], h[2], '  '.join('%s=%s' % kv for kv in items),
                                                          '   <-- BAD' if any(v.startswith(('bad ', 'unset')) for _, v in items) else ''))
    if not hits:
        out.append('no census hit in this log (is the exe the coverage build, the function reached inside the frame window, the spec armed?)')
    return out


SAMPLE = ['[wwe2k14][census] armed: 0x822B6378/3',
          '[wwe2k14][census] 0x822B6378 #1 from 0x822B8100 (frame 410, thread 9) hw=[0x0010 0x0011] pal=100/1024 d=0xAB',
          '[wwe2k14][census] 0x822B6378 #2 from 0x822B8100 (frame 411, thread 9) hw=bad ptr 0x00000000 pal=0/1024 d=0x0',
          'unrelated line',
          '[wwe2k14][census] 0x822B6378 done (2 hits logged)']


def selftest():
    hits, notes = read(SAMPLE)
    ok = len(hits) == 2 and hits[0][5][0] == ('hw', '[0x0010 0x0011]') and hits[0][5][1] == ('pal', '100/1024') and hits[1][5][0] == ('hw', 'bad ptr 0x00000000') and len(notes) == 2
    text = '\n'.join(render(hits, notes))
    ok = ok and 'BAD' in text and text.count('<-- BAD') == 1 and '2 hit(s)' in text
    ok = ok and render(*read(['x']))[-1].startswith('no census hit')
    print('census_read selftest: %s' % ('ok' if ok else 'FAILED'))
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('log', nargs='?')
    ap.add_argument('--func')
    ap.add_argument('--label')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    if not a.log:
        ap.error('a log path (or --selftest)')
    with open(a.log, encoding='utf-8', errors='replace') as f:
        print('\n'.join(render(*read(f), func=a.func, label=a.label)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
