#!/usr/bin/env python3
r"""S111 ROWMAPLINT: a SmartMenu row is mapped to an item through the list record's position map, never as scroll + row.

The fact ([C], docs\research\s111\MOUSEBOX.md `## Review`): the rebuild sub_828407A0 packs the accepted items; record +20 = their count, record +188 = their
item indices by position; row k shows POSITION scroll + k; the cursor SM+352 is an ITEM index. So scroll + row is a position, and the item there is
menu_scroll::ListItemAt(sm, rd, scroll + row) (src\menu_scroll.h; the S67 bug: ItemAt returned scroll + row itself).

The lint reads every src\** and probes\** .h / .cpp / .cc except menu_scroll.h (the helpers' own home). In a file, the scroll names are the variable a call
ListScroll(..., NAME) fills. Any sum NAME + X / X + NAME (X not a number or a k-constant: kPanelRows is a position bound, fine) that is NOT inside the argument list of
ListItemAt( / ListPosOf( is a FAIL, with the file, the function and the fix (use ListItemAt). Text only, no compile.

  py -I tools\scene\rowmap_lint.py --root . [--selftest]      exit 0 PASS, 1 FAIL
"""
import os, re, sys, tempfile, shutil

EXT = ('.h', '.cpp', '.cc')
HOME = 'menu_scroll.h'
NAMES = re.compile(r'\bListScroll\s*\([^;{}]*?,\s*(\w+)\s*\)')
FUNC = re.compile(r'^ {0,2}(?:[\w:<>,&*\s]+?\s)?(\w+)\s*\([^;]*\)\s*(?:const\s*)?\{')
ALLOWED = ('ListItemAt', 'ListPosOf')


def strip(text):
    """Comments and string literals blanked (same length, newlines kept), so line numbers and columns hold."""
    out = []
    for m in re.finditer(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|[^/"\']+|.', text, re.S):
        s = m.group(0)
        out.append(re.sub(r'[^\n]', ' ', s) if s[0] in '/"\'' and len(s) > 1 else s)
    return ''.join(out)


def enclosing_calls(text, pos):
    """Names of the calls whose argument list holds text[pos] (innermost first)."""
    names, depth, i = [], 0, pos - 1
    while i >= 0:
        c = text[i]
        if c in ')]':
            depth += 1
        elif c in '([':
            if depth:
                depth -= 1
            elif c == '(':
                m = re.search(r'(\w+)\s*$', text[:i])
                names.append(m.group(1) if m else '')
        elif c in ';{}' and depth == 0:
            break
        i -= 1
    return names


def func_at(lines, ln):
    for i in range(ln, -1, -1):
        m = FUNC.match(lines[i])
        if m and m.group(1) not in ('if', 'for', 'while', 'switch', 'catch'):
            return m.group(1)
    return '(file scope)'


def scan_text(text, rel):
    clean = strip(text)
    scrolls = set(NAMES.findall(clean))
    out = []
    if not scrolls:
        return out
    lines = clean.split('\n')
    alt = '|'.join(sorted(scrolls))
    other = r'(?!k[A-Z]|\d)\w+'
    pats = [re.compile(r'\b(?:%s)\s*\+\s*(%s)' % (alt, other)), re.compile(r'(%s)\s*\+\s*\b(?:%s)\b' % (other, alt))]
    for p in pats:
        for m in p.finditer(clean):
            if any(n in ALLOWED for n in enclosing_calls(clean, m.start())):
                continue
            ln = clean.count('\n', 0, m.start())
            out.append((ln + 1, rel, func_at(lines, ln), text.split('\n')[ln].strip()))
    return sorted(set(out))


def scan(root):
    res = []
    for top in ('src', 'probes'):
        for dp, dn, fn in os.walk(os.path.join(root, top)):
            for f in fn:
                if f.endswith(EXT) and f != HOME:
                    path = os.path.join(dp, f)
                    with open(path, encoding='utf-8', errors='replace') as h:
                        res += scan_text(h.read(), os.path.relpath(path, root).replace('\\', '/'))
    return res


def report(res):
    for ln, rel, fn, src in res:
        print('FAIL %s:%d in %s(): `%s`: scroll + row is a list POSITION, not an item; the list holds only the accepted items packed '
              '(record +188). Fix: menu_scroll::ListItemAt(sm, rd, scroll + row) (position -> item) and ListPosOf for item -> position.' % (rel, ln, fn, src))


def selftest(root):
    bad = 0
    # 1) planted twin of the old ItemAt line, in a temp copy of the real file
    real = os.path.join(root, 'src', 'mouse_menu.h')
    with open(real, encoding='utf-8') as h:
        t = h.read()
    good = 'return ListItemAt(sm, scroll + row);'
    if good not in t:
        print('selftest: the current mouse_menu.h no longer holds the fixed line; update the selftest'); return 1
    if scan_text(t, 'src/mouse_menu.h'):
        print('selftest FAIL: the current mouse_menu.h must PASS'); bad += 1
    tw = t.replace(good, 'return scroll + row;')
    if len(scan_text(tw, 'src/mouse_menu.h')) != 1:
        print('selftest FAIL: the planted old ItemAt line (return scroll + row;) must FAIL once'); bad += 1
    # 2) twins: the cursor compare and the reversed sum fail; positions bounds / the helper's argument pass
    cases = [('int f(int sm){ int scroll=0; ListScroll(sm, scroll); return row + scroll == cursor; }', 1),
             ('int f(int sm){ int s2=0; ListScroll(sm, s2); int it = s2 + r; return it; }', 1),
             ('int f(int sm){ int scroll=0; ListScroll(sm, scroll); return ListItemAt(sm, scroll + r); }', 0),
             ('int f(int sm){ int scroll=0; ListScroll(sm, scroll); return fp >= scroll + kPanelRows; }', 0),
             ('int f(int sm){ int scroll=0; ListScroll(sm, scroll); // scroll + row in a comment\n return 0; }', 0),
             ('int f(float scroll, float dy){ return scroll + dy; }', 0)]
    for src, want in cases:
        if len(scan_text(src, 'x.h')) != want:
            print('selftest FAIL: %r wanted %d' % (src, want)); bad += 1
    print('selftest: %s' % ('FAIL' if bad else 'ok'))
    return 1 if bad else 0


def main(argv):
    root = '.'
    if '--root' in argv:
        root = argv[argv.index('--root') + 1]
    if '--selftest' in argv:
        return selftest(root)
    res = scan(root)
    report(res)
    print('rowmap_lint: %s (%d)' % ('FAIL' if res else 'PASS', len(res)))
    return 1 if res else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
