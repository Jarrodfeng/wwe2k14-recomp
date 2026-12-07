#!/usr/bin/env python3
r"""S115 SHADERSOUT: compile_shaders --check by hash, on a temp copy of the shader tree (never the real one). 0 game runs.

  py -I tools\renderer\spv_check_selftest.py

  1. the copy as committed: --check is current, by hash (no compile; the last step times it warm: under 5 s);
  2. a real code change in one effect's fragment source (a literal): --check FAILS, recompiles that effect alone and names its .spv as STALE;
  3. a comment added to that source: --check FAILS as "only the manifest is stale" (the words are the same; the manifest must be refreshed);
  4. one byte of one committed .spv changed: --check FAILS naming that file (a hand edit or a bad merge of an output);
  5. a stray .spv dropped into an effect's folder: --check FAILS naming it;
  5b. (S115 review) the input hash of an effect follows its INCLUDES: yGamma's moves when fx_common.glsl (which it includes) changes, and stays
      when fx_skin.glsl (which it does not reach) changes (spv_manifest.Inputs.closure; no compile);
  6. everything put back: current again.
Exit 0 = all hold."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
EFFECT = 'yBlur'
BAD = []


def expect(name, ok, why):
    print('%s %s: %s' % ('PASS' if ok else 'FAIL', name, why), flush=True)
    if not ok:
        BAD.append(name)


def check(tmp):
    t = time.time()
    p = subprocess.run([sys.executable, '-I', os.path.join(tmp, 'tools', 'renderer', 'compile_shaders.py'), '--check'], capture_output=True, text=True, errors='replace')
    return p.returncode, p.stdout + p.stderr, time.time() - t


def include_case(tmp):
    """5b: the effect's input hash over its include closure (a shader change reached only through an include must not pass --check)."""
    sys.path.insert(0, os.path.join(tmp, 'tools', 'renderer'))
    import spv_manifest
    sys.path.pop(0)
    src = os.path.join(tmp, 'src', 'renderer', 'shaders')
    fx = os.path.join(src, 'fx')
    sdk_root = r'C:\VulkanSDK'
    sdk = os.path.join(sdk_root, sorted(os.listdir(sdk_root))[-1], 'Bin')

    def gamma_hash():
        return spv_manifest.Inputs(tmp, src, fx, sdk, []).effect(os.path.join(fx, 'yGamma.fx.json'))[1]
    before = gamma_hash()
    for inc, reached in (('fx_common.glsl', True), ('fx_skin.glsl', False)):
        p = os.path.join(fx, inc)
        orig = open(p, 'rb').read()
        try:
            open(p, 'wb').write(orig + b'\n#define FX_PLANTED_INCLUDE_EDIT 1\n')
            moved = gamma_hash() != before
        finally:
            open(p, 'wb').write(orig)
        expect('include_' + inc.replace('.glsl', ''), moved == reached, 'yGamma\'s input hash %s when %s changes (%s)' % ('moves' if moved else 'stays', inc, 'it includes it' if reached else 'not in its closure'))


def main():
    outdir = os.path.join(ROOT, 'out')
    os.makedirs(outdir, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix='spv_check_', dir=outdir)
    try:
        os.makedirs(os.path.join(tmp, 'tools', 'renderer'))
        os.makedirs(os.path.join(tmp, 'tools', 'shaders'))
        for f in ('compile_shaders.py', 'camera_block.py', 'spv_manifest.py'):
            shutil.copy(os.path.join(ROOT, 'tools', 'renderer', f), os.path.join(tmp, 'tools', 'renderer'))
        shutil.copy(os.path.join(ROOT, 'tools', 'shaders', 'spv_emit.py'), os.path.join(tmp, 'tools', 'shaders'))
        shutil.copytree(os.path.join(ROOT, 'src', 'renderer', 'shaders'), os.path.join(tmp, 'src', 'renderer', 'shaders'))
        spv = os.path.join(tmp, 'src', 'renderer', 'shaders', 'spv')
        rc, out, secs = check(tmp)
        expect('committed', rc == 0 and 'current by hash' in out, 'rc %d, %.2f s: %s' % (rc, secs, out.strip().splitlines()[-1] if out.strip() else ''))
        frag = os.path.join(tmp, 'src', 'renderer', 'shaders', 'fx', EFFECT + '.frag')
        orig = open(frag, encoding='utf-8', newline='').read()
        caught, last = False, ''
        for lit in re.findall(r'\b\d+\.\d+\b', orig)[:12]:
            open(frag, 'w', encoding='utf-8', newline='').write(orig.replace(lit, '%.4f' % (float(lit) + 0.1234), 1))
            rc, out, secs = check(tmp)
            last = out.strip().splitlines()[-1] if out.strip() else ''
            if rc != 0 and 'effect:%s' % EFFECT in out and 'STALE headers: ' in out and 'fx_%s/' % EFFECT in out and 'recompiled 1 changed group(s) only' in out:
                caught = True
                break
        expect('code_change_in_one_source', caught, '%.1f s: %s' % (secs, last))
        open(frag, 'w', encoding='utf-8', newline='').write(orig + '\n// planted comment\n')
        rc, out, secs = check(tmp)
        expect('comment_only', rc == 1 and 'only the manifest is stale' in out, 'rc %d, %.1f s: %s' % (rc, secs, out.strip().splitlines()[-1] if out.strip() else ''))
        open(frag, 'w', encoding='utf-8', newline='').write(orig)
        one = sorted(os.listdir(os.path.join(spv, 'fx_' + EFFECT)))[0]
        p1 = os.path.join(spv, 'fx_' + EFFECT, one)
        data = open(p1, 'rb').read()
        open(p1, 'wb').write(data[:-1] + bytes([data[-1] ^ 1]))
        rc, out, secs = check(tmp)
        expect('one_output_byte', rc == 1 and ('fx_%s/%s' % (EFFECT, one)) in out and 'differ from the manifest' in out, 'rc %d, %.2f s' % (rc, secs))
        open(p1, 'wb').write(data)
        stray = os.path.join(spv, 'fx_' + EFFECT, 'kFx_planted_stray.spv')
        open(stray, 'wb').write(data)
        rc, out, secs = check(tmp)
        expect('stray_spv', rc == 1 and 'kFx_planted_stray.spv' in out, 'rc %d, %.2f s' % (rc, secs))
        os.remove(stray)
        include_case(tmp)
        rc, out, secs = check(tmp)
        expect('restored', rc == 0 and 'current by hash' in out and secs < 5, 'rc %d, %.2f s (warm: the first run reads a fresh copy)' % (rc, secs))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print('spv_check_selftest:', 'FAIL ' + ', '.join(BAD) if BAD else 'PASS')
    return 1 if BAD else 0


if __name__ == '__main__':
    sys.exit(main())
