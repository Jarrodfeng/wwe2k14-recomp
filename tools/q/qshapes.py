r"""qshapes (S112, Jarrod 2026-11-29 23:5x: "Wasn't part of the plan coming up with other kinds of questions and ensuring they answer back just as
quick? Kinda like what we did with a drop here?"): sort past probe QUESTIONS by the shape of their symptom, the way a bug report arrives.

    py -I tools\q\qshapes.py INVENTORY [--examples SHAPE [--n N]]      (INVENTORY: the step-1 inventory json, e.g. out\s112\inventory.json)

Question kind served: this picks WHICH symptom shapes get a join next (the drop-site index answers the `not_drawn` shape). Reads the step-1
inventory (out\s112\inventory.json: built + menu notes only; the held-back set is never read). A question takes every shape whose pattern it
matches (a report can be "missing AND only in Extreme Rules"); `bug` = the note ended in a build.
"""
import collections
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SHAPES = [
    ('not_drawn', 'something is missing / not drawn / invisible / floating without its holder',
     r"(?i)\b(?:not|isn'?t|aren'?t|never|no longer)\s+(?:drawn|visible|showing|shown|rendered|appear\w*)|\b(?:invisible|missing|disappear\w*|vanish\w*|floating|hole|holes|dropped|absent)\b"),
    ('wrong_look', 'drawn, but the colour / light / texture / brightness / shading is wrong',
     r"(?i)\b(?:colou?r|tint|dark\w*|bright\w*|black|white|grey|gray|washed|saturat\w*|texture|shading|shadow|light\w*|glow|glare|blur|banding|alpha|transparen\w*|blend\w*|look\w*)\b"),
    ('wrong_place', 'drawn in the wrong place / size / pose / orientation / stretched',
     r"(?i)\b(?:position\w*|place[ds]?|offset|stretch\w*|scale[ds]?|size|rotat\w*|orient\w*|pose[ds]?|t-?pose|upside|mirror\w*|aspect|wide|tall|clip\w*|cull\w*|camera|projection|z-?fight\w*|depth)\b"),
    ('timing', 'flicker / one frame late / stutter / stale / at the wrong moment',
     r"(?i)\b(?:flicker\w*|flash\w*|stutter\w*|late|lag\w*|stale|frame\s+(?:late|behind)|one frame|jitter\w*|pop\w*|timing|clock|order)\b"),
    ('only_in', 'only in one match type / arena / mode / attire / character',
     r"(?i)\b(?:only (?:in|on|when|for)|extreme rules|rumble|cage|cell|chamber|ladder|tag|30 years|universe|story|create|attire|arena \d+|entrance)\b"),
    ('crash_hang', 'crash / hang / freeze / stall / black screen at a point',
     r"(?i)\b(?:crash\w*|hang\w*|freez\w*|stall\w*|deadlock\w*|stuck|abort\w*|exception)\b"),
    ('input', 'input / mouse / press does nothing or the wrong thing',
     r"(?i)\b(?:mouse|click\w*|hover\w*|press\w*|cursor|button|input|wheel|pad)\b"),
]
RX = [(n, w, re.compile(r)) for n, w, r in SHAPES]


def main(argv):
    if not argv or argv[0].startswith('--'):
        raise SystemExit('usage: py -I tools\\q\\qshapes.py INVENTORY [--examples SHAPE [--n N]]   (INVENTORY: the step-1 inventory json)')
    if not os.path.isfile(argv[0]):
        raise SystemExit('qshapes: no inventory %s (S112 step 1 wrote it; out\\ is cleared at session end)' % argv[0])
    inv = json.load(open(argv[0], encoding='utf-8'))
    by, bug, grp = collections.Counter(), collections.Counter(), collections.defaultdict(collections.Counter)
    none = 0
    ex = collections.defaultdict(list)
    for n in inv:
        q = n['question']
        hit = [name for name, _w, rx in RX if rx.search(q)]
        if not hit:
            none += 1
        for h in hit:
            by[h] += 1
            bug[h] += n['bug']
            grp[h][n['group']] += 1
            ex[h].append((n['note'].split('/')[-1][:-3], q[:200]))
    if '--examples' in argv:
        s = argv[argv.index('--examples') + 1]
        k = int(argv[argv.index('--n') + 1]) if '--n' in argv else 10
        for stem, q in ex[s][:k]:
            print('  [%s] %s' % (stem, q))
        return 0
    print('symptom shapes of %d past questions (built renderer + menu / input notes; a question can have several): %d with none' % (len(inv), none))
    print('%-12s %5s %5s %8s %6s  %s' % ('shape', 'notes', 'bug', 'renderer', 'menu', 'what the report says'))
    whats = {n: w for n, w, _ in SHAPES}
    for s, c in by.most_common():
        print('%-12s %5d %5d %8d %6d  %s' % (s, c, bug[s], grp[s]['renderer'], grp[s]['menu_input'], whats[s]))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
