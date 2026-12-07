r"""app_units (S115 SPLIT, steps S3a + S3b; docs\research\s115\SPLIT3PROBE.md): the App's method bodies leave the class.

src\wwe2k14_app.h used to hold the App's start-up code as in-class method bodies, after ~170 module includes, so every header of
ours reached src\main.cpp. This tool moves, VERBATIM and by NAME (no line numbers: it re-anchors on whatever the text is):

  * the live scene's contributor block of OnPostSetup (the lines after the statement that calls xdet_check::PostSetup and before the
    statement diag::Init) into a method of its own, RegisterSceneContributors (S3a);
  * every method body named in UNITS out of the class into its unit (`RET Wwe2k14App::NAME(PARAMS) { body }`), the class keeping the
    declaration; a method that stands under `#if` in the class is wrapped in the same condition in its unit (S3b);
  * the module includes and the REXCVAR_DECLARE lines between the system includes and the static_assert into src\app_modules.h,
    which every unit includes (the same text before the same bodies: the first commit changes no meaning). Narrowing each unit's
    includes to what it names is the next commit, by hand, judged by the compiler.

After it src\wwe2k14_app.h includes no module of ours, so src\main.cpp reaches none.

  py -I tools\compile\app_units.py                 apply (a second run changes nothing)
  py -I tools\compile\app_units.py --check         the gate's rule: no method body in the class but KEEP's, no module include in
                                                   wwe2k14_app.h, every unit (and EXTRA) exists and is named in CMakeLists.txt, and
                                                   every self-registering header is compiled (tools\compile\self_reg_gate.py)
  py -I tools\compile\app_units.py --restore-check REV   the bodies on disk == the bodies this tool makes from REV's wwe2k14_app.h
                                                   (each unit from its first line that is not a comment, an include or blank: the
                                                   include lists are the second commit's, by hand)

S3b-2 (the second commit, by hand): each unit includes what its bodies name; src\app_modules.h is gone, the App's own REXCVAR_DECLARE
block is src\app\app_cvars.h, and src\app\app_registrations.cpp includes the headers that work only by being included.
  py -I tools\compile\app_units.py --stage DIR [--note-sites]   write the results under DIR, touch nothing (--note-sites: the
                                                   delete rows / pairs of a settle note for the header)
  py -I tools\compile\app_units.py --selftest
  py -I tools\compile\app_units.py --print-text    the App's whole text (app_text()): what a pin of an include / a call / a list reads
"""
import argparse
import hashlib
import io
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
APP = 'src/wwe2k14_app.h'
MODULES = 'src/app_modules.h'   # beside wwe2k14_app.h: its include lines are relative to src, as they were in that header
KEEP = ('Create',)
CARVE = dict(method='OnPostSetup', new='RegisterSceneContributors', after='wwe2k14::xdet_check::PostSetup(', before='wwe2k14::diag::Init();',
             call='    RegisterSceneContributors();  // S115 S3a: the live scene\'s class contributors, the movie planes\' arming and the game folder (src\\scene_live\\register_contributors.cpp)\n',
             comment='  // S115 S3a: the live scene writer\'s class contributors register once, before any sink can attach (moved verbatim out of OnPostSetup).\n')
UNITS = [
    ('src/app/app_pre_setup.cpp', 'the settings: where the game files are, and every default applied before the runtime starts', ['OnConfigurePaths', 'OnPreSetup']),
    ('src/app/app_post_setup.cpp', 'logging up, the installs after set-up, the last steps before the game\'s first thread',
     ['OnPostInitLogging', 'OnPostSetup', 'OnPreLaunchModule', 'MountCachePartition', 'DumpRequestedWords', 'SourceName']),
    ('src/app/app_dialogs.cpp', 'the overlay drawer, the dialogs and the installs that need the window', ['OnCreateImmediateDrawer', 'CreateAchievementNotificationDialog', 'OnCreateDialogs', 'InstallWithoutDrawer', 'ApplyWindowIcon']),
    ('src/app/app_close.cpp', 'close, focus and shutdown', ['OnWindowCloseRequested', 'OnWindowFocusChanged', 'OnClosing', 'OnShutdown']),
    ('src/scene_live/register_contributors.cpp', 'the live scene\'s class contributors (S3a)', ['RegisterSceneContributors']),
]
# S3b-2: the App's units that hold no moved body (the App's switch declarations; the one includer of the self-registering headers)
# S115 LONGPOLE: and the units carved out of OnPostSetup / InstallWithoutDrawer / RegisterSceneContributors by include family (members
# declared in the class, called where the statements stood; --restore-check compares UNITS' bodies only)
EXTRA = ['src/app/app_cvars.h', 'src/app/app_registrations.cpp', 'src/app/app_run_wiring.cpp', 'src/app/app_mouse.cpp',
         'src/scene_live/register_contributors_stage.cpp']


class Refused(Exception):
    pass


def blank(text):
    """comments, strings and character literals as spaces (same length, newlines kept)."""
    if re.search(r'\bR"', text):
        raise Refused('a raw string literal: this reader does not know it')
    out, i, n = [], 0, len(text)
    while i < n:
        two = text[i:i + 2]
        c = text[i]
        if two == '//':
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i))
            i = j
        elif two == '/*':
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', text[i:j]))
            i = j
        elif c == '"' or (c == "'" and not (i and text[i - 1].isalnum())):
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            j = min(j + 1, n)
            out.append(c + ' ' * (j - i - 2) + c if j - i >= 2 else c)
            i = j
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def brace_events(code):
    """[(pos, char, depth after)] of every brace, preprocessor-aware: an #else / #elif arm starts at the depth its #if started at
    (an `if (false) {` in one arm and an `if (x) {` in the other open ONE block). Arms that end at different depths are refused."""
    ev, depth, stack, pos = [], 0, [], 0
    for line in code.split('\n'):
        s = line.lstrip()
        if s.startswith('#'):
            kw = re.match(r'#\s*(\w+)', s)
            kw = kw.group(1) if kw else ''
            if kw in ('if', 'ifdef', 'ifndef'):
                stack.append([depth, None])
            elif kw in ('else', 'elif') and stack:
                if stack[-1][1] is None:
                    stack[-1][1] = depth
                elif stack[-1][1] != depth:
                    raise Refused('the arms of a conditional end at different brace depths (line %d)' % (code.count('\n', 0, pos) + 1))
                depth = stack[-1][0]
            elif kw == 'endif' and stack:
                start, arm = stack.pop()
                if arm is not None and arm != depth:
                    raise Refused('the arms of a conditional end at different brace depths (line %d)' % (code.count('\n', 0, pos) + 1))
        else:
            for k, c in enumerate(line):
                if c == '{':
                    depth += 1
                    ev.append((pos + k, c, depth))
                elif c == '}':
                    depth -= 1
                    ev.append((pos + k, c, depth))
        pos += len(line) + 1
    return ev


def close_of(ev, open_pos):
    for k, (p, c, d) in enumerate(ev):
        if p == open_pos:
            for p2, c2, d2 in ev[k + 1:]:
                if c2 == '}' and d2 == d - 1:
                    return p2
    raise Refused('no closing brace for the brace at offset %d' % open_pos)


METHOD = re.compile(r'^  (?!if\b|for\b|while\b|switch\b|return\b|else\b|using\b)((?:static\s+)?[\w:<>,\*& ]+?)\b(\w+)\(([^;{}]*?)\)\s*(const\s*)?(override\s*)?\{', re.M)


def read_class(text):
    """(methods, class open, class close): each method = dict(name, start, open, close, ret, params, const, conds)."""
    code = blank(text)
    ev = brace_events(code)
    cls = code.find('class Wwe2k14App')
    if cls < 0:
        raise Refused('class Wwe2k14App not found')
    c_open = code.find('{', cls)
    c_close = close_of(ev, c_open)
    out, pos = [], c_open + 1
    while True:
        m = METHOD.search(code, pos)
        if not m or m.start() > c_close:
            break
        o = m.end() - 1
        cl = close_of(ev, o)
        out.append(dict(name=m.group(2), start=m.start(), open=o, close=cl, ret=m.group(1).strip(), params=text[m.start(3):m.end(3)], const=bool(m.group(4)),
                        conds=conds_at(code, text, c_open, m.start())))
        pos = cl + 1
    return out, c_open, c_close


def conds_at(code, text, lo, hi):
    """the conditions open at hi (directive lines of the class body before it), as `#if` lines to wrap a moved definition in."""
    stack, pos = [], lo
    for line in text[lo:hi].split('\n'):
        s = code[pos:pos + len(line)].lstrip()
        if s.startswith('#'):
            m = re.match(r'#\s*(\w+)\s*(.*)', s)
            kw, rest = m.group(1), text[pos:pos + len(line)].split(m.group(1), 1)[1].strip()
            rest = re.sub(r'\s*//.*$', '', rest)
            if kw == 'if':
                stack.append('#if ' + rest)
            elif kw == 'ifdef':
                stack.append('#if defined(%s)' % rest)
            elif kw == 'ifndef':
                stack.append('#if !defined(%s)' % rest)
            elif kw == 'else' and stack:
                stack[-1] = '#if !(%s)' % stack[-1][4:]
            elif kw == 'elif':
                raise Refused('#elif around a method: write the condition by hand')
            elif kw == 'endif' and stack:
                stack.pop()
        pos += len(line) + 1
    return stack


def up(path):
    """the relative way from a unit's folder to src (a quoted include is looked up beside the includer first)."""
    return '../' * (path.count('/') - 1)


def line_start(text, pos):
    return text.rfind('\n', 0, pos) + 1


def line_end(text, pos):
    j = text.find('\n', pos)
    return len(text) if j < 0 else j + 1


def carve(text):
    """the contributor block of OnPostSetup as a method of its own (in the class, right after OnPostSetup). No-op when done."""
    methods, _o, _c = read_class(text)
    names = {m['name'] for m in methods}
    if CARVE['new'] in names or re.search(r'\bvoid\s+%s\s*\(\s*\)\s*;' % CARVE['new'], text):
        return text, None
    host = [m for m in methods if m['name'] == CARVE['method']]
    if not host:
        return text, None   # already moved out of the class by an earlier run
    host = host[0]
    code = blank(text)
    a = code.find(CARVE['after'], host['open'], host['close'])
    b = code.find(CARVE['before'], max(a, 0), host['close'])
    if a < 0 or b < 0:
        raise Refused('%s: the anchors of the contributor block were not found (%r ... %r)' % (CARVE['method'], CARVE['after'], CARVE['before']))
    a, b = line_end(text, a), line_start(text, b)
    block = text[a:b]
    ev = brace_events(blank(block))
    if ev and ev[-1][2] != 0:
        raise Refused('the contributor block does not close its own braces')
    members = sorted(set(re.findall(r'(?<![\w:.>])(user_data_root|runtime|window|app_context|imgui_drawer|immediate_drawer)\(\)', blank(block))))
    end = host['close'] + 1
    new = (text[:a] + CARVE['call'] + text[b:end] + '\n\n' + CARVE['comment'] + '  void %s() {\n' % CARVE['new'] + block + '  }' + text[end:])
    return new, dict(lines=block.count('\n'), members=members)


def split(text, nl='\n'):
    """(new header text, {unit path: text}, modules header text or None, report)."""
    report = []
    text, carved = carve(text)
    if carved:
        report.append('S3a: the contributor block (%d lines) is %s(); App members it calls besides game_data_root(): %s' % (carved['lines'], CARVE['new'], carved['members'] or 'none'))
    methods, c_open, c_close = read_class(text)
    by = {m['name']: m for m in methods}
    want = [n for _u, _w, ns in UNITS for n in ns]
    stray = [m['name'] for m in methods if m['name'] not in want and m['name'] not in KEEP]
    if stray:
        raise Refused('method bodies in the class that no unit of UNITS names: %s (add them to a unit, or to KEEP)' % ', '.join(stray))
    units = {}
    for path, what, names in UNITS:
        parts = []
        for n in names:
            m = by.get(n)
            if not m:
                continue
            if '=' in m['params']:
                raise Refused('%s has a default argument: its declaration keeps it, the definition must not; move it by hand' % n)
            ret = re.sub(r'^static\s+', '', m['ret'])
            body = text[m['open']:m['close'] + 1]
            d = '%s Wwe2k14App::%s(%s)%s %s\n' % (ret, n, m['params'], ' const' if m['const'] else '', body)
            if m['conds']:
                d = '\n'.join(m['conds']) + '\n' + d + '#endif\n' * len(m['conds'])
            parts.append(d)
        if parts:
            units[path] = ('// S115 SPLIT S3 (tools/compile/app_units.py): Wwe2k14App, %s. The class is declared in src/wwe2k14_app.h; this unit is a member of the\n'
                           '// main group (CMakeLists.txt WWE2K14_MAIN_SOURCES: src/pch_main.h is its precompiled header). Moved verbatim out of the class.\n'
                           '#include "%swwe2k14_app.h"\n\n#include "%sapp_modules.h"\n\n' % (what, up(path), up(path))) + '\n'.join(parts)
            report.append('%s: %s' % (path, ', '.join(n for n in names if n in by)))
    # the class keeps declarations (back to front, so offsets hold)
    for m in sorted((m for m in methods if m['name'] in want), key=lambda x: -x['start']):
        sig = text[m['start']:m['open']].rstrip()
        text = text[:m['start']] + sig + ';' + text[m['close'] + 1:]
    # the module includes and cvar declarations: everything from the first include of ours after the system includes to the static_assert's comment
    modules = None
    lines = text.split('\n')
    sys_inc = [i for i, ln in enumerate(lines) if re.match(r'#include <', ln)]
    sa = [i for i, ln in enumerate(lines) if ln.startswith('static_assert(REX_PHYS_HOST_OFFSET')]
    if sys_inc and sa:
        first = next((i for i in range(sys_inc[-1] + 1, sa[0]) if re.match(r'#include "', lines[i])), None)
        last = sa[0]
        while last > 0 and lines[last - 1].startswith('//'):
            last -= 1
        while first is not None and last > first and not lines[last - 1].strip():
            last -= 1
        if first is not None and first < last:
            region = lines[first:last]
            modules = ('// S115 SPLIT S3 (tools/compile/app_units.py): the modules the App\'s units name, and the App\'s own switch declarations. Moved verbatim out of\n'
                       '// src/wwe2k14_app.h, which now includes none of them (so src/main.cpp reaches none). Every unit of the App includes this file; narrowing each unit to\n'
                       '// the modules it names is docs/research/s115/SPLIT3PROBE.md section 4 (S3b-2).\n#pragma once\n\n' + '\n'.join(region) + '\n')
            text = '\n'.join(lines[:first] + lines[last:])
            report.append('%s: %d lines out of the header' % (MODULES, len(region)))
    if nl != '\n':
        text = text.replace('\n', nl)
        units = {p: t.replace('\n', nl) for p, t in units.items()}
        modules = modules.replace('\n', nl) if modules else None
    return text, units, modules, report


def read_text(path):
    raw = io.open(path, 'rb').read().decode('utf-8')
    nl = '\r\n' if '\r\n' in raw else '\n'
    return raw.replace('\r\n', '\n'), nl


def write_text(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    io.open(path, 'wb').write(text.encode('utf-8'))


def check(root):
    problems = []
    text, _nl = read_text(os.path.join(root, APP))
    methods, _o, _c = read_class(text)
    bodies = [m['name'] for m in methods if m['name'] not in KEEP]
    if bodies:
        problems.append('%s: method bodies in the class: %s (run tools\\compile\\app_units.py)' % (APP, ', '.join(bodies)))
    ours = [ln for ln in text.split('\n') if re.match(r'\s*#\s*include\s+"', ln) and 'dev_build.h' not in ln]
    if ours:
        problems.append('%s includes %d header(s) of ours, so src/main.cpp reaches them again: %s' % (APP, len(ours), '; '.join(x.strip() for x in ours[:4])))
    cm = io.open(os.path.join(root, 'CMakeLists.txt'), encoding='utf-8', errors='replace').read()
    m = re.search(r'set\(WWE2K14_MAIN_SOURCES(.*?)\n\)', cm, re.S)
    listed = m.group(1) if m else ''
    for path in [u for u, _w, _n in UNITS] + EXTRA:
        if not os.path.isfile(os.path.join(root, path)):
            problems.append('%s does not exist' % path)
        elif path.endswith('.cpp') and path not in listed:
            problems.append('%s is not named in set(WWE2K14_MAIN_SOURCES ...) of CMakeLists.txt' % path)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import self_reg_gate
    problems += ['%s registers by being included (%s) and no unit of the game includes it (src/app/app_registrations.cpp is their includer)'
                 % (h, ', '.join(n)) for h, n in self_reg_gate.unreached(root)]
    return problems


def body_text(text):
    """a unit's text from its first line that is not blank, a comment, an include, #pragma or #define (the unit's preamble): what --restore-check compares (the include
    list above it is S3b-2's, by hand)."""
    lines = text.split('\n')
    for i, ln in enumerate(lines):
        s = ln.strip()
        if s and not s.startswith('//') and not re.match(r'#\s*(include|pragma|define)\b', s):
            return '\n'.join(lines[i:])
    return ''


def app_text(root=REPO):
    """The App's whole text for a tool that pins a line of it (an include, a call, a list): the header, the modules header and every
    unit, joined in that order. A pin written against this survives a body moving between units."""
    parts = []
    for path in [APP, MODULES] + [u for u, _w, _n in UNITS] + EXTRA:
        p = os.path.join(root, path)
        if os.path.isfile(p):
            parts.append('// ==== %s\n' % path + read_text(p)[0])
    return '\n'.join(parts)


def sha1_lines(lines):
    return hashlib.sha1(('\n'.join(lines) + '\n').encode('utf-8')).hexdigest()


def note_sites(orig):
    """the settle note's site block for the header: delete rows (line numbers of the file as committed) + the pairs applied after them."""
    methods, _o, _c = read_class(orig)
    lines = orig.split('\n')
    want = [n for _u, _w, ns in UNITS for n in ns]
    rows, pairs = [], []
    sys_inc = [i for i, ln in enumerate(lines) if re.match(r'#include <', ln)]
    sa = [i for i, ln in enumerate(lines) if ln.startswith('static_assert(REX_PHYS_HOST_OFFSET')][0]
    first = next(i for i in range(sys_inc[-1] + 1, sa) if re.match(r'#include "', lines[i]))
    last = sa
    while lines[last - 1].startswith('//'):
        last -= 1
    while not lines[last - 1].strip():
        last -= 1
    rows.append((first + 1, last))
    for m in methods:
        if m['name'] not in want:
            continue
        l0 = orig.count('\n', 0, m['open']) + 1
        l1 = orig.count('\n', 0, m['close']) + 1
        rows.append((l0 + 1, l1))
        sig = lines[l0 - 1]
        new = sig.rstrip()[:-1].rstrip() + ';'
        if m['name'] == CARVE['method']:
            new += '\n\n' + CARVE['comment'].rstrip('\n') + '\n  void %s();' % CARVE['new']
        pairs.append((sig, new))
    out = ['```delete']
    for a, b in rows:
        out.append('lines %d-%d sha1 %s' % (a, b, sha1_lines(lines[a - 1:b])))
    out.append('```')
    for cur, new in pairs:
        out += ['```current', cur, '```', '```new', new, '```']
    return '\n'.join(out) + '\n'


SELF = '''// app
#pragma once
#include <string>

#include "a.h"
#include "b.h"
REXCVAR_DECLARE(bool, x);

// the assert's comment
static_assert(REX_PHYS_HOST_OFFSET(1) == 1, "x");

class Wwe2k14App : public rex::ReXApp {
 public:
  static int Create(
      int ctx) {
    return 1;
  }

  // post
  void OnPostSetup() override {
    first();
    wwe2k14::xdet_check::PostSetup(game_data_root());  // note
    // block
#if defined(__ANDROID__)
    if (false) {
#else
    if (REXCVAR_GET(x)) {
#endif
      reg("}");
    }
    wwe2k14::diag::Init();
  }
#if defined(__ANDROID__)
  void OnClosing(rex::ui::UIEvent& e) override {
    (void)e;
  }
#endif

 private:
  static std::string_view SourceName(int source) {
    return "?";
  }
};
'''


def selftest():
    fails = []

    def ok(cond, what):
        if not cond:
            fails.append(what)

    h, units, mod, rep = split(SELF)
    post = units.get('src/app/app_post_setup.cpp', '')
    reg = units.get('src/scene_live/register_contributors.cpp', '')
    close = units.get('src/app/app_close.cpp', '')
    ok('void OnPostSetup() override;' in h and 'void RegisterSceneContributors();' in h and 'first();' not in h, 'the class keeps declarations only')
    ok('static int Create(' in h and 'return 1;' in h, 'Create stays in the class')
    ok('void Wwe2k14App::OnPostSetup() {\n    first();' in post and 'RegisterSceneContributors();  // S115 S3a' in post and 'wwe2k14::diag::Init();\n  }' in post, 'OnPostSetup moved with the call in the block\'s place')
    ok('void Wwe2k14App::RegisterSceneContributors() {\n    // block\n#if defined(__ANDROID__)\n    if (false) {\n#else\n    if (REXCVAR_GET(x)) {\n#endif\n      reg("}");\n    }\n  }' in reg, 'the block moved verbatim, both arms, the brace in the string ignored')
    ok('#if defined(__ANDROID__)\nvoid Wwe2k14App::OnClosing(rex::ui::UIEvent& e) {\n    (void)e;\n  }\n#endif' in close, 'a method under #if is wrapped in its condition')
    ok('std::string_view Wwe2k14App::SourceName(int source) {' in post and 'static std::string_view SourceName(int source);' in h, 'static stays on the declaration only')
    ok(mod is not None and '#include "a.h"\n#include "b.h"\nREXCVAR_DECLARE(bool, x);\n' in mod and '#include "a.h"' not in h and 'static_assert(' in h and "// the assert's comment" in h, 'the module includes moved, the assert stays')
    h2, units2, mod2, _r = split(h)
    ok(h2 == h and not units2 and mod2 is None, 'a second run changes nothing')
    try:
        split(SELF.replace('  static std::string_view SourceName', '  void Stray() {\n  }\n  static std::string_view SourceName'))
        ok(False, 'a method no unit names is refused')
    except Refused:
        pass
    try:
        brace_events('#if A\n{\n#else\n{ {\n#endif\n')
        ok(False, 'arms of different depth are refused')
    except Refused:
        pass
    ok(body_text(post) == body_text(post.replace('#include "../app_modules.h"', '#include "app_cvars.h"\n#include "../a.h"  // why')) and body_text(post).startswith('void Wwe2k14App::OnPostInitLogging') is False
       and body_text(post).startswith('void Wwe2k14App::OnPostSetup'), 'restore-check compares the bodies, not the include list')
    sites = note_sites(SELF)
    ok(sites.count('lines ') == 4 and '  void OnPostSetup() override;\n\n  // S115 S3a' in sites, 'note sites: one row per moved body + the modules')
    print('app_units selftest: %s' % ('OK (11 cases)' if not fails else 'FAIL: ' + '; '.join(fails)))
    return 1 if fails else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=REPO)
    ap.add_argument('--src', help='read the header from this file (default: <root>/src/wwe2k14_app.h)')
    ap.add_argument('--stage', help='write the results under this folder; the tree is not touched')
    ap.add_argument('--note-sites', action='store_true')
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--restore-check', metavar='REV')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--print-text', action='store_true', help='the App\'s whole text (header + modules header + units) on stdout, for a tool that is not python')
    a = ap.parse_args(argv)
    if a.print_text:
        sys.stdout.buffer.write(app_text(a.root).encode('utf-8'))
        return 0
    if a.selftest:
        return selftest()
    try:
        if a.check:
            problems = check(a.root)
            for p in problems:
                print('app_units: ' + p)
            print('app_units --check: %s' % ('OK' if not problems else '%d problem(s)' % len(problems)))
            return 1 if problems else 0
        if a.restore_check:
            raw = subprocess.run(['git', '-C', a.root, 'show', '%s:%s' % (a.restore_check, APP)], capture_output=True, check=True).stdout.decode('utf-8').replace('\r\n', '\n')
            _h, units, _modules, _rep = split(raw)
            bad = []
            for path, want in sorted(units.items()):
                p = os.path.join(a.root, path)
                have = read_text(p)[0] if os.path.isfile(p) else None
                if have is None or body_text(have) != body_text(want):
                    bad.append(path)
            print('app_units --restore-check %s: %s' % (a.restore_check, 'OK (the bodies of %d units equal what the tool makes from that header)' % len(units) if not bad else 'DIFFER: ' + ', '.join(bad)))
            return 1 if bad else 0
        src = a.src or os.path.join(a.root, APP)
        orig, nl = read_text(src)
        header, units, modules, report = split(orig, nl)
        out_root = a.stage or a.root
        if a.note_sites:
            print(note_sites(orig))
        if not units and modules is None and header == orig.replace('\n', nl):
            print('app_units: nothing to move')
            return 0
        for path, text in units.items():
            if os.path.isfile(os.path.join(out_root, path)) and not a.stage:
                raise Refused('%s exists already: a body came back into the class; move it by hand into that unit' % path)
            write_text(os.path.join(out_root, path), text)
        if modules:
            write_text(os.path.join(out_root, MODULES), modules)
        write_text(os.path.join(out_root, APP), header)
        for r in report:
            print('app_units: ' + r)
        print('app_units: add to set(WWE2K14_MAIN_SOURCES ...) of CMakeLists.txt: ' + ' '.join(sorted(units)))
        return 0
    except Refused as e:
        print('app_units: REFUSED: %s' % e)
        return 1


if __name__ == '__main__':
    sys.exit(main())
