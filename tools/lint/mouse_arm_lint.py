#!/usr/bin/env python3
r"""S111 ARMSRC2 / ARMATOMIC: what a mouse step spends later is armed as ONE word that carries who armed it, and a step drops only the word it read.

  py -I tools\lint\mouse_arm_lint.py [--root DIR] [--selftest]

Why (S111 MOUSEVERBS review; ARMSRC2 review R1 / R2): the listener (UI thread) arms a target / a click / wheel notches / a header press / a back; the
per-frame step (game thread) spends it. While an input script runs the step drops what the OS mouse armed (a leftover from before the script) and acts
on what the script's own mouse verbs armed. ARMSRC2 kept the source in a separate stamp written before the word: a step could read the script's new
stamp with the OS word still there and act on the OS leftover for a tick (R1), and the steps that read the stamp then cleared their fields whatever
they held by then lost a script arm written in between (R2). Since ARMATOMIC the source is part of the word (src\mouse_ask.h: AskCell, KeyedCell,
CountCell; the value and its source in one store, read in one load) and the drop is mouse_ask::Unheld / ClearIf (only the word read). No compile
error and no unit failure catches a group that goes back to the old forms; this lint does.

The rules, over src\mouse_*.h (comments blanked; mouse_ask.h defines the words and is not a caller), each a finding:
  stamp     a separate source stamp beside a word: `ArmSource`, a `<name>_src` field, a `.Stamp(` call (the source goes IN the word).
  raw       an armed field written outside a mouse_ask word: `<x>.target / target_row / target_col / target_list / select / after / direct /
            page_target / page_nodes / direct_nodes / wheel / back` assigned (`=`, `+=`, `-=`) or stored / exchanged / fetch_add-ed. `h.<field>`
            (the hit test's result struct UiHit, never armed state) is not armed state.
  literal   an arm that names its source as a literal `Src::kOs` / `Src::kScript` (outside src\mouse_script_core.h, where ArmedBy maps the event's
            mark): an arm carries mouse_script::ArmedBy() (the event being delivered) or the `.src` of a word it read.
  clear     a source read (`.scripted()`, a `StepHolds(` / `Holds(` call) whose statement or block then clears a word whole (`.Clear()`, or a raw
            store): the R2 form; the drop is ClearIf on the word read, or mouse_ask::Unheld.
Every run also feeds planted twins (synthetic texts; the real tree with an arm's ArmedBy() turned into a literal source, and with a clear after a source
read inserted after its first Unheld) and requires each to fire. Exit 0 = pass, 1 = a finding (or a twin that did not fire), 2 = src missing. 0 game runs."""
import argparse
import glob
import os
import re
import sys

FIELDS = r'(?:target_row|target_col|target_list|target|select|after|direct_nodes|direct|page_target|page_nodes|wheel|back)\b'
STAMP = re.compile(r'\bArmSource\b|\b\w+_src\b|\.\s*Stamp\s*\(')
RAW = re.compile(r'(?:\.|->)\s*' + FIELDS + r'\s*(?:=(?!=)|[-+]=|\.\s*(?:store|exchange|fetch_add|fetch_sub|compare_exchange_\w+)\s*\()')
LITERAL = re.compile(r'\bSrc\s*::\s*k(?:Os|Script)\b')
SOURCE_READ = re.compile(r'\.\s*scripted\s*\(\s*\)|\b(?:StepHolds|Holds)\s*\(')
WHOLE_CLEAR = re.compile(r'\.\s*Clear\s*\(\s*\)')
RECEIVER = re.compile(r'(\w+)\s*$')


def blank_comments(t):
    def blank(m):
        return re.sub(r'[^\n]', ' ', m.group(0))
    return re.sub(r'//[^\n]*|/\*.*?\*/', blank, t, flags=re.S)


def _raw_writes(text):
    """[match] of the raw writes in `text`, the hit result struct `h.` left out."""
    out = []
    for m in RAW.finditer(text):
        r = RECEIVER.search(text[:m.start()])
        if r and r.group(1) == 'h':
            continue
        out.append(m)
    return out


def _region_end(t, start):
    """The end of the statement (its `;`) or block (its matching `}`) the source read at `start` governs."""
    depth, i, n = 0, start, len(t)
    while i < n:
        ch = t[i]
        if ch in '([':
            depth += 1
        elif ch in ')]':
            depth -= 1
        elif ch == ';' and depth <= 0:
            return i + 1
        elif ch == '{' and depth <= 0:
            b = 0
            while i < n:
                if t[i] == '{':
                    b += 1
                elif t[i] == '}':
                    b -= 1
                    if b == 0:
                        return i + 1
                i += 1
            return n
        i += 1
    return n


def judge(files):
    """[finding] for {path: text}."""
    bad = []
    for path in sorted(files):
        t = blank_comments(files[path])
        lines = t.split('\n')
        starts = [0]
        for ln in lines:
            starts.append(starts[-1] + len(ln) + 1)
        line_of = lambda pos: next(k for k in range(len(lines)) if starts[k + 1] > pos)
        base = os.path.basename(path)
        for i, line in enumerate(lines):
            if STAMP.search(line):
                bad.append('%s:%d: stamp: a separate source stamp beside an armed word (the source goes IN the word, src\\mouse_ask.h): %s' %
                           (path, i + 1, line.strip()))
            if _raw_writes(line):
                bad.append('%s:%d: raw: an armed field written outside a mouse_ask word (no source in the word, no drop-if-unchanged): %s' %
                           (path, i + 1, line.strip()))
            if base != 'mouse_script_core.h' and LITERAL.search(line):
                bad.append('%s:%d: literal: an arm names its source as a literal (use mouse_script::ArmedBy() or the .src of a word read): %s' %
                           (path, i + 1, line.strip()))
        seen = set()
        for m in SOURCE_READ.finditer(t):
            k = line_of(m.start())
            if k in seen:
                continue
            region = t[m.start():_region_end(t, m.start())]
            if WHOLE_CLEAR.search(region) or _raw_writes(region):
                seen.add(k)
                bad.append('%s:%d: clear: a source read, then the word cleared whole (drop only the word read: ClearIf / mouse_ask::Unheld): %s' %
                           (path, k + 1, lines[k].strip()))
    return bad


def load(root):
    files = {}
    for p in sorted(glob.glob(os.path.join(root, 'src', 'mouse_*.h'))):
        if os.path.basename(p) == 'mouse_ask.h':
            continue
        with open(p, encoding='utf-8', errors='replace') as f:
            files[os.path.relpath(p, root).replace('\\', '/')] = f.read()
    return files


PLANTS = [
    ('a separate stamp beside a word (ARMSRC2)', 's.ask_src.Stamp();\ns.ask.Click(item, mouse_script::ArmedBy());\n', 1),
    ('an ArmSource member', 'mouse_script::ArmSource ask_src, wheel_src;\n', 1),
    ('a stamp taken from another group', 'a.target_src.From(a.wheel_src);\n', 1),
    ('a stamp inside a hover', 'if (!s.ask.Aim(item, [&s] { s.ask_src.Stamp(); })) return;\n', 1),
    ('a target written raw', 'g.target_row = row, g.target_col = col;\n', 1),
    ('a raw wheel', 'S().wheel.fetch_add(n);\n', 1),
    ('a raw wheel step', 'a.wheel -= dir;\n', 1),
    ('a raw back', 'S().c.back = true;\n', 1),
    ('raw clears', 'sl.target = -1;\nsl.select = false;\n', 2),
    ('a hit result is not armed state', 'return h.direct = kPadLb, true;\nreturn h.item = i, h.after = kPadLeft, true;\n', 0),
    ('a read is not a write', 'if (a.ask.Load().target == 3 && s.back.Load().n == 1 && S().back_until.load()) {}\n', 0),
    ('the source as a literal', 'g.ask.Click(cell, mouse_ask::Src::kOs);\n', 1),
    ('the event\'s source, a word\'s own source', 'g.ask.Click(cell, mouse_script::ArmedBy());\na.ask.Aim(edge, wheel.src);\n', 0),
    ('R2: a source read, then the group cleared whole',
     'if (!SmartMenu() || StepHolds(g.ask.Load().scripted()) || InMatch()) {\n  g.ask.Clear();\n  return;\n}\n', 1),
    ('R2 as ARMSRC2 built it', 'if (StepHolds(u.target_src)) u.target = -1, u.after = 0;\n', 3),
    ('a clear after scripted()', 'if (const mouse_ask::Ask a = s.ask.Load(); StepHolds(a.scripted())) s.ask.Clear();\n', 1),
    ('a drop of only the word read', 'if (const mouse_ask::Ask a = s.ask.Load(); StepHolds(a.scripted())) s.ask.ClearIf(a);\n', 0),
    ('Unheld, then a drop of the word read',
     'const mouse_ask::Ask ask = mouse_ask::Unheld(g.ask, StepHolds).value;\nif (!SmartMenu() || InMatch()) {\n  g.ask.ClearIf(ask);\n  return;\n}\n', 0),
    ('a clear with no source read', 'if (InMatch()) {\n  u.item.Clear(), u.direct.Clear();\n  return;\n}\n', 0),
    ('a source check that only returns',
     'if (!list || StepHolds(ask.scripted()) || InMatch()) {\n  done = true;\n  return 0;\n}\ns.ask.Clear();\n', 0),
    ('a comment is not code', '// s.ask_src.Stamp(); g.target = 1; if (StepHolds(x)) s.ask.Clear(); Src::kOs\n', 0),
]

ARMED_BY = 'mouse_script::ArmedBy()'


def selftest(files):
    """The planted twins: each synthetic text gives the expected number of findings; the real tree with an arm's source turned into a literal,
    and with a clear after a source read put after its first Unheld, fires for every file that has one. [message] of every twin that did not."""
    out = []
    for what, text, want in PLANTS:
        got = len(judge({'plant.h': text}))
        if got != want:
            out.append('twin "%s": %d finding(s), expected %d' % (what, got, want))
    n_arm = 0
    for p, t in sorted(files.items()):
        if ARMED_BY in blank_comments(t):
            n_arm += 1
            if not judge({p: t.replace(ARMED_BY, 'mouse_ask::Src::kOs', 1)}):
                out.append('twin: %s with its first ArmedBy() as a literal source gave no finding' % p)
        lines = t.split('\n')
        at = next((k for k, ln in enumerate(lines) if 'mouse_ask::Unheld(' in ln and not ln.lstrip().startswith('//')), None)
        if at is not None:
            planted = '\n'.join(lines[:at + 1] + ['  if (StepHolds(true)) twin.ask.Clear();'] + lines[at + 1:])
            if not judge({p: planted}):
                out.append('twin: %s with a clear after a source read below its first Unheld gave no finding' % p)
    if n_arm < 3:
        out.append('twin: only %d src\\mouse_*.h files arm with ArmedBy() (expected the menu, the pause and the question cores)' % n_arm)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    ap.add_argument('--selftest', action='store_true', help='only the planted twins')
    a = ap.parse_args()
    if not os.path.isdir(os.path.join(a.root, 'src')):
        print('mouse_arm_lint: no src folder under %s' % a.root)
        return 2
    files = load(a.root)
    bad = [] if a.selftest else judge(files)
    bad += selftest(files)
    if bad:
        print('mouse_arm_lint: FAIL')
        for b in bad:
            print('  ' + b)
        return 1
    print('mouse_arm_lint: PASS (%d files: every armed word carries its source, every drop takes only the word read; %d planted twins fire)' %
          (len(files), len(PLANTS)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
