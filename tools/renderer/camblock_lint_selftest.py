#!/usr/bin/env python3
r"""S112 CAMBLOCK-A: the camblock lint's own proof. py -I tools\renderer\camblock_lint_selftest.py
  clean       the committed headers and today's build rule: PASS
  opt-out     the shader text built without the camera rewrite (--plant opt-out): must FAIL with a "reads vc." line
  old         fx_registry.h / fx_tables.h as they were before the lane (the parent of the commit that brought kCameraBlockBytes, from git): must FAIL
              with a kC_ line and a field-table line
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
LINT = os.path.join(HERE, 'camblock_lint.py')
REG = 'src/renderer/shaders/spv/fx_registry.h'
TAB = 'src/renderer_scene/fx_tables.h'


def run(*extra):
    p = subprocess.run([sys.executable, '-I', LINT, '--quiet', *extra], capture_output=True, text=True, timeout=600)
    return p.returncode, p.stdout + p.stderr


def git(*args):
    return subprocess.run(['git', '-C', ROOT, *args], capture_output=True, text=True, timeout=60, encoding='utf-8')


def main():
    fails = []
    code, out = run()
    print('clean:   exit %d  %s' % (code, out.strip().splitlines()[-1] if out.strip() else ''))
    if code != 0:
        fails.append('clean run failed:\n' + out[-2000:])
    code, out = run('--plant', 'opt-out')
    print('opt-out: exit %d  %s' % (code, out.strip().splitlines()[-1] if out.strip() else ''))
    if code == 0 or '(shader 0,' in out:
        fails.append('the opt-out plant was not caught')
    first = git('log', '-1', '--format=%H', '-S', 'kCameraBlockBytes', '--', REG).stdout.strip()
    if not first:
        fails.append('no commit brings kCameraBlockBytes (git log -S)')
    else:
        with tempfile.TemporaryDirectory() as tmp:
            paths = []
            for rel in (REG, TAB):
                shown = git('show', f'{first}^:{rel}')
                if shown.returncode != 0:
                    fails.append(f'git show {first}^:{rel} failed')
                    break
                path = os.path.join(tmp, os.path.basename(rel))
                with open(path, 'w', encoding='utf-8', newline='\n') as f:
                    f.write(shown.stdout)
                paths.append(path)
            else:
                code, out = run('--registry', paths[0], '--tables', paths[1])
                print('old:     exit %d  %s (headers of %s^)' % (code, out.strip().splitlines()[-1] if out.strip() else '', first[:9]))
                if code == 0 or ', registry 0,' in out or ', tables 0)' in out:
                    fails.append('the old headers were not caught:\n' + out[-2000:])
    for f in fails:
        print('FAIL ' + f)
    print('camblock_lint_selftest: ' + ('PASS' if not fails else f'{len(fails)} FAILED'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
