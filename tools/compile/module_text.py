"""module_text (S115 SPLIT-3): the text of a module of ours = its header + the header's hooks part.

tools\\compile\\hook_units.py moves a header's strong definitions (hooks, mid-asm and JNI functions) into <stem>.hooks.cpp beside
it. A tool that pins hook text by reading the header (a needle such as `REX_HOOK_RAW(sub_X)`, a hook body) reads the module
instead: the header, then, when it exists, the part. Same idea as tools\\equiv\\hook_passthrough.py `module_text`, for tools that
read files from the checkout.

  sys.path.insert(0, <repo>/tools/compile); from module_text import module_text, part_text
  module_text(root, 'src/x.h')       header text + '\\n' + part text (the header alone when there is no part)
  part_text(root, 'src/x.h')         '\\n' + part text, or '' (append it to a header text read some other way)
  part_rel('src/x.h')                'src/x.hooks.cpp' (any path; no check that it exists)

S115 S3: src/wwe2k14_app.h's parts are the App's units (tools/compile/app_units.py UNITS + EXTRA: src/app/*.cpp, app_cvars.h,
src/scene_live/register_contributors.cpp), so module_text(root, 'src/wwe2k14_app.h') is the App's whole text, as it was in the one header.
"""
import os
import sys

APP = 'src/wwe2k14_app.h'


def app_parts():
    """the App's units, in app_units' order (the bodies left the class into them)."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import app_units
    return [u for u, _w, _n in app_units.UNITS] + list(app_units.EXTRA)


def part_rel(rel):
    """the hooks part's path of a header path (same folder, <stem>.hooks.cpp); '' for a path that is not a .h."""
    return rel[:-2] + '.hooks.cpp' if rel.endswith('.h') else ''


def _read(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        return f.read()


def part_text(root, rel):
    """'\\n' + the text of rel's hooks part when the part exists, else ''. For the App's header: '\\n' + each of its units that exists."""
    if rel.replace('\\', '/') == APP:
        out = ''
        for u in app_parts():
            full = os.path.join(root, *u.split('/'))
            if os.path.isfile(full):
                out += '\n' + _read(full)
        return out
    p = part_rel(rel)
    if not p:
        return ''
    full = os.path.join(root, *p.replace('\\', '/').split('/'))
    return '\n' + _read(full) if os.path.isfile(full) else ''


def module_text(root, rel):
    """rel's text (as text-mode open() gives it) + part_text."""
    return _read(os.path.join(root, *rel.replace('\\', '/').split('/'))) + part_text(root, rel)


def includers(root, rel):
    """The files of rel's own folder (not recursive; .h / .cpp) whose text holds `#include "<rel's name>"`, sorted; rel's own hooks part
    is not one (S115 SPLIT-4: the part includes its header by construction, it is the header's module, not a second user). Each file is
    read alone, never as a module (a header's module holds its part's include)."""
    folder = os.path.join(root, *os.path.dirname(rel).replace('\\', '/').split('/'))
    name = os.path.basename(rel)
    own = os.path.basename(part_rel(rel))
    needle = '#include "%s"' % name
    return sorted(n for n in os.listdir(folder)
                  if n.endswith(('.h', '.cpp')) and n != own and n != name and needle in _read(os.path.join(folder, n)))


def fold_parts(texts):
    """{rel: text} of a tree walk (keys with '/'): each <stem>.hooks.cpp whose <stem>.h is a key is appended to the header's text
    and its own key dropped, so a lint that names the file holding a hook (or reads a hook from its header) sees the module.
    Returns the same dict."""
    for p in [k for k in texts if k.endswith('.hooks.cpp')]:
        h = p[:-len('.hooks.cpp')] + '.h'
        if h in texts:
            texts[h] = texts[h] + '\n' + texts.pop(p)
    if APP in texts:   # S115 S3: the App's units are the App header's parts (kept under their own keys too: a lint may name them)
        for u in app_parts():
            if u in texts:
                texts[APP] = texts[APP] + '\n' + texts[u]
    return texts


if __name__ == '__main__':
    import sys
    import tempfile
    d = tempfile.mkdtemp(prefix='module_text_')
    os.makedirs(os.path.join(d, 'src'))
    with open(os.path.join(d, 'src', 'a.h'), 'w') as f:
        f.write('header\n')
    with open(os.path.join(d, 'src', 'b.h'), 'w') as f:
        f.write('only\n')
    with open(os.path.join(d, 'src', 'a.hooks.cpp'), 'w') as f:
        f.write('REX_HOOK_RAW(sub_1) {}\n')
    bad = 0
    bad += module_text(d, 'src/a.h') != 'header\n\nREX_HOOK_RAW(sub_1) {}\n'
    bad += module_text(d, 'src/b.h') != 'only\n'
    bad += part_text(d, 'src/b.h') != '' or part_rel('src/a.cpp') != ''
    # includers: a.h's own part is not one; a second real includer is (the planted fault of the bus selftests' ONE-includer check)
    with open(os.path.join(d, 'src', 'a.hooks.cpp'), 'a') as f:
        f.write('#include "a.h"\n')
    with open(os.path.join(d, 'src', 'user.h'), 'w') as f:
        f.write('#include "a.h"\n')
    bad += includers(d, 'src/a.h') != ['user.h']
    with open(os.path.join(d, 'src', 'second.cpp'), 'w') as f:
        f.write('#include "a.h"\n')
    bad += includers(d, 'src/a.h') != ['second.cpp', 'user.h']
    os.makedirs(os.path.join(d, 'src', 'app'))
    with open(os.path.join(d, 'src', 'wwe2k14_app.h'), 'w') as f:
        f.write('class Wwe2k14App;\n')
    with open(os.path.join(d, 'src', 'app', 'app_post_setup.cpp'), 'w') as f:
        f.write('void Wwe2k14App::OnPostSetup() {}\n')
    bad += module_text(d, 'src/wwe2k14_app.h') != 'class Wwe2k14App;\n\nvoid Wwe2k14App::OnPostSetup() {}\n'
    print('module_text selftest: %s' % ('PASS' if not bad else 'FAIL (%d)' % bad))
    sys.exit(1 if bad else 0)
