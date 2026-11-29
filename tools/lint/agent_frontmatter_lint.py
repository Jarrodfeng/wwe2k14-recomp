r"""agent_frontmatter_lint (S111 2026-11-29): every agent definition in .claude\agents\*.md must keep a frontmatter the harness can parse.

BATCHSPLIT's doc edit put "qbatches.py: PER_BATCH" (an unquoted ': ') into the one-line `description` of sheet-labeller and ours-labeller: YAML reads a
plain scalar holding ': ' as a nested mapping, the frontmatter fails, and both agent types silently disappeared from the session. Checks per file:
  - the file opens with '---' and the frontmatter closes with '---';
  - `name:` and `description:` are present, `name` equals the file stem;
  - no plain (unquoted) value holds ': ' or ' #' (a YAML comment start), and none starts with a YAML indicator ([ { & * ! | > % @ `).
    py -I tools\lint\agent_frontmatter_lint.py [--selftest]       exit 1 on a problem (file + key printed)
"""
import glob
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
INDICATORS = tuple('[{&*!|>%@`')


def problems_of(path, text):
    out = []
    lines = text.split('\n')
    if not lines or lines[0].strip() != '---':
        return ['%s: no frontmatter (first line is not ---)' % path]
    try:
        end = [ln.strip() for ln in lines].index('---', 1)
    except ValueError:
        return ['%s: the frontmatter never closes with ---' % path]
    keys = {}
    for ln in lines[1:end]:
        m = re.match(r'^([A-Za-z_][\w-]*):(?:\s(.*))?$', ln)
        if not m:
            continue
        k, v = m.group(1), (m.group(2) or '').strip()
        keys[k] = v
        if not v or v[0] in '"\'':
            continue
        if ': ' in v or ' #' in v:
            i = v.find(': ') if ': ' in v else v.find(' #')
            out.append('%s: `%s` holds an unquoted %r near ...%s... (quote the value or drop the colon)' % (path, k, v[i:i + 2], v[max(0, i - 30):i + 10]))
        if v.startswith(INDICATORS):
            out.append('%s: `%s` starts with the YAML indicator %r (quote the value)' % (path, k, v[0]))
    for need in ('name', 'description'):
        if need not in keys:
            out.append('%s: no `%s:` line' % (path, need))
    stem = os.path.splitext(os.path.basename(path))[0]
    if keys.get('name') and keys['name'].strip('"\'') != stem:
        out.append('%s: name %r is not the file stem %r' % (path, keys['name'], stem))
    return out


def run(root=ROOT):
    probs = []
    files = sorted(glob.glob(os.path.join(root, '.claude', 'agents', '*.md')))
    for p in files:
        with open(p, encoding='utf-8', errors='replace') as fh:
            probs += problems_of(os.path.relpath(p, root), fh.read())
    return files, probs


def selftest():
    good = '---\nname: x\ndescription: Reads one batch (split by tools\\q\\qbatches.py, PER_BATCH sheets).\nmodel: sonnet\n---\nbody: with a colon is fine\n'
    cases = [
        ('good', good, 0),
        ('colon in description (the BATCHSPLIT break)', good.replace('qbatches.py, PER', 'qbatches.py: PER'), 1),
        ('quoted colon is fine', good.replace('description: Reads', 'description: "Reads').replace('sheets).\n', 'sheets): ok"\n'), 0),
        ('comment start', good.replace('(split', '#split').replace('one batch #split', 'one batch #split'), 1),
        ('no close', good.replace('\n---\nbody', '\nbody'), 1),
        ('name not the stem', good.replace('name: x', 'name: y'), 1),
    ]
    fails = []
    for label, text, want in cases:
        got = len(problems_of('x.md', text))
        if (got > 0) != (want > 0):
            fails.append('%s: %d problems, wanted %s' % (label, got, 'some' if want else 'none'))
    print('agent_frontmatter_lint selftest: %s' % ('PASS' if not fails else 'FAIL ' + '; '.join(fails)))
    return 1 if fails else 0


def main(argv):
    if '--selftest' in argv:
        return selftest()
    files, probs = run()
    for p in probs:
        print('FAIL ' + p)
    print('agent_frontmatter_lint: %d agent definitions, %d problem(s)' % (len(files), len(probs)))
    return 1 if probs else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
