#!/usr/bin/env python3
r"""S112 OWNPIPES review: our scene draws declare the pipelines they record with (rdr::Renderer::PreparePipeline, docs\research\s112\OWNPIPES.md).

    py -I tools\renderer\own_pipes_lint.py [--root ROOT] [--list] [--selftest]

A draw of ours whose pipeline is only in a captured list (the player's pipelines.bin, the shipped seed) is built on demand, mid-scene, the
first session after its state, pass or program changes (run 7444: three of them in an entrance). The structure that prevents it: the draw
takes its DrawState from ONE function (FrontEnd::FlashState, LiveMapsHook::CircleState, LiquidPassState) and a PreparePipeline call
declares that same function. This lint reads every FrameBuilder State call in src\renderer_scene and sorts it:
  declared   the argument is a call of a state function some PreparePipeline call in src\renderer_scene also names, or a local assigned
             from such a call in the same function (`const rdr::DrawState state = FlashState(...)`; `fb.State(state)`)
  allowed    the site's (file, function) is in ALLOW below, with the reason it is not declared yet (the OWNPIPES MARGIN: each a small lane)
FAIL: a site neither declared nor allowed (a new draw of ours that only the seed covers: declare it, or add it to ALLOW with its reason);
an ALLOW entry that matches no undeclared site (stale: the module was converted, delete the entry); a state function PreparePipeline
declares that no State call records with (the declaration builds a pipeline nobody asks for, and the draw's own stays on demand).
Text only (comments stripped; the enclosing function is the nearest column-0 definition line above the call). 0 game runs."""
import argparse
import os
import re
import shutil
import sys
import tempfile

SCOPE = 'src/renderer_scene'
EXTS = ('.cpp', '.h', '.inc')

# (file, enclosing function) -> why its State call is not declared yet. Shrinks as modules convert (OWNPIPES MARGIN); never grows without a reason.
ALLOW = {
    ('src/renderer_scene/crowd_cards.cpp', 'CardsDrawer::Draw'): 'game materials: the program is the front-end\'s program hook (in.program) over the material\'s pixel shader (file data)',
    ('src/renderer_scene/crowd_ours.cpp', 'CrowdOurs::InjectBody'): 'game materials: the program is the front-end\'s program hook (in.program) over the material\'s pixel shader (file data)',
    ('src/renderer_scene/front_end.cpp', 'FrontEnd::Record'): 'game materials: the state comes from the file data and the binder (a state space, not ours to declare)',
    ('src/renderer_scene/front_end.cpp', 'FrontEnd::DrawInstanced'): 'game materials: the crowd instancing program is FrontEnd::ProgramFor of the model\'s material (file data)',
    ('src/renderer_scene/live_map_chain.cpp', 'ChainQuad'): 'MARGIN: the rim chain quads (seed / player list only)',
    ('src/renderer_scene/live_map_plane.cpp', 'LiveMapsHook::RecordPlane'): 'MARGIN: the plane mask, downscale and blurs (seed / player list only)',
    ('src/renderer_scene/live_map_prelight.cpp', 'LiveMapsHook::RecordPreLight'): 'MARGIN: the light-cube bake strip (seed / player list only)',
    ('src/renderer_scene/live_map_props.cpp', 'LiveMapsHook::DrawPropCasters'): 'MARGIN: the props map casters (seed / player list only)',
    ('src/renderer_scene/live_map_rim.cpp', 'LiveMapsHook::RecordRim'): 'MARGIN: the rim map (seed / player list only)',
    ('src/renderer_scene/live_map_rope.cpp', 'LiveMapsHook::DrawRopeProxies'): 'MARGIN: the rope proxies (seed / player list only)',
    ('src/renderer_scene/live_map_shadow.cpp', 'LiveMapsHook::RecordShadow'): 'MARGIN: the shadow map casters (seed / player list only)',
    ('src/renderer_scene/live_particles.cpp', 'LiveParticles::Draw'): 'MARGIN: the particles (seed / player list only)',
    ('src/renderer_scene/pass2d.cpp', 'Pass2d::Draw'): 'MARGIN: the 2D pass (seed / player list only)',
    ('src/renderer_scene/post_pass.cpp', 'PostPass::Record'): 'MARGIN: the post chain (seed / player list only)',
    ('src/renderer_scene/quads2d_draw.cpp', 'Append'): 'MARGIN: the in-scene 2D rows (seed / player list only)',
}

CALL = re.compile(r'(?:\.|->)\s*State\s*\(')
PREPARE = re.compile(r'\bPreparePipeline\s*\(')
STATE_FN = re.compile(r'\b(\w+State)\s*\(')
NOT_FN = re.compile(r'^(?:namespace|struct|class|enum|union|template|using|static_assert|extern|typedef|#|//|\}|\{)')


def strip_comments(text):
    """The text with // and /* */ comments blanked (newlines kept), string and char literals kept."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c in '"\'':
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith('//', i):
            j = text.find('\n', i)
            i = n if j < 0 else j
        elif text.startswith('/*', i):
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', text[i:j]))
            i = j
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def paren_arg(text, open_at):
    """The text between the paren at open_at and its match (or to the end)."""
    depth = 0
    for k in range(open_at, len(text)):
        if text[k] == '(':
            depth += 1
        elif text[k] == ')':
            depth -= 1
            if depth == 0:
                return text[open_at + 1:k]
    return text[open_at + 1:]


def enclosing(lines, idx):
    """(header line index, function name) of the nearest column-0 definition line at or above idx."""
    for k in range(idx, -1, -1):
        ln = lines[k]
        if not ln or ln[0] in ' \t' or NOT_FN.match(ln) or '(' not in ln:
            continue
        m = re.findall(r'([\w:~]+)\s*\(', ln)
        if m:
            return k, m[0] if not re.match(r'^(?:const|static|inline|virtual|explicit)$', m[0]) else m[-1]
    return 0, '?'


def scan(root):
    files = {}
    base = os.path.join(root, SCOPE)
    for dp, _, fns in os.walk(base):
        for fn in sorted(fns):
            if fn.endswith(EXTS):
                p = os.path.join(dp, fn)
                rel = os.path.relpath(p, root).replace('\\', '/')
                with open(p, encoding='utf-8', errors='replace') as f:
                    files[rel] = strip_comments(f.read())
    declared = {}   # name -> [file:line of the PreparePipeline call]
    for rel, text in files.items():
        for m in PREPARE.finditer(text):
            line = text.count('\n', 0, m.start()) + 1
            for name in STATE_FN.findall(paren_arg(text, m.end() - 1)):
                declared.setdefault(name, []).append('%s:%d' % (rel, line))
    sites = []   # (file, line, function, declared name or None, argument)
    for rel, text in files.items():
        lines = text.split('\n')
        for m in CALL.finditer(text):
            idx = text.count('\n', 0, m.start())
            hdr, fn = enclosing(lines, idx)
            arg = paren_arg(text, m.end() - 1).strip()
            got = None
            direct = STATE_FN.match(arg)
            if direct and direct.group(1) in declared:
                got = direct.group(1)
            elif re.fullmatch(r'\w+', arg):
                body = '\n'.join(lines[hdr:idx + 1])
                for name in declared:
                    if re.search(r'\b%s\s*=\s*%s\s*\(' % (re.escape(arg), re.escape(name)), body):
                        got = name
                        break
            sites.append((rel, idx + 1, fn, got, arg))
    return declared, sites


def judge(root, allow):
    declared, sites = scan(root)
    problems, used = [], set()
    allowed_hit = set()
    for rel, line, fn, got, arg in sites:
        if got:
            used.add(got)
        elif (rel, fn) in allow:
            allowed_hit.add((rel, fn))
        else:
            problems.append('%s:%d in %s: fb.State(%s) is not declared: take the state from a XState() function and declare it with rdr::Renderer::PreparePipeline '
                            '(docs\\research\\s112\\OWNPIPES.md), or add (file, function) to ALLOW in tools\\renderer\\own_pipes_lint.py with the reason' % (rel, line, fn, arg[:60]))
    for key in sorted(set(allow) - allowed_hit):
        problems.append('stale ALLOW entry %s %s: no undeclared State call there any more (delete the entry)' % key)
    for name in sorted(set(declared) - used):
        problems.append('%s is declared (%s) but no State call records with it: the declared pipeline is never asked for' % (name, ', '.join(declared[name])))
    return declared, sites, problems


def put(root, rel, text):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w', encoding='utf-8') as f:
        f.write(text)


PREP = 'void A::Prepare() {\n  renderer_.PreparePipeline(FooState(), t);\n}\n'
GOOD = 'rdr::DrawState A::FooState() const {\n  rdr::DrawState s{};\n  return s;\n}\n\nbool A::Draw(rdr::FrameBuilder& fb) {\n  const rdr::DrawState state = FooState();\n  op.state = fb.State(state);\n  return true;\n}\n'


def selftest(real_root):
    fails = []

    def case(name, files, allow, want_ok, want_text=None):
        tmp = tempfile.mkdtemp(prefix='own_pipes_')
        try:
            for rel, text in files.items():
                put(tmp, rel, text)
            _, _, probs = judge(tmp, allow)
            good = (not probs) == want_ok and (want_text is None or any(want_text in p for p in probs))
            print(('ok    ' if good else 'FAIL  ') + name + ('' if good else ': ' + '; '.join(probs or ['no problem'])))
            if not good:
                fails.append(name)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    d = SCOPE + '/'
    case('declared through a local', {d + 'a.cpp': PREP + GOOD}, {}, True)
    case('declared directly', {d + 'a.cpp': PREP + 'bool A::Draw(F& fb) {\n  const uint32_t id = fb.State(FooState());\n  return true;\n}\n'}, {}, True)
    case('twin: the draw builds its own state (the declared one is never asked for)',
         {d + 'a.cpp': PREP + 'bool A::Draw(F& fb) {\n  rdr::DrawState st{};\n  op.state = fb.State(st);\n  return true;\n}\n'}, {}, False, 'is not declared')
    case('twin: a declared function no draw records with', {d + 'a.cpp': PREP + 'bool A::Draw(F& fb) {\n  rdr::DrawState st{};\n  op.state = fb.State(st);\n  return true;\n}\n'},
         {(d + 'a.cpp', 'A::Draw'): 'test'}, False, 'no State call records with it')
    case('twin: the local is assigned in ANOTHER function', {d + 'a.cpp': PREP + 'void A::Other() {\n  st = FooState();\n}\n\nbool A::Draw(F& fb) {\n  op.state = fb.State(st);\n  return true;\n}\n'},
         {}, False, 'is not declared')
    case('allowed site', {d + 'a.cpp': 'bool A::Draw(F& fb) {\n  op.state = fb.State(st);\n  return true;\n}\n'}, {(d + 'a.cpp', 'A::Draw'): 'test'}, True)
    case('twin: stale ALLOW entry', {d + 'a.cpp': PREP + GOOD}, {(d + 'a.cpp', 'A::Draw'): 'test'}, False, 'stale ALLOW')
    case('twin: a commented-out declaration does not count', {d + 'a.cpp': '// renderer_.PreparePipeline(FooState(), t);\n' + GOOD}, {}, False, 'is not declared')
    _, sites, probs = judge(real_root, ALLOW)
    good = not probs and any(s[3] for s in sites)
    print(('ok    ' if good else 'FAIL  ') + 'this tree: %d State calls, %d declared, no problem' % (len(sites), sum(1 for s in sites if s[3])) + ('' if good else ': ' + '; '.join(probs)))
    if not good:
        fails.append('this tree')
    print('own_pipes_lint selftest: %s' % ('every case passed' if not fails else '%d FAILED: %s' % (len(fails), ', '.join(fails))))
    return 1 if fails else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')))
    ap.add_argument('--list', action='store_true', help='print every State call with its verdict')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args()
    if not os.path.isdir(os.path.join(a.root, SCOPE)):
        print('could not run: %s has no %s' % (a.root, SCOPE))
        return 2
    if a.selftest:
        return selftest(a.root)
    declared, sites, problems = judge(a.root, ALLOW)
    if a.list:
        for rel, line, fn, got, arg in sites:
            print('%-9s %s:%d %s  fb.State(%s)' % ('declared' if got else 'ALLOW' if (rel, fn) in ALLOW else 'NEW', rel, line, fn, arg[:50]))
    for p in problems:
        print('FAIL ' + p)
    print('own_pipes_lint: %d State calls in %s, %d declared (%s), %d allowed; %s' % (
        len(sites), SCOPE, sum(1 for s in sites if s[3]), ', '.join(sorted(declared)) or 'none', sum(1 for s in sites if not s[3] and (s[0], s[2]) in ALLOW),
        'every check passed' if not problems else '%d problem(s)' % len(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
