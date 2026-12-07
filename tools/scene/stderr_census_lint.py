#!/usr/bin/env python3
r"""Diagnostic-print lint (S103 CAWH; S115 DIAGLOG widened it to all of src\): a diagnostic line of ours goes through the ONE diagnostic sink, wwe2k14::diag
(src\diag_log.h; rdr::Log in src\renderer\problem.h is its renderer name), never straight to stderr / stdout. The game sets the sink once (SceneHost::Start: the
rex run log that run_list keeps); stderr and stdout never reach that log (CAWG row 10, CAWB, the namer's miss diagnostic in particle_glue.h, S112 FRONTROW's
[L2] lines: runs that said nothing). A tool that sets no sink still prints to stderr through it.
  py -I tools\scene\stderr_census_lint.py [--root DIR] [--selftest]
Scope: every src\**\*.h / .cpp / .cc / .inc. Not linted: the tools' own folders and test mains (TOOL_DIRS, TEST_NAME: their stderr / stdout IS their log),
except a tool-folder file that a linted file includes (renderer/player/png.h is included by the game: its prints are the game's).
A print = `fprintf(stderr` / `vfprintf(stderr` / `fputs(.., stderr)` / `fputc(.., stderr)` / `std::cerr` / `printf(` / `puts(` / `std::cout`, counted per line
(// comments stripped). The allow-list is per file with a CAP (the number of such lines today) and a reason: a NEW line in any file (or any line in a file
not listed) fails. Lowering a cap is always fine; raising one needs a reason.
--selftest: the lint must FIRE on the old particle_glue.h line (the real past bug), on a stderr line put back into a game file this lane moved, on a printf in
a game file, on one line more than an allow-listed file's cap, on a synthetic std::cerr file; and must stay quiet on the fixed lines and on a print in a tool
folder. Exit 0 = pass, 1 = fail."""
import argparse
import os
import posixpath
import re
import sys

PAT = re.compile(r'\bv?fprintf\s*\(\s*stderr\b|\bstd::cerr\b|\bfput[sc]\s*\([^;]*,\s*stderr\s*\)'
                 r'|(?<![\w:.>])(?:std::)?(?:printf|puts)\s*\(|\bstd::cout\b')
QUICK = re.compile(r'stderr|printf|puts|std::c(?:out|err)')   # (a file with none of these is skipped whole: the generated SPIR-V units are tens of MB)
EXT = ('.h', '.cpp', '.cc', '.inc')
# Tools: their own mains and folders print to their own stderr / stdout, which is their log (fview, the asset viewer / importer preview, rplay, post_proof).
TOOL_DIRS = ('src/fview/', 'src/assets/view/', 'src/renderer/player/', 'src/post_proof/')
TEST_NAME = re.compile(r'(?:_test|_tests|_selftest)\.(?:h|cpp|cc)$')
STREAM_BINDER = "the replay binder's D3_DEBUG dumps (rplay / fview / tools\\d3 units; the game compiled it only in the stream build, S115 STREAMDEL)"
REPLAY_REPORT = "the replayer's stdout report (rplay / fview switches: plan_memo / copy-alias / turns / jitter / wide lists)"
# file -> (cap, reason)
ALLOW = {
    'src/diag_log.h': (2, 'THE diagnostic sink: its stderr fallback when no sink is set (tools, rigs, units)'),
    'src/renderer_scene/record_io.h': (1, 'CPU1 lights-key guard: RDR_SWAP_PLANTS test builds only, abort() follows at once (a log line would never flush)'),
    'src/renderer_scene/promotion_rig.h': (2, 'the replay rig only (rplay)'),
    'src/renderer/present_fetch_plants.h': (1, 'the fview / rplay display-curve plant only'),
    'src/renderer_adapter/d3_binder.h': (17, STREAM_BINDER),
    'src/renderer_adapter/binder/d3_frames.inc': (3, STREAM_BINDER),
    'src/renderer_adapter/binder_ring_d3.inc': (1, STREAM_BINDER),
    'src/renderer_adapter/copy_alias.h': (7, REPLAY_REPORT),
    'src/renderer_adapter/frame_shape.h': (1, REPLAY_REPORT),
    'src/renderer_adapter/jitter_replay.h': (3, REPLAY_REPORT),
    'src/renderer_adapter/map_turns.h': (3, REPLAY_REPORT),
    'src/renderer_adapter/plan_memo.h': (8, REPLAY_REPORT),
    'src/renderer_adapter/wide_replay.h': (2, REPLAY_REPORT),
}


def strip_comments(t):
    return re.sub(r'//[^\n]*', '', t)


def linted(p):
    return p.endswith(EXT) and (p.startswith('src/') or p.startswith('synthetic/')) and not p.startswith(TOOL_DIRS) and not TEST_NAME.search(p)


INC = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', re.M)
_INC = {}


def includes(p, t):
    """the quoted includes of one file, resolved against its own folder, then src\\ (cached by the text object, as count)"""
    hit = _INC.get(p)
    if hit is not None and hit[0] is t:
        return hit[1]
    out = []
    if '#include' in t or '# include' in t:
        d = posixpath.dirname(p)
        for inc in INC.findall(t):
            out.append((posixpath.normpath(posixpath.join(d, inc)), posixpath.normpath(posixpath.join('src', inc))))
    _INC[p] = (t, out)
    return out


def tool_headers_reached(files):
    """S115 DIAGLOG review: the TOOL_DIRS files a linted file includes, directly or through one another (wwe2k14_app.h and live_scene_draw.cpp
    include renderer/player/png.h, assets/lighting_edit.h includes view/json_lite.h, the phone launcher assets/view/video_player.h): a print in
    one of them is printed by the game / launcher too, so it is linted like the file that includes it."""
    seen, todo = set(), [p for p in files if linted(p)]
    while todo:
        p = todo.pop()
        for local, rooted in includes(p, files[p]):
            q = local if local in files else rooted if rooted in files else None
            if q and q not in seen and q.startswith(TOOL_DIRS) and q.endswith(EXT) and not TEST_NAME.search(q):
                seen.add(q)
                todo.append(q)
    return seen


_SEEN = {}


def count(p, t):
    """the print lines of one file (cached by the text object: the selftest's twins copy the tree's dict and re-lint it)"""
    hit = _SEEN.get(p)
    if hit is not None and hit[0] is t:
        return hit[1]
    n = 0
    if QUICK.search(t):
        n = sum(1 for line in strip_comments(t).split('\n') if PAT.search(line))
    _SEEN[p] = (t, n)
    return n


def lint(files):
    """files: {relative path with /: text} -> [problems]"""
    bad = []
    reached = tool_headers_reached(files)
    for p, t in sorted(files.items()):
        if not (linted(p) or p in reached):
            continue
        n = count(p, t)
        cap = ALLOW.get(p, (0, ''))[0]
        if n > cap:
            bad.append('%s: %d line(s) print to stderr / stdout (allowed %d): use wwe2k14::diag::Print / Line (src\\diag_log.h) or rdr::Log, '
                       'which reach the game\'s run log (stderr / stdout never do)' % (p, n, cap))
    return bad


def read_tree(root):
    out = {}
    for dp, _, fn in os.walk(os.path.join(root, 'src')):
        for f in fn:
            if f.endswith(EXT):
                full = os.path.join(dp, f)
                with open(full, encoding='utf-8', errors='replace') as fh:
                    out[os.path.relpath(full, root).replace('\\', '/')] = fh.read()
    return out


OLD_LINE = '    if (wwe2k14::IsDevBuild()) for (const std::string& l : inner_->namer.TakeDiag()) std::fprintf(stderr, "%s\\n", l.c_str());   // S103 PF: the first 8 misses, dev builds only\n'
NEW_LINE = '    if (wwe2k14::IsDevBuild()) for (const std::string& l : inner_->namer.TakeDiag()) rdr::Log("%s", l.c_str());\n'
# S115 DIAGLOG's own moved line, before and after (shader_reload.cpp, a game unit)
OLD_RELOAD = '      std::fprintf(stderr, "[reload] FAILED %s\\n", e.c_str());\n'
NEW_RELOAD = '      wwe2k14::diag::Print("[reload] FAILED %s", e.c_str());\n'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args()
    files = read_tree(os.path.abspath(a.root))
    bad = lint(files)
    for b in bad:
        print('FAIL ' + b)
    print('%s the tree: %d problem(s) in %d files read (%d linted)' % ('ok  ' if not bad else 'FAIL', len(bad), len(files), sum(1 for p in files if linted(p))))
    rc = 1 if bad else 0
    if a.selftest:
        def need(ok, what):
            nonlocal rc
            print(('ok   ' if ok else 'FAIL ') + what)
            rc |= 0 if ok else 1
        need(bool(PAT.search(OLD_LINE)) and not PAT.search(NEW_LINE), 'the pattern matches the old particle_glue.h line (the real past bug) and not the rdr::Log one')
        need(bool(PAT.search(OLD_RELOAD)) and not PAT.search(NEW_RELOAD), 'the pattern matches the old [reload] line and not its diag::Print form')
        need(not PAT.search('  char b[64]; std::snprintf(b, sizeof b, "%d", n); std::fprintf(f, "%s", b);\n'), 'snprintf / fprintf to a file are not prints')
        pg = 'src/scene_live/particle_glue.h'
        tw = dict(files)
        tw[pg] = OLD_LINE
        need(any(b.startswith(pg) for b in lint(tw)), 'the lint FIRES on particle_glue.h with the old stderr line put back')
        tw[pg] = NEW_LINE
        need(not [b for b in lint(tw) if b.startswith(pg)], 'and is quiet on the fixed line')
        sr = 'src/renderer_scene/shader_reload.cpp'
        tw = dict(files)
        tw[sr] = files.get(sr, '') + '\nvoid Twin() {\n' + OLD_RELOAD + '}\n'
        need(any(b.startswith(sr) for b in lint(tw)), 'the lint FIRES on shader_reload.cpp with one [reload] line put back on stderr (the twin of this lane\'s move)')
        tw[sr] = files.get(sr, '') + '\nvoid Twin2() { std::printf("census %d\\n", 1); }\n'
        need(any(b.startswith(sr) for b in lint(tw)), 'the lint FIRES on a printf in a game unit')
        tw = dict(files)
        tw['synthetic/new.cpp'] = 'void F() { std::cerr << "census"; }\n'
        need(any(b.startswith('synthetic/new.cpp') for b in lint(tw)), 'the lint fires on a new std::cerr file (twin)')
        tw2 = dict(files)
        tw2['src/renderer_scene/record_io.h'] = files.get('src/renderer_scene/record_io.h', '') + '\nvoid G() { std::fprintf(stderr, "x\\n"); }\n'
        need(any(b.startswith('src/renderer_scene/record_io.h') for b in lint(tw2)), 'the lint fires on one MORE line in an allow-listed file (the cap)')
        tw3 = dict(files)
        tw3['src/fview/twin_tool.cpp'] = 'int main() { std::fprintf(stderr, "usage\\n"); return 2; }\n'
        tw3['src/renderer/twin_selftest.cpp'] = 'int main() { std::printf("PASS\\n"); }\n'
        need(not [b for b in lint(tw3) if 'twin_' in b], 'and stays quiet on a tool folder\'s print and a test main\'s print')
        png = 'src/renderer/player/png.h'   # S115 DIAGLOG review: a tool-folder header the game includes (wwe2k14_app.h, live_scene_draw.cpp) is the game's code
        tw4 = dict(files)
        tw4[png] = files.get(png, '') + '\nvoid TwinPng() { std::printf("x\\n"); }\n'
        need(png in files and any(b.startswith(png) for b in lint(tw4)), 'the lint FIRES on a print in a tool-folder header that a game unit includes (renderer/player/png.h)')
    return rc


if __name__ == '__main__':
    sys.exit(main())
