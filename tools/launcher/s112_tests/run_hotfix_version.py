"""S112 HOTFIXVER: build and run hotfix_version_test.cpp against src/launcher/update_check.h (IsNewer, ReadRelease,
ReadAndroidRelease). The real header must pass; every planted copy (one rule changed each) must FAIL. Exit 0 = all as required.
    py -I tools\\launcher\\s112_tests\\run_hotfix_version.py [--root DIR]
Planted: the three-number parse the launchers had before Session 36 (a four-part tag reads as its first three numbers), and a
phone pick that also reads the PC's tags.
"""
import argparse, os, shutil, subprocess, sys, tempfile

ap = argparse.ArgumentParser()
ap.add_argument('--root', default=os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..')))
root = ap.parse_args().root
src = os.path.join(root, 'tools', 'launcher', 's112_tests', 'hotfix_version_test.cpp')
hdr_path = os.path.join(root, 'src', 'launcher', 'update_check.h')
if not os.path.isfile(src) or not os.path.isfile(hdr_path):
    print('run_hotfix_version: FAIL: test source or src/launcher/update_check.h missing under', root)
    sys.exit(1)
# nlohmann/json: the SDK source tree's vendored copy (the launcher's own include path); a worktree has no thirdparty: the main checkout's.
JSON_SUB = os.path.join('thirdparty', 'rexglue-sdk-src', 'thirdparty', 'inja', 'third_party', 'include')
json_inc = next((os.path.join(r, JSON_SUB) for r in (root, os.path.join(root, '..', '..', '..'))
                 if os.path.isfile(os.path.join(r, JSON_SUB, 'nlohmann', 'json.hpp'))), None)
if not json_inc:
    print('run_hotfix_version: FAIL: nlohmann/json.hpp not found under', JSON_SUB)
    sys.exit(1)
clang = next((c for c in (r'C:\Program Files\LLVM\bin\clang++.exe', 'clang++') if c == 'clang++' or os.path.isfile(c)), 'clang++')
tmp = tempfile.mkdtemp(prefix='hotfix_version_')


def build_run(tag, inc):
    exe = os.path.join(tmp, tag + '.exe')
    b = subprocess.run([clang, '-std=c++20', '-D_CRT_SECURE_NO_WARNINGS', '-I', inc, '-I', json_inc, src, '-o', exe],
                       capture_output=True, text=True)
    if b.returncode:
        print('run_hotfix_version: FAIL: compile', tag, b.stderr[-800:])
        sys.exit(1)
    r = subprocess.run([exe], capture_output=True, text=True)
    return r.returncode, r.stdout


try:
    rc, out = build_run('real', os.path.dirname(hdr_path))
    print(out.strip().splitlines()[-1] if out.strip() else '(no output)')
    if rc != 0:
        print(out)
        print('run_hotfix_version: FAIL: the real header fails its own test')
        sys.exit(1)

    hdr = open(hdr_path, encoding='utf-8').read().replace('\r\n', '\n')
    PLANTS = {
        'three numbers only (the pre-Session-36 parse)': (
            'std::sscanf(v.c_str(), "%d.%d.%d.%d", &p.n[0], &p.n[1], &p.n[2], &p.n[3]) >= 3',
            'std::sscanf(v.c_str(), "%d.%d.%d", &p.n[0], &p.n[1], &p.n[2]) >= 3'),
        'the phone also reads PC tags': (
            'return tag.rfind(kPrefix, 0) == 0 ? tag.substr(8) : std::string();',
            'return tag.rfind(kPrefix, 0) == 0 ? tag.substr(8) : tag;'),
    }
    n = 0
    for name, (old, new) in PLANTS.items():
        if hdr.count(old) != 1:
            print(f'run_hotfix_version: FAIL: planted edit "{name}" does not apply (the header changed shape)')
            sys.exit(1)
        pdir = os.path.join(tmp, 'inc_' + str(n))
        os.makedirs(pdir)
        open(os.path.join(pdir, 'update_check.h'), 'w', encoding='utf-8').write(hdr.replace(old, new))
        rc2, out2 = build_run('plant_' + str(n), pdir)
        n += 1
        wrong = sum(1 for line in out2.splitlines() if line.startswith('FAIL '))
        print(f'planted "{name}": caught ({wrong} check(s) wrong)' if rc2 else f'planted "{name}": NOT caught')
        if rc2 == 0:
            print(f'run_hotfix_version: FAIL: the planted fault "{name}" was NOT caught')
            sys.exit(1)
    print(f'run_hotfix_version: PASS (the real header passes; {n} planted faults each caught)')
    sys.exit(0)
finally:
    shutil.rmtree(tmp, ignore_errors=True)
