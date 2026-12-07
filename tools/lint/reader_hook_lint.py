r"""S111 NODENAMES review: READER-HOOK LINT. A run-time reader hook (a function pointer our code reads the game's image through, set by an installer
unit) must have exactly one installer linked into every binary we ship whose sources reach the hook's header. With none, the hook stays null and the
reader falls back to out\harness\index\image.bin, which no player has (S111: the Arena Viewer read an empty alias table); with two, static-init order
decides which one wins.

  py -I tools\lint\reader_hook_lint.py [--root DIR]     exit 1 on a violation (the planted twins run first, every time)
  py -I tools\lint\reader_hook_lint.py --selftest       the planted twins only

HOOKS: (hook, the header whose code reads it, the installer's text). A new hook = one line.
BINARIES: (name, the build list it is compiled from). A unit "reaches" a header through the quoted #include closure (tools\handback\check_units.py
closure); an installer is a LISTED .cpp whose text assigns the hook."""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(HERE, '..', 'handback'))
import check_units  # noqa: E402  (closure)

HOOKS = [
    ('NodeAliasImageReader', 'src/assets/node_alias.h', re.compile(r'NodeAliasImageReader\(\)\s*=\s*&')),
]


def _read(root, rel):
    try:
        return open(os.path.join(root, rel.replace('/', os.sep)), encoding='utf-8', errors='replace').read()
    except OSError:
        return None


def game_sources(read):
    """CMakeLists.txt: set(WWE2K14_MAIN_SOURCES ...) (S115 SPLIT: the main group, main.cpp and the hook parts), set(WWE2K14_SOURCES ...) and
    target_sources(wwe2k14 ...) (the game exe; the phone's libwwe2k14.so is the same lists)."""
    t = read('CMakeLists.txt') or ''
    if t.find('set(WWE2K14_SOURCES') < 0:
        return []
    out = []
    for key in ('set(WWE2K14_MAIN_SOURCES', 'set(WWE2K14_SOURCES'):
        a = t.find(key)
        if a < 0:
            continue
        b = t.find('\n)', a)
        for ln in t[a:b].split('\n')[1:]:
            ln = ln.split('#')[0].strip()
            if ln.endswith('.cpp'):
                out.append(ln)
    out += re.findall(r'target_sources\(wwe2k14 PRIVATE ([\w/.-]+\.cpp)\)', t)
    return out


def viewer_sources(read):
    """tools\\assets\\build_viewer.ps1, the player build (no -Backend rdr): $names (src\\assets\\view\\NAME.cpp), the default seam, the $repo sources."""
    t = read('tools/assets/build_viewer.ps1') or ''
    m = re.search(r"\$names = @\((.*?)\)", t, re.S)
    seam = re.search(r"if \(-not \$Seam\) \{ \$Seam = Join-Path \$v '([\w.]+\.cpp)'", t)
    if not m or not seam:
        return []
    rdr = re.search(r"if \(\$Backend -eq 'rdr'\) \{.*?\n\}", t, re.S)
    body = t.replace(rdr.group(0), '') if rdr else t
    out = ['src/assets/view/%s.cpp' % n for n in re.findall(r"'([\w]+)'", m.group(1))] + ['src/assets/view/' + seam.group(1)]
    out += [p.replace('\\', '/') for p in re.findall(r"\$srcs \+= @\(Join-Path \$repo '([\w\\/.]+\.cpp)'\)", body)]
    return out


def phone_viewer_sources(read):
    """src\\launcher_mobile\\CMakeLists.txt: add_library(viewer SHARED ...) (${VIEW} = src/assets/view, ${REPO} = the repo; imgui is not ours)."""
    t = read('src/launcher_mobile/CMakeLists.txt') or ''
    a = t.find('add_library(viewer SHARED')
    if a < 0:
        return []
    b = t.find(')', a)
    out = []
    for tok in t[a + len('add_library(viewer SHARED'):b].split():
        tok = tok.strip('"')
        if tok.startswith('${VIEW}/'):
            out.append('src/assets/view/' + tok[len('${VIEW}/'):])
        elif tok.startswith('${REPO}/'):
            out.append(tok[len('${REPO}/'):])
    return out


BINARIES = [
    ('the game exe / libwwe2k14.so (CMakeLists.txt WWE2K14_SOURCES)', game_sources),
    ('wwe2k14_assets.exe (tools\\assets\\build_viewer.ps1)', viewer_sources),
    ('libviewer.so (src\\launcher_mobile\\CMakeLists.txt viewer)', phone_viewer_sources),
]


def lint(root, read=None):
    """[problem lines] for the tree (read(rel) = a file's text, None = absent)."""
    read = read or (lambda rel: _read(root, rel))
    problems = []
    for name, extract in BINARIES:
        srcs = extract(read)
        if not srcs:
            problems.append('%s: its build list could not be read (the extractor no longer matches the file): fix reader_hook_lint.py' % name)
            continue
        reach = check_units.closure(root, srcs, read)
        for hook, header, installs in HOOKS:
            if header not in reach:
                continue
            inst = [s for s in srcs if s.endswith('.cpp') and installs.search(read(s) or '')]
            if len(inst) != 1:
                problems.append('%s: its sources reach %s but link %d installers of %s (%s): it must link exactly one'
                                % (name, header, len(inst), hook, ', '.join(inst) or 'none: the hook stays null, the reader falls back to image.bin a player does not have'))
    return problems


def selftest(root=ROOT, out=print):
    ok = True

    def expect(label, good, extra=''):
        nonlocal ok
        out('  %s %s%s' % ('ok  ' if good else 'FAIL', label, '' if good else ': ' + extra))
        ok &= bool(good)

    base = lambda rel: _read(root, rel)  # noqa: E731

    def with_text(rel, fn):
        return lambda p: fn(base(p) or '') if p == rel else base(p)

    real = lint(root)
    expect('the real tree has no problem', not real, '; '.join(real))
    for name, extract in BINARIES:
        expect('%s: the list is read (%d sources)' % (name, len(extract(base))), len(extract(base)) > 5)
    seam = 'src/assets/view/loader_seam_game.cpp'
    p = lint(root, with_text(seam, lambda t: HOOKS[0][2].sub('kDropped = (', t)))
    expect('planted: the viewer seam without its installer fails both viewers',
           sum('wwe2k14_assets.exe' in x or 'libviewer.so' in x for x in p) == 2, '; '.join(p))
    p = lint(root, with_text('CMakeLists.txt', lambda t: t.replace('    src/assets/node_alias_guest.cpp\n', '')))
    expect('planted: the game list without node_alias_guest.cpp fails the game exe', any('the game exe' in x and 'none' in x for x in p), '; '.join(p))
    # S115 SPLIT: the game target's main group is a second list, set(WWE2K14_MAIN_SOURCES ...): a unit listed there is linked into the game exe too
    moved = lambda t: t.replace('    src/assets/node_alias_guest.cpp\n', '').replace('set(WWE2K14_MAIN_SOURCES\n', 'set(WWE2K14_MAIN_SOURCES\n    src/assets/node_alias_guest.cpp\n')  # noqa: E731
    p = lint(root, with_text('CMakeLists.txt', moved))
    expect('planted: the installer listed in the main group (WWE2K14_MAIN_SOURCES) still counts for the game exe',
           'set(WWE2K14_MAIN_SOURCES' in (base('CMakeLists.txt') or '') and not any('the game exe' in x for x in p), '; '.join(p))
    p = lint(root, with_text('src/assets/wrestler_roster.cpp', lambda t: t + '\nconst bool k2 = (assets::NodeAliasImageReader() = &Other, true);\n'))
    expect('planted: a second installer in the game list fails the game exe', any('the game exe' in x and '2 installers' in x for x in p), '; '.join(p))
    p = lint(root, with_text('tools/assets/build_viewer.ps1', lambda t: t.replace('$names = @(', '$nams = @(')))
    expect('planted: a viewer build script the extractor cannot read fails loudly', any('could not be read' in x for x in p), '; '.join(p))
    return ok


def main(argv=None):
    a = sys.argv[1:] if argv is None else argv
    root = a[a.index('--root') + 1] if '--root' in a else ROOT
    if '--selftest' in a:
        ok = selftest(root)
        print('selftest ' + ('PASSED' if ok else 'FAILED'))
        return 0 if ok else 1
    lines = []
    if not selftest(root, out=lines.append):
        print('reader_hook_lint: the planted twins did not behave (the lint cannot be trusted):')
        print('\n'.join(x for x in lines if 'FAIL' in x))
        return 1
    probs = lint(root)
    for x in probs:
        print('FAIL ' + x)
    print('reader_hook_lint: %d hook(s) x %d shipped binaries, %s' % (len(HOOKS), len(BINARIES), '%d problem(s)' % len(probs) if probs else 'every reaching binary links exactly one installer'))
    return 1 if probs else 0


if __name__ == '__main__':
    sys.exit(main())
