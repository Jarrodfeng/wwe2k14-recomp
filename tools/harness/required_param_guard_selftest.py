r"""Selftest of the required-parameter guard (S112 RELEASEONE; tools\harness\required_param_guard.ps1).

    py -I tools\harness\required_param_guard_selftest.py [--root DIR]

Checks (exit 0 = all hold):
  S  no entry point under tools\android (any depth) or tools\release declares a [Parameter(Mandatory...)] script parameter: left out, it makes
     PowerShell PROMPT, and a hidden or background start then waits for an answer forever (v0.5.2: build_all.ps1 without -Run, 9 minutes).
  R  each script that names required parameters (Assert-RequiredParams), started with none of its arguments and stdin closed, exits 2 within
     60 s with the REFUSED line and the exact command (`pwsh -NoProfile -File tools\...`), and runs nothing first (the guard is right after
     param). A script that prompts would hang: TIMEOUT = FAIL.
--root DIR: check another tree (the base commit's tools, exported: S and R must FAIL there). 0 load: each run is one pwsh start.
"""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MANDATORY = re.compile(r'\[Parameter\s*\(\s*Mandatory', re.I)
GUARD = re.compile(r"Assert-RequiredParams\s+\$PSBoundParameters\s+@\(([^)]*)\)\s+'([^']*)'")


def entry_points(root):
    out = []
    for sub, deep in (('tools/android', True), ('tools/release', False)):
        base = os.path.join(root, sub)
        for dp, _dn, fns in os.walk(base):
            if not deep and os.path.normpath(dp) != os.path.normpath(base):
                continue
            out += [os.path.join(dp, f) for f in fns if f.lower().endswith('.ps1')]
    return sorted(out)


def param_block(text):
    """The script's own param( ... ) block (the first top-level `param(`), balanced; '' when none."""
    m = re.search(r'(?im)^\s*param\s*\(', text)
    if not m:
        return ''
    i, depth = m.end() - 1, 0
    for j in range(i, len(text)):
        c = text[j]
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0:
                return text[m.start():j + 1]
    return text[m.start():]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(HERE)))
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    fails = 0
    files = entry_points(root)
    guarded = []
    for f in files:
        rel = os.path.relpath(f, root)
        text = open(f, encoding='utf-8-sig', errors='replace').read()
        if MANDATORY.search(param_block(text)):
            print(f'FAIL S {rel}: a Mandatory script parameter (PowerShell prompts for it when it is left out)')
            fails += 1
        g = GUARD.search(text)
        if g or 'Mandatory' in param_block(text):
            guarded.append((f, rel, g))
    print(f'S: {len(files)} entry points scanned')
    for f, rel, g in guarded:
        try:
            r = subprocess.run(['pwsh', '-NoProfile', '-File', f], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60, cwd=root)
            out = (r.stdout or '') + (r.stderr or '')
            code = r.returncode
        except subprocess.TimeoutExpired:
            print(f'FAIL R {rel}: no answer in 60 s (it prompts)')
            fails += 1
            continue
        want_cmd = g.group(2) if g else '<none: no guard>'
        ok = code == 2 and 'REFUSED, nothing ran: missing' in out and want_cmd in out and 'pwsh -NoProfile -File tools\\' in want_cmd
        print(f'{"PASS" if ok else "FAIL"} R {rel}: exit {code}; {out.strip().splitlines()[0] if out.strip() else "(no output)"}')
        if not ok:
            fails += 1
    print(f'R: {len(guarded)} guarded scripts started with no arguments')
    print(f'required_param_guard_selftest: {"all PASS" if not fails else f"{fails} FAIL"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
