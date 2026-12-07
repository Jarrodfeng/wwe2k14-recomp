#!/usr/bin/env python3
r"""Twin of compile_shaders.py's content-hash compile cache (S103 GSP / GSP2). 0 game runs. Seconds: no shader is compiled.

  py -I tools\renderer\spv_cache_twin.py

S115 FASTTESTS-C (rule 6): what tools\renderer\spv_check_selftest.py already plants (a code change / a comment in a source, one output byte, a stray .spv,
the input hash over the include closure: the committed outputs' verdict) is not repeated here, and nothing is compiled (the old twin ran several cold
`--check --full` builds of every shader: 683 s). What only this twin checks is the cache every compile goes through (cache_get / cache_put /
cached_spv, the build, --force and a changed group of --check); it drives those functions in-process on a planted include folder (compile_shaders'
FX / SOURCE / ROOT / CACHE_DIR pointed at a temp folder) with a stand-in build that counts its calls:
  1. the key moves with the text (a comment too), the defines, the kind, an include the text reaches and an include THAT include reaches; it stays
     when a file the text does not reach changes;
  2. a stored entry reads back; a damaged entry, a FOREIGN entry (another key's file under this key), a bare valid-magic .spv and one flipped byte are
     each a miss (counted as rejected), never a result (GSP2 review bug 4);
  3. cached_spv: the first call builds and stores, the second returns the same words without building;
  4. an include edited between a shader's key and its build (SPV_TWIN_EDIT, compile_shaders.twin_hook) is NOT stored, and after the file is put back
     the shader builds again (its old key was never filled; bug 4a);
  5. SPV_CACHE=0 (CACHE_ON off): every call builds, nothing is read or stored (bug 4c);
  6. the include lint of the real tree (bug 5): no file name in both src\renderer\shaders and fx, no shader subfolders besides fx and spv, plain quoted
     include names only (glslang searches the including file's own folder first; the key does not model that, so the tree must not need it).
Exit 0 = all hold."""
import os
import re
import shutil
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
BAD = []


def expect(name, ok, why):
    print('%s %s: %s' % ('PASS' if ok else 'FAIL', name, why), flush=True)
    if not ok:
        BAD.append(name)


def include_lint():
    """Bug 5, over the real tree. Returns a list of problems."""
    src = os.path.join(ROOT, 'src', 'renderer', 'shaders')
    fx = os.path.join(src, 'fx')
    bad = []
    subs = sorted(d for d in os.listdir(src) if os.path.isdir(os.path.join(src, d)))
    if subs != ['fx', 'spv']:
        bad.append('shader subfolders are %s (only fx and spv are modelled)' % subs)
    if [d for d in os.listdir(fx) if os.path.isdir(os.path.join(fx, d))]:
        bad.append('a subfolder inside fx')
    both = sorted({f for f in os.listdir(src) if os.path.isfile(os.path.join(src, f))} & {f for f in os.listdir(fx) if os.path.isfile(os.path.join(fx, f))})
    if both:
        bad.append('file names in both src\\renderer\\shaders and fx: %s' % both)
    for folder in (src, fx):
        for f in os.listdir(folder):
            if not f.endswith(('.glsl', '.frag', '.vert', '.comp')):
                continue
            text = open(os.path.join(folder, f), encoding='utf-8').read()
            for m in re.finditer(r'^[ \t]*#[ \t]*include[ \t]+(.*)$', text, re.M):
                arg = m.group(1).strip()
                q = re.fullmatch(r'"([A-Za-z0-9_.]+)"', arg)
                if not q:
                    bad.append('%s: include %s is not a plain quoted name' % (f, arg))
                elif not (os.path.exists(os.path.join(src, q.group(1))) or os.path.exists(os.path.join(fx, q.group(1)))):
                    bad.append('%s: include %s is in neither folder' % (f, q.group(1)))
    return bad


def spirv(tag):
    """Stand-in SPIR-V: the magic, then words that differ by tag."""
    return struct.pack('<5I', 0x07230203, 0x10000, 0, 1 + tag, 0) + struct.pack('<I', 0xC0DE0000 + tag)


def cases(cs, tmp):
    src = os.path.join(tmp, 'shaders')
    fx = os.path.join(src, 'fx')
    os.makedirs(fx)
    cs.ROOT, cs.SOURCE, cs.FX, cs.CACHE_DIR, cs.CACHE_ON = tmp, src, fx, os.path.join(tmp, 'cache'), True

    def put(path, text):
        with open(path, 'w', encoding='utf-8', newline='') as f:
            f.write(text)
    put(os.path.join(fx, 'twin_a.glsl'), '#include "twin_b.glsl"\nfloat twin_a() { return twin_b(); }\n')
    put(os.path.join(fx, 'twin_b.glsl'), 'float twin_b() { return 1.0; }\n')
    put(os.path.join(src, 'twin_far.glsl'), 'float twin_far() { return 2.0; }\n')
    text = '#version 450\n#include "twin_a.glsl"\nvoid main() {}\n'

    def k(t=text, defines=(), kind='file.frag'):
        return cs.content_key(kind, t, defines)
    k0 = k()
    expect('key_text', k(text + '// twin comment\n') != k0, 'a comment in the text moves the key')
    expect('key_defines_kind', k(defines=('TWIN',)) != k0 and k(kind='file.vert') != k0, 'the defines and the kind move the key')
    for name, path, reached in (('key_include', os.path.join(fx, 'twin_a.glsl'), True), ('key_nested_include', os.path.join(fx, 'twin_b.glsl'), True),
                                ('key_unreached_file', os.path.join(src, 'twin_far.glsl'), False)):
        orig = open(path, encoding='utf-8', newline='').read()
        put(path, orig + '// twin comment\n')
        moved = k() != k0
        put(path, orig)
        expect(name, moved == reached and k() == k0, 'the key %s when %s changes (%s), and is back when it is put back' %
               ('moves' if moved else 'stays', os.path.basename(path), 'reached' if reached else 'not reached'))

    data, other = spirv(1), spirv(2)
    k1, k2 = k(), k(text + '// other\n')
    cs.cache_put(k1, '.spv', data)
    cs.cache_put(k2, '.spv', other)
    expect('entry_round_trip', cs.cache_get(k1, '.spv') == data and cs.cache_get(k2, '.spv') == other, 'a stored entry reads back')
    entry = os.path.join(cs.CACHE_DIR, k1 + '.spv')
    good = open(entry, 'rb').read()
    for name, blob in (('damaged_entry', b'X' * 7), ('foreign_entry', open(os.path.join(cs.CACHE_DIR, k2 + '.spv'), 'rb').read()),
                       ('bare_spirv_entry', data), ('flipped_byte', good[:-1] + bytes([good[-1] ^ 1]))):
        open(entry, 'wb').write(blob)
        before = cs.CACHE_STATS['rejected']
        got = cs.cache_get(k1, '.spv')
        expect(name, got is None and cs.CACHE_STATS['rejected'] == before + 1, 'read %s, rejected +%d (want a miss, +1)' % ('nothing' if got is None else '%d bytes' % len(got), cs.CACHE_STATS['rejected'] - before))
    os.remove(entry)

    builds = []

    def build(tag):
        def b():
            builds.append(tag)
            return spirv(tag)
        return b
    words1 = cs.cached_spv('file.frag', text, (), build(3), reread=lambda: text)
    words2 = cs.cached_spv('file.frag', text, (), build(4), reread=lambda: text)
    expect('cached_spv_hit', builds == [3] and words1 == words2 == struct.unpack('<6I', spirv(3)), 'builds %s (want [3]: the second call reads the entry)' % builds)

    inc = os.path.join(fx, 'twin_b.glsl')
    orig = open(inc, encoding='utf-8', newline='').read()
    race_text = text + '// raced twin A\n'
    key_before = k(race_text)
    del cs._HOOK_FIRED[:]
    os.environ['SPV_TWIN_EDIT'] = inc + '|\\n// raced twin B\\n'
    try:
        unstored = cs.CACHE_STATS['unstored']
        builds[:] = []
        cs.cached_spv('file.frag', race_text, (), build(5), reread=lambda: race_text)
    finally:
        del os.environ['SPV_TWIN_EDIT']
    expect('race_not_stored', builds == [5] and cs.CACHE_STATS['unstored'] == unstored + 1 and cs.cache_get(key_before, '.spv') is None,
           'not stored +%d (want +1), the old key %s' % (cs.CACHE_STATS['unstored'] - unstored, 'empty' if cs.cache_get(key_before, '.spv') is None else 'FILLED'))
    put(inc, orig)
    builds[:] = []
    cs.cached_spv('file.frag', race_text, (), build(6), reread=lambda: race_text)
    expect('race_key_empty', builds == [6], 'builds %s after the include is put back (want [6]: the old key was never filled)' % builds)

    cs.CACHE_ON = False
    builds[:] = []
    n = len(os.listdir(cs.CACHE_DIR))
    cs.cached_spv('file.frag', text, (), build(7), reread=lambda: text)
    cs.cached_spv('file.frag', text, (), build(8), reread=lambda: text)
    expect('cache_off', builds == [7, 8] and len(os.listdir(cs.CACHE_DIR)) == n and cs.cache_get(k1, '.spv') is None,
           'builds %s (want [7, 8]: nothing read), entries %d -> %d (nothing stored)' % (builds, n, len(os.listdir(cs.CACHE_DIR))))
    cs.CACHE_ON = True


def main():
    for s in (sys.stdout, sys.stderr):
        try:
            s.reconfigure(errors='replace')
        except (AttributeError, ValueError):
            pass
    sys.path.insert(0, HERE)
    import compile_shaders as cs
    tmp = tempfile.mkdtemp(prefix='spv_twin_')
    try:
        cases(cs, tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    lint = include_lint()
    expect('include_lint', not lint, 'clean' if not lint else '; '.join(lint))
    print('spv cache twin: %d failed' % len(BAD))
    return 1 if BAD else 0


if __name__ == '__main__':
    sys.exit(main())
