#!/usr/bin/env python3
r"""S111 FEEDLOC: every guest-read helper takes WWE_FEED_LOC_PARAM, so the coverage build's feed recorder can see its reads.

  py -I tools\lint\feed_loc_lint.py [--root DIR] [--selftest] [--list]

Why (R100_B11): the coverage build records which of our read sites a run reaches through WWE_FEED_LOC_PARAM (src\feed_seen.h) on each guest-read
helper. A helper without it (d3d_bind::Ld32, d3d_layer::Ld32, d3d_inline::Ld32 ...) is a blind spot: its reads are never recorded, and a family
that reads only through it shows as "unreached" (the d3d_state family: 2 of 351 sites) when it may run every frame. This lint lists the blind spots.

A guest-read helper (comments blanked, over src\**\*.h *.inc *.cpp) is a function or named lambda that
  - is named Ld8 / Ld16 / Ld32 / Ld64 (the big-endian load helpers), or
  - inside q feed's scope folders (tools\q\qfeed.py FEED_DIRS: src\scene_live, renderer_scene, renderer_adapter, renderer_game,
    renderer_host), is named Ld8..Ld64 / Rd8..Rd64 / LdF / RdF (qfeed.READERS shapes there: a helper without the parameter leaves table
    rows the run can never reach; review FEEDLOC: scene_live\arena_hooks.h Rd32 / RdF held 18 rows), or
  - loads guest memory itself: its body has a load-form `memcpy(&x, ...)` from a guest address (`PhysicalHostOffset(` or `native_fn::Host(`)
    and byte-swaps the value (`byteswap` / `__builtin_bswap`).
Its parameter list must contain WWE_FEED_LOC_PARAM (the macro is empty outside the coverage build, so the off signature is unchanged).
NOT seen (shape only; review FEEDLOC): a reader under another name that loads through `rex::memory::GuestPtr(` or `base + a` (crowd_hooks.h
Be32, own_node_hook.h Rd, scene_skip_nodes.h Rd, bake_skip_hook.h Read32), a byte loop or a volatile deref with no memcpy (draw_origin.h
Ld32 is seen by its name only), the other qfeed.READERS names (ReadWord, Word, u32, ...).
FORWARDERS (S111 FEEDLOC2, tools\lint\feed_loc_forward.py): a helper or named lambda in a feed folder whose body (one statement at most) only calls a
noting helper without WWE_FEED_LOC_ARG and takes no WWE_FEED_LOC_PARAM is a finding: every caller is noted at the forwarder's own line. Files only the
stream build compiles (tools\q\qfeedstream.py) are skipped for it.
Exempt: src\feed_seen.h (the recorder itself) and the lines of tools\lint\feed_loc_allow.txt (`path name`, one blind spot accepted with its reason).
Every run also feeds planted twins (a new helper without the parameter) and requires each to fire.
Exit 0 = pass, 1 = a finding (or a twin that did not fire), 2 = src missing. 0 game runs."""
import argparse
import os
import re
import sys

EXTS = ('.h', '.inc', '.cpp', '.hpp')
NAME_LD = re.compile(r'^Ld(?:8|16|32|64)$')
NAME_FEED = re.compile(r'^(?:Ld|Rd)(?:8|16|32|64|F)$')   # inside FEED_DIRS only
FEED_DIRS = tuple('src/%s/' % d for d in ('scene_live', 'renderer_scene', 'renderer_adapter', 'renderer_game', 'renderer_host'))   # tools\q\qfeed.py FEED_DIRS (its unit tests, *_test.cpp, are out of scope there too)
KEYWORDS = {'if', 'for', 'while', 'switch', 'catch', 'return', 'sizeof', 'decltype', 'alignas', 'static_assert', 'defined'}
# a function / method definition `name(params) [const] [noexcept] {` or a lambda `auto name = [caps](params) [mutable] [-> T] {`
DEF = re.compile(r'(?P<name>\b[A-Za-z_]\w*)\s*\((?P<params>[^;{}()]*(?:\([^()]*\)[^;{}()]*)*)\)\s*(?:const\s*)?(?:noexcept\s*)?(?:->\s*[\w:<>\s&*]+?\s*)?\{')
LAMBDA = re.compile(r'\b(?P<name>[A-Za-z_]\w*)\s*=\s*\[[^\]]*\]\s*\((?P<params>[^;{}()]*(?:\([^()]*\)[^;{}()]*)*)\)\s*(?:mutable\s*)?(?:->\s*[\w:<>\s&*]+?\s*)?\{')
LOAD = re.compile(r'memcpy\s*\(\s*&')
GUEST = re.compile(r'PhysicalHostOffset\s*\(|native_fn::Host\s*\(')
SWAP = re.compile(r'byteswap|__builtin_bswap')


def blank_comments(t):
    def blank(m):
        return re.sub(r'[^\n]', ' ', m.group(0))
    return re.sub(r'//[^\n]*|/\*.*?\*/', blank, t, flags=re.S)


def body_of(t, open_i):
    """Text of the brace block whose `{` is at open_i (string and char literals skipped)."""
    depth, i, n = 0, open_i, len(t)
    while i < n:
        c = t[i]
        if c in '"\'':
            j = i + 1
            while j < n and t[j] != c:
                j += 2 if t[j] == '\\' else 1
            i = j
        elif c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0:
                return t[open_i:i + 1]
        i += 1
    return t[open_i:]


def helpers(text, feed=False):
    """[(name, line, has_param)] of every guest-read helper in one file's text (feed: the file is in FEED_DIRS)."""
    t = blank_comments(text)
    out, seen = [], set()
    for rx in (DEF, LAMBDA):
        for m in rx.finditer(t):
            name = m.group('name')
            if name in KEYWORDS or m.start() in seen:
                continue
            body = body_of(t, m.end() - 1)
            reads = NAME_LD.match(name) or (feed and NAME_FEED.match(name)) or (LOAD.search(body) and GUEST.search(body) and SWAP.search(body))
            if not reads:
                continue
            seen.add(m.start())
            out.append((name, t.count('\n', 0, m.start()) + 1, 'WWE_FEED_LOC_PARAM' in m.group('params')))
    return out


def load_allow(root):
    p = os.path.join(root, 'tools', 'lint', 'feed_loc_allow.txt')
    ok = set()
    if os.path.isfile(p):
        for ln in open(p, encoding='utf-8'):
            ln = ln.split('#')[0].split()
            if len(ln) >= 2:
                ok.add((ln[0], ln[1]))
    return ok


def judge(files, allow=(), skip=()):
    """[finding] for {path: text}; skip = paths the coverage build does not compile (the forwarder rule leaves them out)."""
    bad = forward().find(files, sys.modules[__name__], skip, allow)
    for path in sorted(files):
        if path.endswith('feed_seen.h'):
            continue
        for name, line, has in helpers(files[path], path.startswith(FEED_DIRS) and not path.endswith('_test.cpp')):
            if not has and (path, name) not in allow:
                bad.append('%s:%d: guest-read helper %s takes no WWE_FEED_LOC_PARAM (the coverage recorder cannot see its reads)' % (path, line, name))
    return bad


def forward():
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import feed_loc_forward
    return feed_loc_forward


def stream_only(root):
    """src files only the stream build compiles (tools\\q\\qfeedstream.py)"""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'q'))
    import qfeedstream
    return qfeedstream.stream_only_files(root)


def load(root):
    files = {}
    for d, _, fs in os.walk(os.path.join(root, 'src')):
        for f in fs:
            if f.endswith(EXTS):
                p = os.path.join(d, f)
                with open(p, encoding='utf-8', errors='replace') as fh:
                    files[os.path.relpath(p, root).replace('\\', '/')] = fh.read()
    return files


PLANTS = [
    ('a new Ld32 without the parameter', 'inline uint32_t Ld32(const uint8_t* base, uint32_t a) { return base[a]; }\n', 1),
    ('a new Ld64 / Ld16 pair without it', 'inline uint64_t Ld64(const uint8_t* b, uint32_t a) { return 0; }\ninline uint32_t Ld16(const uint8_t* b, uint32_t a) { return 0; }\n', 2),
    ('a helper that loads and swaps under another name', 'inline uint32_t Fetch(const uint8_t* base, uint32_t a) {\n  uint32_t be;\n  std::memcpy(&be, base + a + ::rex::memory::detail::PhysicalHostOffset(a), 4);\n  return std::byteswap(be);\n}\n', 1),
    ('a named lambda that loads and swaps', 'auto rd = [&](uint32_t a) {\n  uint32_t v;\n  std::memcpy(&v, native_fn::Host(a), 4);\n  return __builtin_bswap32(v);\n};\n', 1),
    ('a helper with the parameter', 'inline uint32_t Ld32(const uint8_t* base, uint32_t a WWE_FEED_LOC_PARAM) { WWE_FEED_NOTE(a, 4); return 0; }\n', 0),
    ('a store is not a read', 'inline void St32(uint8_t* base, uint32_t a, uint32_t v) {\n  const uint32_t be = std::byteswap(v);\n  std::memcpy(base + a + ::rex::memory::detail::PhysicalHostOffset(a), &be, 4);\n}\n', 0),
    ('a commented helper is not one', '// inline uint32_t Ld32(const uint8_t* base, uint32_t a) { return 0; }\n', 0),
    ('a call is not a definition', 'uint32_t v = Ld32(base, a);\n', 0),
    ('a feed-folder Rd32 / RdF pair without it (review FEEDLOC: arena_hooks.h)', 'inline uint32_t Rd32(const uint8_t* base, uint32_t a) {\n  uint32_t v;\n  std::memcpy(&v, base + a, 4);\n  return std::byteswap(v);\n}\ninline float RdF(const uint8_t* base, uint32_t a) { return std::bit_cast<float>(Rd32(base, a)); }\n', 2, 'src/scene_live/plant.h'),
    ('an Rd32 outside the feed folders is not one (asset file readers)', 'inline uint32_t Rd32(const uint8_t* p, uint32_t a) { return p[a]; }\n', 0, 'src/assets/plant.h'),
    ('a feed-folder unit test is not in scope (qfeed skips *_test.cpp)', 'static uint32_t Rd32(const uint8_t* p, uint32_t a) { return p[a]; }\n', 0, 'src/renderer_adapter/plant_test.cpp'),
]


def selftest():
    out = []
    for what, text, want, *where in PLANTS:
        got = len(judge({(where[0] if where else 'src/plant.h'): text}))
        if got != want:
            out.append('twin "%s": %d finding(s), expected %d' % (what, got, want))
    return out + forward().selftest(sys.modules[__name__])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    ap.add_argument('--selftest', action='store_true', help='only the planted twins')
    ap.add_argument('--list', action='store_true', help='print every guest-read helper found, with its state')
    a = ap.parse_args()
    if not os.path.isdir(os.path.join(a.root, 'src')):
        print('feed_loc_lint: no src folder under %s' % a.root)
        return 2
    files = load(a.root)
    if a.list:
        for p in sorted(files):
            for name, line, has in helpers(files[p], p.startswith(FEED_DIRS) and not p.endswith('_test.cpp')):
                print('%s %s:%d %s' % ('ok  ' if has else 'MISS', p, line, name))
        return 0
    bad = [] if a.selftest else judge(files, load_allow(a.root), stream_only(a.root))
    bad += selftest()
    if bad:
        print('feed_loc_lint: FAIL')
        for b in bad:
            print('  ' + b)
        return 1
    n = sum(len(helpers(t, p.startswith(FEED_DIRS) and not p.endswith('_test.cpp'))) for p, t in files.items())
    print('feed_loc_lint: PASS (%d files, %d guest-read helpers, every one takes WWE_FEED_LOC_PARAM, no forwarder; %d planted twins fire)' % (len(files), n, len(PLANTS) + len(forward().PLANTS)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
