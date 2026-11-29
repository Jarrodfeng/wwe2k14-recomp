#!/usr/bin/env python3
r"""S111 SLOTLINTS (Jarrod's tooling plan item 6b): a view sized from widthPixels (or heightPixels) ALONE, in an activity whose orientation is locked and which
survives a rotation without being rebuilt, is a finding.

  py -I tools\lint\android_width_lint.py [--root DIR]

Why: the activity's manifest entry locks the orientation (screenOrientation sensorLandscape ...) and lists orientation and screenSize in configChanges, so a
rotation never rebuilds it (SDL cannot rebuild an activity under a game). The metrics read while the launcher's rotation is still under way can then be the SHORT
edge, and a box sized from them stays small for the whole run: the SHADERBAR review (S111, the v0.4.7 hotfix) found the compile box sized from widthPixels. The fix is
the long edge (startPrecompileWatch in GameActivity.java: Math.max(dm.widthPixels, dm.heightPixels)); a statement that names BOTH edges inside Math.max( / Math.min(
passes. A statement naming one edge alone fails, unless the file / function is in tools\lint\android_width_allow.txt (a known, named case with its reason).
Found by pattern: the activities are read from android\AndroidManifest.xml (the lock and the configChanges), their .java files from android\java; nothing to list.
Every run also feeds planted twins (a locked activity with one edge alone; the same with max; the same in an unlocked or rebuilt activity) and requires each to fire /
pass. Exit 0 = pass, 1 = a finding (or a twin that did not fire), 2 = a source missing. 0 game runs."""
import argparse
import glob
import os
import re
import sys
import xml.etree.ElementTree as ET

ANDROID_NS = '{http://schemas.android.com/apk/res/android}'
LOCKED = {'landscape', 'portrait', 'sensorLandscape', 'sensorPortrait', 'reverseLandscape', 'reversePortrait', 'userLandscape', 'userPortrait', 'locked'}
EDGE = re.compile(r'\b(?:widthPixels|heightPixels)\b')
METHOD = re.compile(r'^[ \t]*(?:@\w+\s+)*(?:(?:public|private|protected|static|final|synchronized)\s+)*[\w<>\[\],.? ]+?\s+(\w+)\s*\([^;{}]*\)\s*(?:throws [\w., ]+)?\{', re.M)
ALLOW = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'android_width_allow.txt')


def blank_comments(t):
    def blank(m):
        return re.sub(r'[^\n]', ' ', m.group(0))
    return re.sub(r'//[^\n]*|/\*.*?\*/', blank, t, flags=re.S)


def locked_activities(manifest_text):
    """-> {simple class name: (orientation, configChanges set)} of the activities that lock the orientation AND list orientation + screenSize in configChanges."""
    root = ET.fromstring(manifest_text)
    out = {}
    for act in root.iter('activity'):
        name = act.get(ANDROID_NS + 'name', '')
        ori = act.get(ANDROID_NS + 'screenOrientation', '')
        cc = set((act.get(ANDROID_NS + 'configChanges') or '').split('|'))
        if ori in LOCKED and {'orientation', 'screenSize'} <= cc:
            out[name.rsplit('.', 1)[-1]] = (ori, cc)
    return out


def findings(java_text, rel):
    """[(line, method, statement text)] of the statements that name one edge alone."""
    t = blank_comments(java_text)
    methods = [(m.start(), m.group(1)) for m in METHOD.finditer(t)]
    out, pos = [], 0
    for stmt in t.split(';'):
        start, pos = pos, pos + len(stmt) + 1
        edges = set(EDGE.findall(stmt))
        if not edges:
            continue
        if len(edges) == 2 and re.search(r'Math\.(?:max|min)\s*\(', stmt):
            continue
        at = start + (len(stmt) - len(stmt.lstrip()))
        method = next((n for p, n in reversed(methods) if p <= at), '(class)')
        out.append((t.count('\n', 0, at + stmt[len(stmt) - len(stmt.lstrip()):].find(next(iter(edges)))) + 1, method, ' '.join(stmt.split())[:120]))
    return out


def read_allow(path=ALLOW):
    """{(file, method): reason} from lines `FILE METHOD  reason` (# comments)."""
    rows = {}
    try:
        for ln in open(path, encoding='utf-8'):
            ln = ln.strip()
            if ln and not ln.startswith('#'):
                p = ln.split(None, 2)
                if len(p) == 3:
                    rows[(p[0], p[1])] = p[2]
    except OSError:
        pass
    return rows


def judge(manifest_text, javas, allow):
    """javas: {file name: text}. -> (report lines, findings)."""
    act = locked_activities(manifest_text)
    lines, bad, used = [], [], set()
    for cls, (ori, _) in sorted(act.items()):
        fn = cls + '.java'
        if fn not in javas:
            continue
        hits = findings(javas[fn], fn)
        lines.append('%s: %s, orientation + screenSize in configChanges: %d statement(s) with one edge alone' % (cls, ori, len(hits)))
        for line, method, stmt in hits:
            key = (fn, method)
            if key in allow:
                used.add(key)
                lines.append('  known: %s %s (line %d): %s' % (fn, method, line, allow[key]))
            else:
                bad.append('%s %s (line %d): `%s` sizes from one edge of getDisplayMetrics() in an activity that is locked to %s and survives a rotation: use Math.max(dm.widthPixels, dm.heightPixels) (the long edge), or add `%s %s  reason` to tools\\lint\\android_width_allow.txt' % (fn, method, line, stmt, ori, fn, method))
    for key in allow:
        if key not in used and key[0][:-5] in act and key[0] in javas:
            bad.append('android_width_allow.txt lists %s %s but it has no one-edge statement now: remove the row' % key)
    return lines, bad


def planted():
    man = ('<manifest xmlns:android="http://schemas.android.com/apk/res/android"><application>'
           '<activity android:name=".LockedA" android:screenOrientation="sensorLandscape" android:configChanges="orientation|screenSize|density"/>'
           '<activity android:name=".FreeB" android:screenOrientation="fullUser" android:configChanges="orientation|screenSize"/>'
           '<activity android:name=".RebuiltC" android:screenOrientation="sensorLandscape" android:configChanges="density"/>'
           '</application></manifest>')
    one = 'class %s { void show() { android.util.DisplayMetrics dm = getResources().getDisplayMetrics();\n int w = (int) (dm.widthPixels * 0.6f);\n } }'
    both = 'class %s { void show() { android.util.DisplayMetrics dm = getResources().getDisplayMetrics();\n int w = (int) (Math.max(dm.widthPixels, dm.heightPixels) * 0.6f);\n } }'
    height = 'class %s { void show() { int h = getResources().getDisplayMetrics().heightPixels; } }'
    commented = 'class %s { void show() { // dm.widthPixels alone would be wrong here\n } }'
    return [
        ('width alone in a locked, rotation-surviving activity', man, {'LockedA.java': one % 'LockedA'}, True),
        ('height alone in the same', man, {'LockedA.java': height % 'LockedA'}, True),
        ('Math.max of both edges passes', man, {'LockedA.java': both % 'LockedA'}, False),
        ('width alone in an unlocked activity (fullUser) passes', man, {'FreeB.java': one % 'FreeB'}, False),
        ('width alone in an activity that is rebuilt on rotation (no screenSize) passes', man, {'RebuiltC.java': one % 'RebuiltC'}, False),
        ('a comment naming the edge passes', man, {'LockedA.java': commented % 'LockedA'}, False),
    ]


def run(root):
    man_path = os.path.join(root, 'android', 'AndroidManifest.xml')
    jdir = os.path.join(root, 'android', 'java')
    if not os.path.isfile(man_path) or not os.path.isdir(jdir):
        print('could not read android\\AndroidManifest.xml / android\\java under %s' % root)
        return None
    javas = {os.path.basename(p): open(p, encoding='utf-8', errors='replace').read() for p in glob.glob(os.path.join(jdir, '**', '*.java'), recursive=True)}
    lines, bad = judge(open(man_path, encoding='utf-8').read(), javas, read_allow())
    for ln in lines:
        print(ln)
    n = 0
    for ln in bad:
        print('FAIL: ' + ln)
        n += 1
    for name, man, jv, fire in planted():
        _, b = judge(man, jv, {})
        ok = bool(b) == fire
        print('%s twin `%s`: %s' % ('ok  ' if ok else 'FAIL', name, 'fired' if b else 'did not fire'))
        n += 0 if ok else 1
    # the real GameActivity with the SHADERBAR review's fix undone must fire
    ga = javas.get('GameActivity.java')
    if ga is not None:
        undone = ga.replace('Math.max(dm.widthPixels, dm.heightPixels)', 'dm.widthPixels', 1)
        if undone == ga:
            print('FAIL: twin `the review fix undone`: the SHADERBAR line is gone (Math.max(dm.widthPixels, dm.heightPixels)): fix the twin')
            n += 1
        else:
            j2 = dict(javas)
            j2['GameActivity.java'] = undone
            _, b = judge(open(man_path, encoding='utf-8').read(), j2, read_allow())
            fired = any('startPrecompileWatch' in x for x in b)
            print('%s twin `GameActivity with the SHADERBAR review fix undone`: %s' % ('ok  ' if fired else 'FAIL', 'fired' if fired else 'did not fire'))
            n += 0 if fired else 1
    return n


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
    a = ap.parse_args()
    n = run(os.path.abspath(a.root))
    if n is None:
        return 2
    print('android_width_lint: %s' % ('FAIL (%d)' % n if n else 'ok'))
    return 1 if n else 0


if __name__ == '__main__':
    sys.exit(main())
