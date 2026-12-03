r"""qfieldrules (S112 step 3): label the fields of a field sheet (tools\q\qfieldsheet.py JSON) by RULE where the use pattern decides, and list
the rest as AMBIGUOUS for a cheap reader. Rule labels are marked `rule:<name>` and never mixed with reader labels (SESSION112_PLAN guard rail 4).

    py -I tools\q\qfieldrules.py SHEET.json [--out LABELS.txt] [--ambiguous AMB.txt] [--stats]
    py -I tools\q\qfieldrules.py SHEET.json --store NAME [--reader READER_LABELS.txt]   -> db\fields\NAME.json (q fact kind `field`)
      reader label lines:  OBJ +OFF [reader] text
    py -I tools\q\qfieldrules.py --selftest

Question kinds served (tools\q\qkinds.py, 363 notes): holds (what a field holds, 100 notes), branch (what follows from a flag, 150),
table (what a switch maps, 237), source (where a value comes from, 221). A rule fires only on a pattern that decides the label alone:
  state     the field is switched on (a jump / switch): a state / mode word; its case values
  flag      every write stores a constant, at most 3 distinct small values (0..15), and it is tested before a branch: a flag / small enum
  pointer   it is dereferenced (read or written through) and never written from a constant other than 0: a pointer to an object
  argument  every use that is not a plain load passes it as the SAME register to the SAME callee: that callee's parameter
  copy      its only uses are copies to / from other fields: a copy of those fields
  counter   it is written from an expression that adds / subtracts a constant to itself
  config    written only with constants, only in constructors / one function, and otherwise only loaded: a fixed setting
Anything else (or two rules at once) is AMBIGUOUS and goes to a reader with its uses.
Label line format (one per field):  OBJ +OFF [rule:NAME] text   |   OBJ +OFF [ambiguous] cats
"""
import json
import re
import sys
from collections import Counter

SMALL = re.compile(r'^(?:0x[0-9A-Fa-f]{1,2}|\d{1,2})$')


def _int(s):
    try:
        return int(s, 0)
    except (TypeError, ValueError):
        return None


def rule_for(f, ctors=frozenset()):
    """-> (rule, text) or (None, why) for one field {'off', 'uses': [{cat, text, fn, at}]}"""
    uses = f.get('uses', [])
    cats = Counter(u['cat'] for u in uses)
    off = f['off']
    fired = []
    if cats.get('state'):
        cases = sorted({u['text'] for u in uses if u['cat'] == 'state'})[:4]
        fired.append(('state', 'a state / mode word: switched on in %s (%s)' % (
            ', '.join(sorted({u['fn'] for u in uses if u['cat'] == 'state'})[:8]), '; '.join(cases))))
    writes = [u for u in uses if u['cat'].startswith('w') or u['cat'] == 'copyfrom']
    consts = [u for u in writes if u['cat'] == 'wconst']
    vals = {u['text'] for u in consts}
    if writes and len(consts) == len(writes) and 1 <= len(vals) <= 3 and all(SMALL.match(v) and (_int(v) or 0) <= 15 for v in vals) and cats.get('gate'):
        conds = sorted({'%s when %s in %s' % (u['text'], u['when'], u['fn']) for u in consts if u.get('when')})[:4]
        fired.append(('flag', 'a flag / small enum: written %s (in %s%s), tested before branches in %s' % (
            ' / '.join(sorted(vals)), ', '.join(sorted({u['fn'] for u in consts})[:3]), ('; ' + '; '.join(conds)) if conds else '',
            ', '.join(sorted({u['fn'] for u in uses if u['cat'] == 'gate'})[:8]))))
    if cats.get('deref') and not any(_int(u['text']) not in (0, None) for u in consts):
        ks = sorted({re.sub(r'.*\[ptr\+(\d+)\].*', r'+\1', u['text']) for u in uses if u['cat'] == 'deref'})[:6]
        src = sorted({u['cat'] for u in writes}) or ['never written here']
        fired.append(('pointer', 'a pointer to an object (through %s; written %s)' % (', '.join(ks), '/'.join(src))))
    rest = [u for u in uses if u['cat'] != 'load']
    args = [u for u in rest if u['cat'] == 'arg']
    if rest and len(args) == len(rest):
        keys = {re.sub(r'\s*\(in expr\)', '', u['text']) for u in args}
        if len(keys) == 1:
            fired.append(('argument', 'the parameter %s (every use)' % keys.pop()))
    if rest and all(u['cat'] in ('copyfrom', 'copyto') for u in rest):
        fired.append(('copy', 'a copy: ' + '; '.join(sorted({u['text'] for u in rest})[:4])))
    for u in uses:
        if u['cat'] == 'wexpr' and re.search(r'p\+%d\]?\s*[-+]\s*(?:0x)?\d+' % off, u['text'].replace(' ', ' ')):
            fired.append(('counter', 'a counter: %s in %s' % (u['text'], u['fn'])))
            break
    if consts and len(consts) == len(writes) and not cats.get('gate') and not cats.get('state') and not cats.get('deref') \
            and set(cats) <= {'wconst', 'load'} and (len({u['fn'] for u in consts}) == 1 or {u['fn'] for u in consts} <= ctors):
        fired.append(('config', 'a fixed setting: %s, written in %s, else only loaded' % (' / '.join(sorted(vals)[:4]),
                      ', '.join(sorted({u['fn'] for u in consts})[:2]))))
    names = {r for r, _ in fired}
    if len(names) == 1:
        return fired[0]
    if 'state' in names:            # a switched word is a state word whatever else it is
        return [x for x in fired if x[0] == 'state'][0]
    return None, ('two rules: ' + ', '.join(sorted(names))) if fired else ', '.join('%s %d' % kv for kv in cats.most_common())


def label(sheet):
    ctors = {fn['fn'] for fn in sheet.get('functions', []) if any('ctor' in r for r in fn.get('roles', []))}
    rules, amb = [], []
    for o in sheet.get('objects', []):
        for f in o.get('fields', []):
            if not f.get('uses') or all(u['cat'] == 'load' for u in f['uses']):
                continue
            r, text = rule_for(f, ctors)
            if r:
                rules.append((o['obj'], f['off'], r, text))
            else:
                amb.append((o['obj'], f['off'], text, f))
    return rules, amb


RX_READER = re.compile(r'^\s*(\S+)\s+\+(\d+)\s+\[reader(?::\w+)?\]\s+(.*\S)\s*$')


def store(sheet, rules, amb, name, reader_file=None):
    """db\\fields\\<name>.json: every rule label (by `rule:<name>`) and every reader label (by `reader`) with the field's uses, for q fact.
    A reader label of a field that also has a rule label is kept as its own row (the blind audit compares the two)."""
    import os
    uses = {(o['obj'], f['off']): f.get('uses', []) for o in sheet.get('objects', []) for f in o.get('fields', [])}
    rows = [{'obj': o, 'off': off, 'by': 'rule:' + r, 'label': t, 'uses': uses.get((o, off), [])} for o, off, r, t in rules]
    nread = 0
    if reader_file:
        for ln in open(reader_file, encoding='utf-8', errors='replace'):
            m = RX_READER.match(ln)
            if m:
                o, off, t = m.group(1), int(m.group(2)), m.group(3)
                rows.append({'obj': o, 'off': off, 'by': 'reader', 'label': t, 'uses': uses.get((o, off), [])})
                nread += 1
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    path = os.path.join(root, 'db', 'fields', name + '.json')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    fam = dict(sheet.get('family', {}))
    fam['name'] = name
    with open(path, 'w', encoding='utf-8') as fh:
        json.dump({'family': fam, 'fields': rows, 'tables': sheet.get('tables', []), 'switches': sheet.get('switches', [])}, fh, indent=1)
    print('stored %s: %d rule labels, %d reader labels, %d ambiguous fields without a reader label' % (
        path, len(rules), nread, max(0, len(amb) - nread)))


def main(argv):
    if '--selftest' in argv:
        return selftest()
    sheet = json.load(open(argv[0], encoding='utf-8'))
    rules, amb = label(sheet)
    if '--store' in argv:
        store(sheet, rules, amb, argv[argv.index('--store') + 1], argv[argv.index('--reader') + 1] if '--reader' in argv else None)
    lines = ['%s +%d [rule:%s] %s' % (o, off, r, t) for o, off, r, t in rules]
    alines = ['%s +%d [ambiguous] %s' % (o, off, t) for o, off, t, _f in amb]
    if '--out' in argv:
        open(argv[argv.index('--out') + 1], 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
    if '--ambiguous' in argv:
        open(argv[argv.index('--ambiguous') + 1], 'w', encoding='utf-8').write('\n'.join(alines) + '\n')
    c = Counter(r for _o, _off, r, _t in rules)
    print('fields with uses: %d; rule-labelled %d (%s); ambiguous %d (%.0f%%)' % (
        len(rules) + len(amb), len(rules), ', '.join('%s %d' % kv for kv in c.most_common()), len(amb),
        100.0 * len(amb) / max(1, len(rules) + len(amb))))
    if '--out' not in argv:
        print('\n'.join(lines[:40]))
    return 0


def selftest():
    U = lambda c, t, fn='sub_1', at='+0': {'cat': c, 'text': t, 'fn': fn, 'at': at}
    cases = [
        ({'off': 8, 'uses': [U('state', 'switch (p+8)')]}, 'state'),
        ({'off': 12, 'uses': [U('wconst', '1'), U('wconst', '0', 'sub_2'), U('gate', 'if (p+12 == 0)', 'sub_3')]}, 'flag'),
        ({'off': 16, 'uses': [U('wret', 'from call result'), U('deref', 'read through [ptr+144]')]}, 'pointer'),
        ({'off': 20, 'uses': [U('load', 'lwz'), U('arg', 'r4 of sub_823BF6B8'), U('arg', 'r4 of sub_823BF6B8', 'sub_9')]}, 'argument'),
        ({'off': 24, 'uses': [U('copyfrom', 'from +28'), U('copyto', 'to +32')]}, 'copy'),
        ({'off': 36, 'uses': [U('wconst', '7', 'ctor'), U('load', 'lwz')]}, 'config'),
        ({'off': 40, 'uses': [U('wconst', '300'), U('gate', 'if (p+40 > 2)'), U('arg', 'r5 of sub_X')]}, None),
    ]
    fails = []
    for f, want in cases:
        got = rule_for(f, frozenset({'ctor'}))[0]
        if got != want:
            fails.append('+%d: %s != %s' % (f['off'], got, want))
    print('qfieldrules selftest: %s' % ('PASS (%d cases)' % len(cases) if not fails else 'FAIL ' + '; '.join(fails)))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
