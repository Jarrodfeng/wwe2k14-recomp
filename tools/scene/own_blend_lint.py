#!/usr/bin/env python3
"""S103 P7 tween lint (review of lane TW, F1 / F3 / F8): the rules of the host's own blend tags, read from the tree (nothing is run).

  py -I tools\\scene\\own_blend_lint.py [--root DIR]      scan (exit 1 on a violation)
  py -I tools\\scene\\own_blend_lint.py --selftest        the planted twins: each bad snippet MUST be flagged

Rules:
  1. SetBlendTags( is called only under src\\renderer_host\\ (the stream build never switches tags on; the definition in src\\renderer\\frame_builder.h is the one other place).
  2. every fb.Draw / builder.Draw / b.Draw site of src\\renderer_scene\\ is either tagged or on tools\\scene\\own_blend_sites.txt as `untagged` with a reason; a file's site count must match.
  3. an own blend key never takes a raw Object::id (a byte offset into the record's string blob: not stable between ticks) or another per-record table index: the 14 lines before every
     TagOwnBlend( call in src\\ must not read `.id` / `.params_first` / `.bones_first` / `.light_set` / `.mesh_first` of a record object (use the id's TEXT: OwnNameHash(names->Str(id))).
  (S115 STREAMDEL: rule 4, "a cvar an OFF-only unit reads by name is defined in the OFF build", left with the stream build and its source / header lists.)
"""
import argparse
import os
import re
import sys

SKIP_DIRS = {'out', 'generated', 'thirdparty', 'game_data', '.git'}


def read(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        return f.read()


def src_files(root, sub, exts=('.cpp', '.h', '.inc')):
    base = os.path.join(root, sub)
    for d, dirs, files in os.walk(base):
        dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
        for n in files:
            if n.endswith(exts):
                yield os.path.join(d, n)


def rel(root, p):
    return os.path.relpath(p, root).replace('\\', '/')


def strip_comments(text):
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


def check_set_blend_tags(texts):
    bad = []
    for path, text in texts:
        if path.startswith('src/renderer_host/') or path == 'src/renderer/frame_builder.h':
            continue
        if re.search(r'\bSetBlendTags\s*\(', strip_comments(text)):
            bad.append(f'{path}: SetBlendTags( outside src/renderer_host/')
    return bad


DRAW = re.compile(r'\b(?:fb|builder|b)\.Draw\s*\(')


def load_sites(root):
    sites = {}
    for ln in read(os.path.join(root, 'tools/scene/own_blend_sites.txt')).splitlines():
        ln = ln.strip()
        if not ln or ln.startswith('#'):
            continue
        parts = [p.strip() for p in ln.split('|')]
        if len(parts) < 4:
            sites[ln] = None
            continue
        sites[parts[0]] = (parts[1], int(parts[2]) if parts[2].isdigit() else -1, parts[3] if len(parts) > 3 else '')
    return sites


def check_draw_sites(texts, sites):
    bad = []
    seen = set()
    for path, text in texts:
        if not path.startswith('src/renderer_scene/'):
            continue
        n = len(DRAW.findall(strip_comments(text)))
        if not n:
            continue
        seen.add(path)
        row = sites.get(path)
        if not row:
            bad.append(f'{path}: {n} Draw site(s) and no row in own_blend_sites.txt (tag them with TagOwnBlend or list them untagged with a reason)')
            continue
        kind, count, reason = row
        if count != n:
            bad.append(f'{path}: {n} Draw site(s), own_blend_sites.txt says {count} (a new site must be tagged or listed)')
        if kind == 'untagged' and not reason:
            bad.append(f'{path}: untagged row without a reason')
        if kind == 'tagged':
            calls = len(re.findall(r'\bTagOwnBlend\s*\(', strip_comments(text)))
            if calls < count:
                bad.append(f'{path}: {count} tagged site(s) listed but only {calls} TagOwnBlend call(s)')
        if kind not in ('tagged', 'untagged'):
            bad.append(f'{path}: row kind must be tagged or untagged, got {kind!r}')
    for p in sites:
        if p not in seen:
            bad.append(f'{p}: listed in own_blend_sites.txt but has no Draw site any more (remove the row)')
    return bad


RAW = re.compile(r'\.(?:id|params_first|bones_first|light_set|mesh_first)\b')


def check_raw_ids(texts):
    bad = []
    for path, text in texts:
        if path == 'src/renderer_scene/own_blend.h':
            continue
        lines = strip_comments(text).split('\n')
        for i, ln in enumerate(lines):
            if not re.search(r'\bTagOwnBlend\s*\(', ln):
                continue
            window = lines[max(0, i - 14):i + 1]
            for j, w in enumerate(window):
                if RAW.search(w):
                    bad.append(f'{path}:{i - len(window) + j + 2}: a raw record id / table index within 14 lines of TagOwnBlend ({w.strip()[:90]})')
    return bad


def selftest():
    fails = 0

    def expect(name, bad):
        nonlocal fails
        if not bad:
            print(f'SELFTEST FAIL: {name} was not flagged')
            fails += 1
        else:
            print(f'selftest ok: {name} flagged')
    expect('SetBlendTags outside the host', check_set_blend_tags([('src/renderer_scene/x.cpp', 'void f(rdr::FrameBuilder& fb){ fb.SetBlendTags(true); }')]))
    expect('an untagged unlisted Draw site', check_draw_sites([('src/renderer_scene/new_pass.cpp', 'void f(){ fb.Draw(op); }')], {}))
    expect('a raw Object::id in an own key', check_raw_ids([('src/renderer_scene/x.cpp', 'uint64_t what = uint64_t(oi.id) * 3;\nTagOwnBlend(fb, op, v, 1, 64, what);')]))
    ok = check_raw_ids([('src/renderer_scene/x.cpp', 'uint64_t what = oi.name_hash;\nTagOwnBlend(fb, op, v, 1, 64, what);')])
    if ok:
        print('SELFTEST FAIL: a name-hash key was flagged', ok)
        fails += 1
    return fails


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args()
    if a.selftest:
        return 1 if selftest() else 0
    root = os.path.abspath(a.root)
    texts = [(rel(root, p), read(p)) for p in src_files(root, 'src')]
    bad = []
    bad += check_set_blend_tags(texts)
    bad += check_draw_sites(texts, load_sites(root))
    bad += check_raw_ids(texts)
    for b in bad:
        print('FAIL:', b)
    print(f'own_blend_lint: {len(texts)} files, {len(bad)} problem(s)')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
