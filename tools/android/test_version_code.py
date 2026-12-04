#!/usr/bin/env python3
"""S112 HOTFIXVER twin: the phone's versionCode rule, android-vMAJOR.MINOR.PATCH[.HOTFIX] -> major*100000 + minor*1000 + patch*10 + hotfix.

    py -I tools\\android\\test_version_code.py

1. check_apk.version_code: the codes, the order of a release line (hotfixes between patches), every code above the highest code ever
   shipped (LAST_SHIPPED_CODE = android-v0.5.2's 502 under the old sum), the refusals (hotfix 0 or 10, five numbers, minor 100).
   Planted twin: the old three-part sum major*10000 + minor*100 + patch must FAIL the same cases.
2. check_apk.py --version-code (what build_apk.ps1 and bump_version.ps1 call): exit 0 / 2 / 3.
3. tools\\build_stamp.cmake (WWE2K14_BUILD_APK, the case zip's APK number) run as the build runs it (-P, -DIS_ANDROID=1) on a folder
   holding only android\\VERSION: the same number as check_apk for every version.
4. tools\\release\\bump_version.ps1 -Root <a fixture>: v0.5.2 -> v0.5.2.1 (dry run, then -Apply), and its refusals.
"""
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
import check_apk as c  # noqa: E402

LINE = ['android-v0.5.2', 'android-v0.5.2.1', 'android-v0.5.2.2', 'android-v0.5.2.9', 'android-v0.5.3', 'android-v0.5.10',
        'android-v0.6.0', 'android-v0.99.99.9', 'android-v1.0.0', 'android-v1.0.0.1', 'android-v1.1.0']
CODES = {'android-v0.5.2': 5020, 'android-v0.5.2.1': 5021, 'android-v0.5.3': 5030, 'android-v1.0.0.1': 100001}
REFUSED = ['android-v0.5.2.0', 'android-v0.5.2.10', 'android-v0.5.2.1.1', 'android-v0.100.0', 'android-v0.5.100', 'v0.5.2.1',
           'android-0.5.2', 'android-v0.5']


def old_sum(version: str) -> int:
    """The rule before S112 (planted twin)."""
    m = re.fullmatch(r'android-v(\d+)\.(\d+)\.(\d+)', version)
    if not m:
        raise ValueError(version)
    a, b, p = (int(g) for g in m.groups())
    return a * 10000 + b * 100 + p


def rule_fails(fn) -> list:
    fails = []
    for v, want in CODES.items():
        try:
            got = fn(v)
        except ValueError:
            got = None
        if got != want:
            fails.append(f'{v}: {got}, want {want}')
    try:
        codes = [fn(v) for v in LINE]
    except ValueError as e:
        return fails + [f'refused a valid version: {e}']
    for (va, ca), (vb, cb) in zip(zip(LINE, codes), zip(LINE[1:], codes[1:])):
        if not ca < cb:
            fails.append(f'{va} ({ca}) is not below {vb} ({cb})')
    low = [f'{v} ({k})' for v, k in zip(LINE, codes) if k <= c.LAST_SHIPPED_CODE]
    if low:
        fails.append(f'not above the highest shipped code {c.LAST_SHIPPED_CODE}: {", ".join(low)}')
    for v in REFUSED:
        try:
            fails.append(f'{v} accepted as {fn(v)}')
        except ValueError:
            pass
    return fails


def find_cmake():
    found = shutil.which('cmake')
    if found:
        return found
    hits = glob.glob(r'C:\Program Files\Microsoft Visual Studio\2022\*\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe')
    return hits[0] if hits else None


def main() -> int:
    bad = []
    # 1. the rule, and its planted twin
    bad += rule_fails(c.version_code)
    if c.LAST_SHIPPED_CODE != old_sum('android-v0.5.2'):
        bad.append(f'LAST_SHIPPED_CODE {c.LAST_SHIPPED_CODE} is not android-v0.5.2 under the old sum ({old_sum("android-v0.5.2")})')
    twin = rule_fails(old_sum)
    print(f'planted twin (the old three-part sum): {len(twin)} fault(s), first: {twin[0] if twin else "none"}')
    if not twin:
        bad.append('the planted twin (the old three-part sum) passed the rule cases')

    # 2. the command build_apk.ps1 / bump_version.ps1 call
    cmd = [sys.executable, '-I', str(HERE / 'check_apk.py'), '--version-code']
    for v, rc, out in (('android-v0.5.2.1', 0, '5021'), ('android-v0.0.1', 3, None), ('android-v0.5.2.0', 2, None)):
        r = subprocess.run(cmd + [v], capture_output=True, text=True)
        if r.returncode != rc or (out is not None and r.stdout.strip() != out):
            bad.append(f'--version-code {v}: exit {r.returncode} {r.stdout.strip()!r}, want exit {rc} {out!r}')

    tmp = Path(tempfile.mkdtemp(prefix='version_code_'))
    try:
        # 3. build_stamp.cmake, the build's own copy of the sum
        cmake = find_cmake()
        if not cmake:
            bad.append('cmake not found (PATH, the Visual Studio copy): build_stamp.cmake not checked')
        else:
            (tmp / 'android').mkdir()
            for v in LINE:
                (tmp / 'android' / 'VERSION').write_text(v + '\n', encoding='ascii')
                out = tmp / 'stamp.h'
                if out.exists():
                    out.unlink()
                r = subprocess.run([cmake, f'-DSRC={tmp}', f'-DOUT={out}', '-DIS_ANDROID=1', '-P', str(ROOT / 'tools' / 'build_stamp.cmake')],
                                   capture_output=True, text=True)
                m = re.search(r'#define WWE2K14_BUILD_APK (\d+)', out.read_text(encoding='utf-8') if out.exists() else '')
                if r.returncode or not m or int(m.group(1)) != c.version_code(v):
                    bad.append(f'build_stamp.cmake {v}: {m.group(1) if m else "no WWE2K14_BUILD_APK"} (exit {r.returncode}), '
                               f'check_apk says {c.version_code(v)}')
            print(f'build_stamp.cmake: {len(LINE)} versions against check_apk')

        # 4. bump_version.ps1 on a fixture
        fx = tmp / 'fx'
        (fx / 'android').mkdir(parents=True)
        (fx / 'docs' / 'release').mkdir(parents=True)
        (fx / 'VERSION').write_text('v0.5.2\n', encoding='ascii')
        (fx / 'android' / 'VERSION').write_text('android-v0.5.2\n', encoding='ascii')
        (fx / 'docs' / 'release' / 'CHANGELOG.md').write_text('# Changelog\n\n## v0.5.2\n\nThe last one.\n', encoding='utf-8')
        bump = ['pwsh', '-NoProfile', '-NonInteractive', '-File', str(ROOT / 'tools' / 'release' / 'bump_version.ps1'), '-Root', str(fx)]
        r = subprocess.run(bump + ['-Version', 'v0.5.2.1'], capture_output=True, text=True)
        for want in ('VERSION: v0.5.2 -> v0.5.2.1', 'android\\VERSION: android-v0.5.2 -> android-v0.5.2.1 (versionCode 5020 -> 5021'):
            if r.returncode or want not in r.stdout:
                bad.append(f'bump_version dry run v0.5.2.1: no "{want}" (exit {r.returncode}): {r.stdout.strip()[-400:]}')
        for v in ('v0.5.2', 'v0.5.1.9', 'v0.5.2.0', 'v0.5.2.10'):
            r = subprocess.run(bump + ['-Version', v], capture_output=True, text=True)
            if r.returncode == 0 or 'FAIL' not in r.stdout:
                bad.append(f'bump_version -Version {v} was not refused: {r.stdout.strip()[-300:]}')
        r = subprocess.run(bump + ['-Version', 'v0.5.2.1', '-Apply'], capture_output=True, text=True)
        files = ((fx / 'VERSION').read_text(encoding='ascii').strip(), (fx / 'android' / 'VERSION').read_text(encoding='ascii').strip(),
                 '## v0.5.2.1' in (fx / 'docs' / 'release' / 'CHANGELOG.md').read_text(encoding='utf-8'))
        if r.returncode or files != ('v0.5.2.1', 'android-v0.5.2.1', True):
            bad.append(f'bump_version -Apply v0.5.2.1: exit {r.returncode}, files {files}')
        r = subprocess.run(bump + ['-Version', 'v0.5.3'], capture_output=True, text=True)
        if r.returncode or '(versionCode 5021 -> 5030' not in r.stdout:
            bad.append(f'bump_version dry run v0.5.2.1 -> v0.5.3: {r.stdout.strip()[-300:]}')
        print('bump_version.ps1: fixture dry run, -Apply and refusals')
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    for b in bad:
        print('FAIL', b)
    print('version_code twin: ' + (f'FAIL ({len(bad)})' if bad else 'ok'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
