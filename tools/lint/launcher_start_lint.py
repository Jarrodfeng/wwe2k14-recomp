r"""S115 SLOTPC review: every tool of ours that starts the PC launcher (wwe2k14_launcher.exe) names a TEST save folder.

Since save slots (S115 SLOTPC) the launcher moves the save it finds in its save folder into a save slot at every start, and with no --user-data
and no user_data_dir in its settings file that folder is Documents\wwe2k14: Jarrod's real save (CLAUDE.md Safety: tests never touch it).

A file under tools\ (.ps1 / .psm1 / .py / .bat / .cmd) STARTS the launcher when it names it (wwe2k14_launcher.exe, a $Launcher variable,
run.py's DEFAULT_LAUNCHER) and starts a process (Start-Process, subprocess.run / Popen / call, os.system, `& $x`). Such a file must name a
test save: `--user-data` (the launcher's switch), `user_data_dir` (a test settings file's key) or `Assert-TestSave`
(tools\launcher\s53_tests\test_save.ps1, which refuses an args line without one). The phone launcher's PC build (wwe2k14_launcher_mobile.exe)
keeps its own files folder and is not matched. Files that name the launcher but start something else are allowed in
tools\lint\launcher_start_allow.txt (one path per line, `# why`).
    py -I tools\lint\launcher_start_lint.py [--root ROOT]      exit 0 clean, 1 a finding (file named), 2 could not run
    py -I tools\lint\launcher_start_lint.py --selftest         planted files: each fault flagged, each control clean
"""
import argparse
import os
import re
import sys

NAMES = re.compile(r'wwe2k14_launcher(?![\w])|\$Launcher\b|DEFAULT_LAUNCHER')
STARTS = re.compile(r'Start-Process|subprocess\.(?:run|Popen|call|check_call|check_output)\b|\bPopen\(|os\.system\(|&\s*\$\w+')
SAVE = re.compile(r'--user-data\b|\buser_data_dir\b|\bAssert-TestSave\b')
EXTS = ('.ps1', '.psm1', '.py', '.bat', '.cmd')
SELF = 'tools/lint/launcher_start_lint.py'


def findings(files, allow):
    """files: [(rel path with '/', text)] -> [rel] of the files that start the launcher with no test save named."""
    out = []
    for rel, text in files:
        if rel in allow or rel == SELF:
            continue
        if NAMES.search(text) and STARTS.search(text) and not SAVE.search(text):
            out.append(rel)
    return out


def load_allow(root):
    p = os.path.join(root, 'tools', 'lint', 'launcher_start_allow.txt')
    allow = set()
    if os.path.isfile(p):
        for ln in open(p, encoding='utf-8'):
            ln = ln.split('#', 1)[0].strip().replace('\\', '/')
            if ln:
                allow.add(ln)
    return allow


def scan(root):
    files = []
    base = os.path.join(root, 'tools')
    for d, _dirs, names in os.walk(base):
        for n in names:
            if n.lower().endswith(EXTS):
                p = os.path.join(d, n)
                try:
                    text = open(p, encoding='utf-8', errors='replace').read()
                except OSError:
                    continue
                files.append((os.path.relpath(p, root).replace('\\', '/'), text))
    return files


def selftest():
    cases = [
        ('a ps1 that starts the launcher with only a settings file', 'tools/x/a.ps1',
         "$L = 'out\\build\\wwe2k14_launcher.exe'\nStart-Process -FilePath $L -ArgumentList '--settings s.json --exit'\n", True),
        ('a py that starts the launcher with --no-save only', 'tools/x/b.py',
         "import subprocess\nsubprocess.run(['wwe2k14_launcher.exe', '--no-save'])\n", True),
        ('a $Launcher parameter started with no save named', 'tools/x/c.ps1',
         "param([string]$Launcher)\n$l = Start-Process -FilePath $Launcher -ArgumentList $a -PassThru\n", True),
        ('control: the same with --user-data', 'tools/x/d.ps1',
         "$L = 'wwe2k14_launcher.exe'\nStart-Process -FilePath $L -ArgumentList '--settings s.json --user-data out\\t\\ud --exit'\n", False),
        ('control: a settings file that names user_data_dir', 'tools/x/e.ps1',
         "@{ user_data_dir = $data } | ConvertTo-Json | Set-Content $set\nStart-Process -FilePath $Launcher -ArgumentList \"--settings $set\"\n", False),
        ('control: the phone launcher\'s PC build', 'tools/x/f.ps1',
         "$exe = 'out\\launcher_mobile\\pc\\wwe2k14_launcher_mobile.exe'\nStart-Process $exe\n", False),
        ('control: names the launcher, starts nothing (a copy list)', 'tools/x/g.ps1',
         "Copy-Item 'build\\wwe2k14_launcher.exe' $dst\n", False),
    ]
    bad = 0
    for label, rel, text, want in cases:
        got = bool(findings([(rel, text)], set()))
        ok = got == want
        bad += not ok
        print(('ok    ' if ok else 'WRONG ') + label + (' (flagged)' if got else ' (clean)'))
    got = findings([('tools/x/a.ps1', cases[0][2])], {'tools/x/a.ps1'})
    ok = not got
    bad += not ok
    print(('ok    ' if ok else 'WRONG ') + 'an allow-list row clears its file')
    print('launcher_start_lint selftest: ' + ('PASS' if not bad else 'FAIL (%d)' % bad))
    return 0 if not bad else 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..')))
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    if not os.path.isdir(os.path.join(a.root, 'tools')):
        print('launcher_start_lint: could not run: no tools folder under', a.root)
        return 2
    allow = load_allow(a.root)
    files = scan(a.root)
    bad = findings(files, allow)
    for rel in bad:
        print('FAIL %s: starts the PC launcher (wwe2k14_launcher.exe) but names no test save folder (--user-data DIR, user_data_dir in its '
              'test settings file, or Assert-TestSave): the launcher would read Documents\\wwe2k14 and move the save there into a save slot' % rel)
    stale = sorted(r for r in allow if not os.path.isfile(os.path.join(a.root, r)))
    for r in stale:
        print('FAIL tools\\lint\\launcher_start_allow.txt: %s does not exist (remove the row)' % r)
    if bad or stale:
        return 1
    print('launcher_start_lint: PASS (%d tool files read)' % len(files))
    return 0


if __name__ == '__main__':
    sys.exit(main())
