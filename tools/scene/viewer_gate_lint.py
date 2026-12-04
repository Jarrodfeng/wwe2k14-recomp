#!/usr/bin/env python3
"""S112 CLOTHMISS viewer-gate lint: py -I tools\\scene\\viewer_gate_lint.py [--root DIR] [--selftest]
Every frame the game builds is a viewer-space frame (record_frame.cpp BuildFrame sets `out.viewer_space = true` for a Live record too). So a test that SKIPS work on
viewer_space, or runs it only when the frame is not viewer space, switches that work off on every game frame. That happened twice:
  - v0.5.1 cloth: front_end.cpp FrontEnd::Record keyed a cloth chunk only when `!frame.viewer_space` (all four [scene][cloth] outcomes stayed 0; TASSELS2 review);
  - S103 particles: LiveParticles returned on `ctx.frame->viewer_space` (none drawn; tools\\scene\\frame_rig.py notes it).
The one legitimate use is the MIRROR (y negated): `frame.viewer_space ? -1 : 1`, `viewer_space && !fault` and the like. This lint fails on:
  1. a negated viewer_space read: `!frame.viewer_space`, `!ctx.frame->viewer_space`, `!viewer_space`, `!(f.viewer_space`;
  2. a one-line skip on it: `if (... viewer_space) return / continue / break`.
Comments are ignored. A line that really means it carries the marker `viewer-gate-ok: <why>` (a marker without a reason is no exemption). --selftest runs the planted twins (the two real
gates must be flagged, the mirror forms in the tree must not) before the scan. Exit 1 on any finding or a failed twin."""
import os
import re
import sys

NEGATED = re.compile(r'!\s*\(?\s*(?:[A-Za-z_]\w*\s*(?:\.|->)\s*)*viewer_space\b')
SKIP = re.compile(r'\bif\s*\(\s*(?:[A-Za-z_]\w*\s*(?:\.|->)\s*)*viewer_space\s*\)\s*(?:\{[^{}]*?|[^;{}]*?)\b(?:return|continue|break)\b')
FLAG_ONLY = re.compile(r'\bfaults_?\s*\.\s*viewer_space\b')   # the arena's replace-fault switch (arena_ours_core.h), not a frame's space
MARK = re.compile(r'viewer-gate-ok:\s*\S.{15,}')   # the exemption carries its reason (16+ characters after the colon)


def finding(line):
    """the reason a source line is a viewer-space gate, or None"""
    if MARK.search(line):
        return None
    code = line.split('//')[0]
    if 'viewer_space' not in code:
        return None
    code = FLAG_ONLY.sub('faults_flag', code)
    if NEGATED.search(code):
        return 'a negated viewer_space test (no game frame passes it)'
    if SKIP.search(code):
        return 'a skip on viewer_space (every game frame takes it)'
    return None


TWINS_BAD = [
    'if (me.cloth && !frame.viewer_space && rdr_scene::ClothPieceKey(me.src_key)) {',   # v0.5.1's cloth gate (front_end.cpp FrontEnd::Record)
    'if (const uint32_t ckey = (me.cloth && !frame.viewer_space) ? rdr_scene::ClothChunkKey(me.src_key, false, frame.cloth_rows, obj_no) : 0u) {',
    '  if (ctx.frame->viewer_space) { ++stats_.viewer_space_skipped; return; }  // S103 particles',
    'if (!(frame.viewer_space)) Draw();',
    'if (!frame.viewer_space) Draw();  // viewer-gate-ok',   # an exemption with no reason
    'if (!frame.viewer_space) Draw();  // viewer-gate-ok: ok',   # nor a token one
]
TWINS_OK = [
    'const float mir = (frame.viewer_space && !debug_posed) ? -1.f : 1.f;',
    'const bool mirror = ctx.frame->viewer_space && !faults_.no_mirror;',
    'if (frame.viewer_space && !plant_noflip)',
    'else if (f == "viewer_space") o.faults.viewer_space = true;',
    'cc.mirror = frame.viewer_space ? -1.f : 1.f;',
    '// a comment about !frame.viewer_space is not code',
    'if (!faults_.viewer_space) Keep();',
    'if (!frame.viewer_space) DrawViewerOnly();  // viewer-gate-ok: the viewer tool\'s own records are the only frames with viewer_space false',
]


def selftest():
    bad = ['twin not flagged: ' + t for t in TWINS_BAD if not finding(t)] + ['mirror form flagged: ' + t for t in TWINS_OK if finding(t)]
    for b in bad:
        print('FAIL ' + b)
    return not bad


def main():
    root = sys.argv[sys.argv.index('--root') + 1] if '--root' in sys.argv else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
    ok = selftest()
    if '--selftest' in sys.argv:
        print('PASS  viewer_gate_lint selftest: %d planted gates flagged, %d mirror forms clean' % (len(TWINS_BAD), len(TWINS_OK)) if ok else 'FAIL  viewer_gate_lint selftest')
        return 0 if ok else 1
    bad = []
    for dp, _, fs in os.walk(os.path.join(root, 'src')):
        for f in fs:
            if not f.endswith(('.cpp', '.h', '.inc')):
                continue
            p = os.path.join(dp, f)
            with open(p, encoding='utf-8', errors='replace') as fh:
                for i, ln in enumerate(fh, 1):
                    why = finding(ln)
                    if why:
                        bad.append('%s:%d %s: %s' % (os.path.relpath(p, root), i, why, ln.strip()[:120]))
    for b in bad:
        print('FAIL ' + b)
    if ok and not bad:
        print('PASS  viewer_gate_lint: no viewer-space gate on a draw path (planted twins caught)')
    else:
        print('FAIL  viewer_gate_lint: %d finding(s)%s' % (len(bad), '' if ok else ', planted twins failed'))
    return 0 if ok and not bad else 1


if __name__ == '__main__':
    sys.exit(main())
