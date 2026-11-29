#!/usr/bin/env python3
r"""S111 SLOTLINTS (Jarrod's tooling plan item 6a): every end state the phone's shader precompile can reach is handled by the launcher, and every end that writes
no stamp is NAMED here with its reason.

  py -I tools\lint\precompile_end_lint.py [--root DIR]

Why: the precompile runs in the game's process (android\java\...\GameActivity.java); it ends by writing precompile_return.txt (writePrecompileReturn: the state the
activity read from the progress file, or "cancelled" when the player leaves), and the launcher (src\launcher_mobile\mobile_main.cpp ResumeAfterPrecompile) reads
that marker, writes the stamp (WriteStamp) and goes on. The stamp is what keeps the next PLAY from running the compile again. An end that writes NO stamp restarts
the compile at the next PLAY (docs\research\s111\ANDBLACK.md: a black boot that was the compile starting over). So:
  * the ends are read from the Java: every literal given to writePrecompileReturn( / endPrecompile( and every state pollPrecompile ends on; plus `died` (no marker:
    the game's process was killed; the launcher sees an empty state);
  * each end must reach a launcher branch (a named `state == "X"` / `state.empty()` branch, or the final else), and the branch is stamped when it calls WriteStamp(;
  * an unstamped end must be in KNOWN_UNSTAMPED below with its reason (the one today: cancelled). A NEW unstamped end, an end no branch handles, or a KNOWN row that
    is stamped now (stale) is a finding.
Every run also feeds planted twins (the real texts with a state added / a stamp dropped / a stamp given) and requires each to fire; one control must NOT fire.
Exit 0 = pass, 1 = a finding (or a twin that did not fire), 2 = a source missing or unreadable. 0 game runs."""
import argparse
import os
import re
import sys

JAVA = 'android/java/io/github/jarrodfeng/wwe2k14/GameActivity.java'
CPP = 'src/launcher_mobile/mobile_main.cpp'
FUNC = 'ResumeAfterPrecompile'

# end state -> why it writes no stamp (a known, named case: reported, not a failure)
KNOWN_UNSTAMPED = {
    'cancelled': 'the player left the precompile (Back, or the game asked for the launcher): the game it was for starts once without it and no stamp is written, so the '
                 'next PLAY runs the whole compile again from the start (ANDBLACK: that restart was the black boot)',
}


def strip_comments(t):
    """The text with // and /* */ comments blanked (newlines kept); string literals are left whole (a `//` inside one is not a comment)."""
    out, i, n = [], 0, len(t)
    while i < n:
        c = t[i]
        if c == '"':
            j = i + 1
            while j < n and t[j] != '"' and t[j] != '\n':
                j += 2 if t[j] == '\\' else 1
            out.append(t[i:j + 1])
            i = j + 1
        elif t.startswith('//', i):
            j = t.find('\n', i)
            j = n if j < 0 else j
            i = j
        elif t.startswith('/*', i):
            j = t.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', t[i:j]))
            i = j
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def block_at(t, open_idx):
    """The text of the {...} block whose `{` is at open_idx (braces inside string literals are skipped), and the index after its `}`."""
    depth, i, n = 0, open_idx, len(t)
    while i < n:
        c = t[i]
        if c == '"':
            i += 1
            while i < n and t[i] != '"':
                i += 2 if t[i] == '\\' else 1
        elif c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0:
                return t[open_idx + 1:i], i + 1
        i += 1
    return None, n


def java_method(t, name):
    m = re.search(r'\b%s\s*\([^;{)]*\)\s*\{' % re.escape(name), t)
    if not m:
        return None
    body, _ = block_at(t, m.end() - 1)
    return body


def java_ends(java):
    """{state: where} the activity can end the precompile with."""
    t = strip_comments(java)
    ends = {}
    for m in re.finditer(r'writePrecompileReturn\(\s*"([^"]*)"\s*\)', t):
        ends.setdefault(m.group(1), 'writePrecompileReturn')
    for m in re.finditer(r'endPrecompile\(([^;{}]*)\)\s*;', t):
        for lit in re.findall(r'"([^"]*)"', m.group(1)):
            ends.setdefault(lit, 'endPrecompile')
    poll = java_method(t, 'pollPrecompile')
    if poll is not None:
        for m in re.finditer(r'if\s*\(((?:[^(){}]|\([^()]*\))*)\)\s*\{', poll):
            blk, _ = block_at(poll, m.end() - 1)
            if blk and 'endPrecompile(' in blk:
                for lit in re.findall(r'\.equals\(\s*"([^"]*)"\s*\)', m.group(1)):
                    ends.setdefault(lit, 'pollPrecompile')
    return ends


def launcher_branches(cpp):
    """-> ({state or '' (state.empty()): stamped bool}, default stamped bool or None) read from the if / else-if / else chain of ResumeAfterPrecompile."""
    t = strip_comments(cpp)
    m = re.search(r'\bvoid\s+%s\s*\(\s*\)\s*\{' % FUNC, t)
    if not m:
        return None, None
    body, _ = block_at(t, m.end() - 1)
    chain = re.search(r'if\s*\(\s*state\s*==\s*"[^"]*"\s*\)\s*\{', body)
    if not chain:
        return {}, None
    named, default, i = {}, None, chain.start()
    while True:
        h = re.compile(r'(?:else\s+)?if\s*\(((?:[^()]|\([^()]*\))*)\)\s*\{').match(body, i)
        if h:
            blk, i = block_at(body, h.end() - 1)
            cond = h.group(1).strip()
            lit = re.match(r'^state\s*==\s*"([^"]*)"$', cond)
            if lit:
                named[lit.group(1)] = 'WriteStamp(' in blk
            elif re.match(r'^state\.empty\(\)$', cond):
                named[''] = 'WriteStamp(' in blk
            else:
                named['?' + cond] = 'WriteStamp(' in blk
            while i < len(body) and body[i].isspace():
                i += 1
            continue
        e = re.compile(r'else\s*\{').match(body, i)
        if e:
            blk, i = block_at(body, e.end() - 1)
            default = 'WriteStamp(' in blk
        break
    return named, default


def judge(java, cpp, known=None):
    """-> (report lines, findings). One line per end state."""
    known = KNOWN_UNSTAMPED if known is None else known
    ends = java_ends(java)
    named, default = launcher_branches(cpp)
    lines, bad = [], []
    if not ends:
        return lines, ['no end state read from GameActivity.java (pollPrecompile / writePrecompileReturn / endPrecompile changed shape: this lint cannot judge)']
    if named is None:
        return lines, ['%s not found in mobile_main.cpp: this lint cannot judge' % FUNC]
    for odd in [k for k in named if k.startswith('?')]:
        bad.append('launcher branch `if (%s)` in %s is not a state test this lint reads' % (odd[1:], FUNC))
    states = dict(ends)
    states.setdefault('', 'no marker: the game process died (killed by Android or crashed)')
    unstamped = []
    for st in sorted(states, key=lambda s: (s == '', s)):
        label = st or 'died'
        if st in named:
            stamped, via = named[st], 'its own branch'
        elif default is not None:
            stamped, via = default, 'the final else'
        else:
            bad.append('end state %s (%s) reaches no launcher branch: not named in %s and there is no final else' % (label, states[st], FUNC))
            continue
        lines.append('end %-9s %-9s via %s  [%s]' % (label, 'stamped' if stamped else 'NO STAMP', via, states[st]))
        if not stamped:
            unstamped.append(label)
    for st in unstamped:
        if st not in known:
            bad.append('end state %s writes NO stamp and is not a known case: the next PLAY would run the whole compile again (ANDBLACK); stamp it in %s or add it to KNOWN_UNSTAMPED with the reason' % (st, FUNC))
        else:
            lines.append('known unstamped: %s: %s' % (st, known[st]))
    for st in known:
        if st not in unstamped:
            bad.append('KNOWN_UNSTAMPED lists %s but it is stamped (or not an end any more): remove the row' % st)
    return lines, bad


def twins(java, cpp):
    """The planted twins: (name, java, cpp, must_fire, needle in the finding)."""
    out = []

    def plant(name, j, c, fire, needle):
        out.append((name, j, c, fire, needle))

    jt = java.replace('writePrecompileReturn(state);', 'writePrecompileReturn(state);\n        writePrecompileReturn("stalled");', 1)
    ct_toast = cpp.replace('} else if (state.empty()) {', '} else if (state == "stalled") {\n      ShowToast("x", 1000);\n    } else if (state.empty()) {', 1)
    plant('new unstamped state `stalled`', jt, ct_toast, True, 'stalled')
    plant('control: a new state the final else stamps does not fire', jt, cpp, False, None)
    ct_nodie = re.sub(r'(else if \(state\.empty\(\)\) \{.*?)WriteStamp\("failed"\);', r'\1', cpp, count=1, flags=re.S)
    plant('the died branch loses its stamp', java, ct_nodie, True, 'died')
    ct_cancel = cpp.replace('if (state == "cancelled") {', 'if (state == "cancelled") {\n      WriteStamp("failed");', 1)
    plant('cancelled gets a stamp: the known row is stale', java, ct_cancel, True, 'KNOWN_UNSTAMPED')
    ct_nodef = re.sub(r'\} else \{\s*WriteStamp\(state == "done"', '} else if (state == "done") {\n      WriteStamp(state == "done"', cpp, count=1)
    plant('no final else: a state nothing names', jt, ct_nodef, True, 'stalled')
    return out


def run(java, cpp):
    lines, bad = judge(java, cpp)
    for ln in lines:
        print(ln)
    nbad = 0
    for ln in bad:
        print('FAIL: ' + ln)
        nbad += 1
    for name, j, c, fire, needle in twins(java, cpp):
        if (j, c) == (java, cpp):
            print('FAIL: twin `%s`: could not be planted (the text it edits changed): fix the twin' % name)
            nbad += 1
            continue
        _, b = judge(j, c)
        hit = any(needle in x for x in b) if needle else bool(b)
        ok = hit if fire else not b
        print('%s twin `%s`: %s' % ('ok  ' if ok else 'FAIL', name, ('fired' if b else 'did not fire') + ((': ' + b[0][:110]) if b and fire else '')))
        nbad += 0 if ok else 1
    return nbad


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
    a = ap.parse_args()
    try:
        java = open(os.path.join(a.root, JAVA), encoding='utf-8', errors='replace').read()
        cpp = open(os.path.join(a.root, CPP), encoding='utf-8', errors='replace').read()
    except OSError as e:
        print('could not read: %s' % e)
        return 2
    n = run(java, cpp)
    print('precompile_end_lint: %s' % ('FAIL (%d)' % n if n else 'ok'))
    return 1 if n else 0


if __name__ == '__main__':
    sys.exit(main())
