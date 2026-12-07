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

The rules, over src\mouse_*.h, the family hooks' SDK files src\mouse_rules\*_sdk.h (S114 CLEANUP: a family hook keeps its own cross-thread
pending values; PAINTPICK's `w.wheel += detents` was the raw form) and src\touch_*.h (comments blanked; mouse_ask.h defines the words and is
not a caller), each a finding:
  stamp     a separate source stamp beside a word: `ArmSource`, a `<name>_src` field, a `.Stamp(` call (the source goes IN the word).
  raw       an armed field written outside a mouse_ask word: `<x>.target / target_row / target_col / target_list / select / after / direct /
            page_target / page_nodes / direct_nodes / wheel / back` assigned (`=`, `+=`, `-=`) or stored / exchanged / fetch_add-ed. `h.<field>`
            (the hit test's result struct UiHit, never armed state) is not armed state.
  literal   an arm that names its source as a literal `Src::kOs` / `Src::kScript` (outside src\mouse_script_core.h, where ArmedBy maps the event's
            mark): an arm carries mouse_script::ArmedBy() (the event being delivered) or the `.src` of a word it read.
  clear     a source read (`.scripted()`, a `StepHolds(` / `Holds(` call) whose statement or block then clears a word whole (`.Clear()`, or a raw
            store): the R2 form; the drop is ClearIf on the word read, or mouse_ask::Unheld.
  cross     (S114 ARMSERIAL; by what the code DOES, never by a field's name) over the family hooks' SDK files, src\touch_*.h and the cores in
            CROSS_CORES: a `std::atomic` (a struct member or a namespace-scope variable) stored by a UI-thread function and read or stored by a
            game-thread one. The game thread is a press step (a `bool& done` parameter, or a function whose address an `Arm(` call takes), a fill
            hook (a `PPCContext&` parameter, or a function named OnFill: mouse_press / mouse_creation's fill contract), a REX_HOOK body (the
            game's own call) and every function they call, IN ANY scanned file (S114 ARMCORES: a call `ns::F(` or `alias::F(` goes to F of the
            files whose namespace is ns, an unqualified one to F of the same file or the same namespace; so touch_tap.h Filter is the game's
            through the press sinks of mouse_press.h / mouse_pause.h / mouse_question.h, mouse_caa.h NoteTick through mouse_menu.h's tick hook).
            A store in an install-time function (one named Install, ReXApp's install contract, or one that only install-time functions call)
            fills a table before any arm, never an arm (touch_tap.h `direct`). Every other function is the UI thread's, and a game-thread
            function that a UI-thread one calls too stores for both (mouse_caa ResetWalk: called by the tick and by the hover). A store or a use through
            a local or a parameter DECLARED with another type is not the atomic's (S114 ARMCORES: `ListKey k; k.menu = ..` and `Hit h; h.kind
            = ..` share a member name with a State's atomic), and a store through a range-for alias of the member (`for (auto& d : g.direct)
            d.store(..)`) is one. A function-local `static std::atomic` returned by reference is one too (its uses: the calls of its
            function and the references bound to them, in any scanned file; mouse_caa_wheel.h WheelNotches, S114 ARMCORES review). Such a value is outside a mouse_ask word: no source, no serial, a drop that can take a newer arm; it goes in
            ONE AskCell / CountCell word armed with ArmedBy(), the step reading it once and dropping only the word it read (src\mouse_ask.h),
            and a per-arm counter restart reads the word's serial or mouse_press::Serial() (no `fresh` flag). A game -> UI note (stored on the
            game thread only) is no finding. src\mouse_menu.h and src\mouse_press.h are read for their calls, not yet judged (their own lanes:
            docs\research\s114\ARMSERIAL.md lists their atomics).
Every run also feeds planted twins (synthetic texts; the real tree with an arm's ArmedBy() turned into a literal source, and with a clear after a source
read inserted after its first Unheld, and each src\mouse_rules\*_sdk.h with PAINTPICK's raw wheel store appended, and with a UI-stored atomic its own
appended step reads) and requires each to fire. Exit 0 = pass, 1 = a finding (or a twin that did not fire), 2 = src missing. 0 game runs."""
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


# ---- cross (S114 ARMSERIAL): the threads of a file's functions and the atomics they store / read
FUNC_HEAD = re.compile(r'\b(\w+)\s*\(((?:[^()]|\([^()]*\))*)\)\s*(?:const\s*)?(?:noexcept\s*)?(?:->\s*[\w:<>&*\s]+?)?\s*$')
NOT_FUNC = {'if', 'for', 'while', 'switch', 'catch', 'return', 'sizeof', 'decltype', 'requires', 'alignas'}
AGGREGATE_HEAD = re.compile(r'\b(?:struct|class|union)\b[^()]*$')
GAME_PARAMS = re.compile(r'\bbool\s*&\s*done\b|\bPPCContext\s*&')
ARM_CALL = re.compile(r'\bArm\s*\(')
ADDRESS = re.compile(r'&\s*(?:\w+\s*::\s*)*(\w+)')
CALL = re.compile(r'\b(\w+)\s*\(')
STORE_AFTER = re.compile(r'\s*(?:\[[^\]]*\]\s*)?(?:=(?!=)|[-+*/|&^]=|\+\+|--|\.\s*(?:store|exchange|fetch_\w+|compare_exchange_\w+)\s*\()')
STORE_BEFORE = re.compile(r'(?:\+\+|--)\s*(?:[\w\[\]]+\s*(?:\.|->)\s*)*$')


def _match_brace(t, i):
    d = 0
    while i < len(t):
        if t[i] == '{':
            d += 1
        elif t[i] == '}':
            d -= 1
            if d == 0:
                return i
        i += 1
    return len(t)


def _blocks(t):
    """[(kind, name, params, open, close)] of every brace block: kind 'func' (a function body; nested ones are its lambdas / blocks and
    are not listed), 'agg' (a struct / class / union body) or 'other' (a namespace, an initialiser)."""
    out = []

    def walk(lo, hi, in_func):
        i = lo
        while i < hi:
            if t[i] != '{':
                i += 1
                continue
            j = max(t.rfind(';', lo, i), t.rfind('}', lo, i), t.rfind('{', lo, i))
            head = t[j + 1:i]
            close = _match_brace(t, i)
            m = None if in_func else FUNC_HEAD.search(head)
            if m and m.group(1) not in NOT_FUNC:
                out.append(('func', m.group(1), m.group(2), i, close))
                i = close + 1
                continue
            kind = 'agg' if not in_func and AGGREGATE_HEAD.search(head) else 'other'
            out.append((kind, '', '', i, close))
            walk(i + 1, close, in_func)
            i = close + 1

    walk(0, len(t), False)
    return out


def _atomics(t, blocks):
    """[(name, member, agg, decl_start, decl_end)]: each std::atomic declared at namespace scope or as a struct member (a function's own
    locals are its own); agg = the name of the struct / class that holds a member ('' at namespace scope)."""
    out = []
    for m in re.finditer(r'\bstd\s*::\s*(?:array\s*<\s*std\s*::\s*)?atomic\s*<', t):
        if any(k == 'func' and o < m.start() < c for k, _, _, o, c in blocks):
            continue
        end = t.find(';', m.start())
        stmt = t[m.start():end]
        depth, k = 0, 0
        while k < len(stmt):  # past the type's template arguments (a std::array's too)
            if stmt[k] == '<':
                depth += 1
            elif stmt[k] == '>':
                depth -= 1
                if depth == 0:
                    break
            k += 1
        rest = re.sub(r'\{[^{}]*\}', '', stmt[k + 1:])
        rest = re.sub(r'=.*', '', rest, flags=re.S)
        if rest.lstrip().startswith(('&', '(', '*')):
            continue  # a reference / function / pointer declaration, not a variable of the struct
        inner = [b for b in blocks if b[3] < m.start() < b[4]]
        holder = max(inner, key=lambda b: b[3]) if inner else None
        member = holder is not None and holder[0] == 'agg'
        agg = ''
        if member:
            an = AGG_NAME.search(t, max(0, holder[3] - 200), holder[3])
            agg = an.group(1) if an else ''
        for part in rest.split(','):
            nm = re.match(r'\s*(\w+)', part)
            if nm:
                out.append((nm.group(1), member, agg, m.start(), end))
    return out


# S114 ARMCORES: the threads are found over ALL scanned files (a call crosses files by its namespace)
NAMESPACE = re.compile(r'\bnamespace\s+([\w:]+)\s*\{')
NS_ALIAS = re.compile(r'\bnamespace\s+(\w+)\s*=\s*(?:::\s*)?([\w:]+)\s*;')
QCALL = re.compile(r'((?:\w+\s*::\s*)*)(\w+)\s*\(')
HOOK_BODY = re.compile(r'^REX_\w*HOOK\w*$')
AGG_NAME = re.compile(r'\b(?:struct|class|union)\s+(\w+)[^{};]*$')
# words that stand before a name without declaring its type (`return k;`, `else h = ..`)
NOT_TYPE = {'return', 'else', 'case', 'do', 'goto', 'throw', 'delete', 'new', 'const', 'static', 'inline', 'constexpr', 'volatile',
            'typename', 'co_return', 'using', 'namespace', 'struct', 'class', 'union', 'enum', 'sizeof', 'decltype'}


class Program:
    """The scanned files' functions (by namespace), the calls between them, and which run on the game thread / only at install."""

    def __init__(self, texts):
        self.texts = texts  # {path: comment-blanked text}
        self.blocks, self.funcs, self.alias = {}, {}, {}
        for p, t in texts.items():
            blocks = _blocks(t)
            self.blocks[p] = blocks
            spaces = [(m.group(1).split('::')[-1], m.end() - 1, _match_brace(t, m.end() - 1)) for m in NAMESPACE.finditer(t)]
            fs = []
            for b in blocks:
                if b[0] != 'func':
                    continue
                inner = [s for s in spaces if s[1] < b[3] < s[2]]
                fs.append((b[1], b[2], b[3], b[4], max(inner, key=lambda s: s[1])[0] if inner else ''))
            self.funcs[p] = fs
            self.alias[p] = {m.group(1): m.group(2).split('::')[-1] for m in NS_ALIAS.finditer(t)}
        self.by_name = {}
        for p, fs in self.funcs.items():
            for f in fs:
                self.by_name.setdefault(f[0], []).append((p, f))
        self.calls, callers = {}, {}
        for p, fs in self.funcs.items():
            t = texts[p]
            for f in fs:
                out = set()
                for m in QCALL.finditer(t, f[2], f[3]):
                    out.update(self._resolve(p, f, [q for q in re.split(r'\s*::\s*', m.group(1).strip()) if q], m.group(2)))
                self.calls[(p, f[2])] = out
                for c in out:
                    callers.setdefault(c, set()).add((p, f[2]))
        roots = set()
        for p, fs in self.funcs.items():
            t = texts[p]
            armed = set()
            for m in ARM_CALL.finditer(t):
                armed.update(ADDRESS.findall(t[m.end():_region_end(t, m.end())]))
            roots |= {(p, f[2]) for f in fs if GAME_PARAMS.search(f[1]) or f[0] == 'OnFill' or f[0] in armed or HOOK_BODY.match(f[0])}
        self.game = self._closure(roots)
        install = {(p, f[2]) for p, fs in self.funcs.items() for f in fs if f[0] == 'Install'}
        self.callers = callers
        grew = True
        while grew:
            grew = False
            for k, who in callers.items():
                if k not in install and k not in self.game and who and who <= install:
                    install.add(k)
                    grew = True
        self.install = install
        # a game-thread function that a UI-thread one calls too runs on both: its stores are the UI thread's as well (S114 ARMCORES:
        # mouse_caa ResetWalk, called by the tick and by the hover's Aim, stored the step's walk memory from the UI thread)
        self.both = {k for k in self.game if any(c not in self.game and c not in install for c in callers.get(k, ()))}

    def _resolve(self, p, f, quals, name):
        """The functions a call `quals::name(` in f of file p reaches: by the qualifier's namespace (an alias resolved), or unqualified
        the same file's or the same namespace's."""
        out = []
        for p2, f2 in self.by_name.get(name, []):
            if quals:
                ns = self.alias[p].get(quals[-1], quals[-1])
                if f2[4] == ns:
                    out.append((p2, f2[2]))
            elif p2 == p or (f[4] and f2[4] == f[4]):
                out.append((p2, f2[2]))
        return out

    def _closure(self, roots):
        seen, todo = set(roots), list(roots)
        while todo:
            for c in self.calls.get(todo.pop(), ()):
                if c not in seen:
                    seen.add(c)
                    todo.append(c)
        return seen


def _other_type(text, f, pos, agg):
    """True when the use at `pos` goes through a local / parameter of f DECLARED with a type that is not the atomic's struct `agg`."""
    r = re.search(r'(\w+)\s*$', text[max(0, pos - 80):pos])
    if not r or not agg:
        return False
    recv = r.group(1)
    scope = f[2] + ' ;' + text[f[3]:pos]
    typ = None
    for d in re.finditer(r'([\w:]+)\s*(?:<[^<>;()]*>)?\s*[&*]?\s*\b' + re.escape(recv) + r'\s*(?=[;=,)\[{(])', scope):
        t = d.group(1).split('::')[-1]
        if t not in NOT_TYPE:
            typ = t
    return typ is not None and typ != 'auto' and typ != agg


def cross(path, text, prog=None):
    """[finding] of the cross rule in one file (comments already blanked); `prog` = the Program of every scanned file (default: this one)."""
    prog = prog or Program({path: text})
    blocks = prog.blocks[path]
    funcs = [b for b in blocks if b[0] == 'func']
    game = {o for p, o in prog.game if p == path}
    install = {o for p, o in prog.install if p == path}
    both = {o for p, o in prog.both if p == path}
    bad = []
    seen = set()
    for name, member, agg, d0, d1 in _atomics(text, blocks):
        if name in seen:
            continue
        use = re.compile((r'(?:\.|->)\s*' if member else r'(?<![\w.>:])') + re.escape(name) + r'\b')
        sites = []  # (start, end of the name, is a store)
        for m in use.finditer(text):
            if d0 <= m.start() <= d1:
                continue
            stored = STORE_AFTER.match(text, m.end()) or STORE_BEFORE.search(text[max(0, m.start() - 60):m.start()])
            sites.append((m.start(), bool(stored)))
        if member:  # a range-for alias of the member (`for (auto& d : g.name)`): its stores in the loop's body are the member's
            for fm in re.finditer(r'\bfor\s*\(\s*(?:const\s+)?auto\s*&\s*(\w+)\s*:[^;{}]*?(?:\.|->)\s*' + re.escape(name) + r'\s*\)', text):
                body_end = _region_end(text, fm.end())
                for am in re.finditer(r'(?<![\w.>:])' + re.escape(fm.group(1)) + r'\b', text[fm.end():body_end]):
                    at = fm.end() + am.start()
                    sites.append((at, bool(STORE_AFTER.match(text, at + len(fm.group(1))))))
        ui_stores, game_uses = [], []
        for at, stored in sites:
            f = next((b for b in funcs if b[3] < at < b[4]), None)
            if f is None or (member and text[at] in '.-' and _other_type(text, f, at, agg)):
                continue
            if f[3] in game:
                game_uses.append(f[1])
            if stored and f[3] not in install and (f[3] not in game or f[3] in both):
                ui_stores.append(f[1])
        if ui_stores and game_uses:
            seen.add(name)
            line = text.count('\n', 0, d0) + 1
            bad.append(_cross_finding(path, line, name, ui_stores, game_uses))
    bad += _cross_accessors(path, text, prog)
    return bad


def _cross_finding(path, line, name, ui_stores, game_uses):
    return ('%s:%d: cross: `%s` is stored on the UI thread (%s) and used on the game thread (%s) outside a mouse_ask word (no source, no '
            'serial, a drop that can take a newer arm): one AskCell / CountCell word armed with ArmedBy(), the step dropping only the word '
            'it read; a per-arm restart reads the word\'s serial or mouse_press::Serial()' %
            (path, line, name, ', '.join(sorted(set(ui_stores))), ', '.join(sorted(set(game_uses)))))


# S114 ARMCORES review: a function-local `static std::atomic` handed out by reference (`std::atomic<T>& F() { static std::atomic<T> n; return
# n; }`, mouse_caa_wheel.h WheelNotches before it became a CountCell) is the same shared value as a member: its uses are the calls `F()`
# (stored when a store follows the call) and the references bound to it (`std::atomic<T>& n = F();`, stored when a store follows `n` in that
# function), in every scanned file.
STATIC_ATOMIC = re.compile(r'\bstatic\s+(?:inline\s+)?std\s*::\s*atomic\s*<')
ATOMIC_REF_RETURN = re.compile(r'\batomic\s*<[^;{}]*>\s*&\s*\w+\s*\($')


def _cross_accessors(path, text, prog):
    bad = []
    for f in [b for b in prog.blocks[path] if b[0] == 'func']:
        body = text[f[3]:f[4]]
        if not STATIC_ATOMIC.search(body):
            continue
        head = text[max(text.rfind(';', 0, f[3]), text.rfind('}', 0, f[3])) + 1:f[3]]
        head = head[:head.rfind(f[1]) + len(f[1])] + '('
        if not ATOMIC_REF_RETURN.search(re.sub(r'\s+', ' ', head)):
            continue
        name = f[1]
        call = re.compile(r'(?<![\w.>:])(?:\w+\s*::\s*)*' + re.escape(name) + r'\s*\(\s*\)')
        ui_stores, game_uses = [], []
        for p, t in prog.texts.items():
            funcs = [b for b in prog.blocks[p] if b[0] == 'func']
            game = {o for q, o in prog.game if q == p}
            install = {o for q, o in prog.install if q == p}
            both = {o for q, o in prog.both if q == p}
            sites = []
            for m in call.finditer(t):
                g = next((b for b in funcs if b[3] < m.start() < b[4]), None)
                if g is None or (p == path and g[3] == f[3]):
                    continue
                sites.append((g, bool(STORE_AFTER.match(t, m.end()))))
                bound = re.search(r'&\s*(\w+)\s*=\s*$', t[max(0, m.start() - 60):m.start()])
                if bound:  # a reference bound to the static: its uses in the rest of this function are the static's
                    for am in re.finditer(r'(?<![\w.>:])' + re.escape(bound.group(1)) + r'\b', t[m.end():g[4]]):
                        sites.append((g, bool(STORE_AFTER.match(t, m.end() + am.end()))))
            for g, stored in sites:
                if g[3] in game:
                    game_uses.append(g[1])
                if stored and g[3] not in install and (g[3] not in game or g[3] in both):
                    ui_stores.append(g[1])
        if ui_stores and game_uses:
            bad.append(_cross_finding(path, text.count('\n', 0, f[3]) + 1, name + '()\'s static', ui_stores, game_uses))
    return bad


# S114 ARMCORES: the cores the cross rule judges (each settled: docs\research\s114\ARMCORES.md); mouse_menu.h and mouse_press.h are their own
# lanes' (read for their calls only)
CROSS_CORES = ('src/mouse_caa.h', 'src/mouse_caa_wheel.h', 'src/mouse_cas.h', 'src/mouse_cas_go.h', 'src/mouse_editor.h', 'src/mouse_pause.h',
               'src/mouse_pause_core.h', 'src/mouse_question.h', 'src/mouse_question_core.h')


def cross_scope(path):
    """The cross rule's files: the family hooks' SDK files, the touch files and CROSS_CORES."""
    return path.startswith('src/mouse_rules/') or os.path.basename(path).startswith('touch_') or path in CROSS_CORES


def judge(files, cross_all=False):
    """[finding] for {path: text}; `cross_all` = the cross rule on every file given (the synthetic twins)."""
    bad = []
    blanked = {p: blank_comments(files[p]) for p in files}
    prog = Program(blanked)  # S114 ARMCORES: the threads over every file given
    for path in sorted(files):
        t = blanked[path]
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
        if cross_all or cross_scope(path):
            bad += cross(path, t, prog)
    return bad


# What is read (S114 CLEANUP): the mouse cores, the family hooks' SDK files (each keeps its own pending values between the UI thread and the
# game thread's step) and the touch files (they ride the same press sink).
SCAN = ('mouse_*.h', os.path.join('mouse_rules', '*_sdk.h'), 'touch_*.h')


def load(root):
    """{rel: text} of every SCAN header; a header's text is its module (header + its <stem>.hooks.cpp, S115 SPLIT-4): the hook bodies there
    (mouse_menu's tick hook calling mouse_caa NoteTick, the family hooks' fills) are the game thread's roots of the cross rule."""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'compile'))
    from module_text import module_text
    files = {}
    for pat in SCAN:
        for p in sorted(glob.glob(os.path.join(root, 'src', pat))):
            if os.path.basename(p) == 'mouse_ask.h':
                continue
            rel = os.path.relpath(p, root).replace('\\', '/')
            files[rel] = module_text(root, rel)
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
    # S114 CLEANUP: the family hooks' forms
    ('PAINTPICK\'s raw wheel and its exchange (a family hook)', 'w.wheel += detents;\nif (const int d = w.wheel.exchange(0)) {}\n', 2),
    ('a family hook\'s target and click stored apart', 'k.target = key;\nk.click = click;\n', 1),
    ('a family wheel as one word', 'w.wheel.Add(detents, mouse_script::ArmedBy(), -kAny, kAny);\nif (const int d = w.wheel.Take().n) {}\n', 0),
    ('a family ask as one word, dropped only as read',
     'k.ask.Click(mouse_ask::Ask{key, click ? 1u : 0u}, mouse_script::ArmedBy());\ndone = k.ask.ClearIf(a);\n', 0),
]

# S114 ARMSERIAL: the cross rule's twins (judged with the cross rule on): the forms the family hooks had, under names the FIELDS list never held
CROSS_PLANTS = [
    ('frontend Ctl: lines stored by the wheel, spent and zeroed by the step',
     'struct Ctl {\n  std::atomic<int> pending{0};\n  std::atomic<bool> fresh{false};\n};\ninline Ctl& C() { static Ctl c; return c; }\n'
     'inline uint32_t CtlStep(uint32_t m, bool& done) {\n  Ctl& c = C();\n  if (c.fresh.exchange(false)) {}\n  c.pending = 0;\n  return 0;\n}\n'
     'inline bool CtlWheel(int d) {\n  Ctl& c = C();\n  c.pending = c.pending.load() + d;\n  c.fresh = true;\n  return true;\n}\n', 2),
    ('cas_misc: a namespace-scope target, the step found by the address Arm takes',
     'inline std::atomic<int> g_tx{0}, g_ty{0};\ninline uint32_t Walk(uint32_t m, bool& d) { return uint32_t(g_tx.load() + g_ty.load()); }\n'
     'inline bool OnDrag(float x, float y) {\n  g_tx.store(int(x)), g_ty.store(int(y));\n  mouse_press::Arm(1u, &Walk);\n  return true;\n}\n', 2),
    ('universe_c: a set read by a CtxStep through a helper it calls',
     'struct Set {\n  std::atomic<uint32_t> page{0};\n  std::atomic<int> row{-1}, value{0};\n};\ninline Set& S() { static Set s; return s; }\n'
     'inline int RowOf() { return S().row.load(); }\n'
     'inline uint32_t AttrStep(PPCContext& ctx, uint8_t* base, uint32_t m, bool& done) { return uint32_t(RowOf()); }\n'
     'inline void Arm(uint32_t page, int row, int value) {\n  Set& s = S();\n  s.page = page, s.row = row, s.value = value;\n}\n', 1),
    ('entrance: an ask and its frame stored by the hover, read by OnFill',
     'struct State {\n  std::atomic<uint32_t> ask{0};\n  std::atomic<uint64_t> asked{0};\n};\ninline State& S() { static State s; return s; }\n'
     'inline void Ask(int row) {\n  State& s = S();\n  s.asked = 5;\n  s.ask = uint32_t(row);\n}\n'
     'inline void OnFill(uint32_t w, uint32_t pad) {\n  State& s = S();\n  if (s.ask.load() && s.asked.load()) {}\n}\n', 2),
    # (ARMSERIAL review: the one twin whose game-thread function is found by its PPCContext& parameter ALONE: no `bool& done`, not named
    # OnFill, no Arm takes its address; the twins above all reach their step another way too)
    ('a fill hook found by its PPCContext& parameter alone (mouse_creation OnFillGame form)',
     'struct Note {\n  std::atomic<uint32_t> want{0};\n};\ninline Note& N() { static Note n; return n; }\n'
     'inline void OnFillGame(uint32_t m, uint32_t pad, PPCContext& ctx, uint8_t* base) {\n  if (N().want.load() == m) {}\n}\n'
     'inline bool OnClick(float x, float y) {\n  N().want = uint32_t(x);\n  return true;\n}\n', 1),
    ('a game -> UI note (stored by the fill, read by the UI) is no arm',
     'struct State {\n  std::atomic<uint64_t> seen{0};\n};\ninline State& S() { static State s; return s; }\n'
     'inline void OnFill(uint32_t w, uint32_t pad) { S().seen = 9; }\n'
     'inline bool OnUp() {\n  const uint64_t seen = S().seen.load();\n  return seen != 0;\n}\n', 0),
    ('a UI-only atomic (the hover row) is no arm',
     'struct State {\n  std::atomic<int> hovered{-1};\n};\ninline State& S() { static State s; return s; }\n'
     'inline bool OnMove(float x, float y) { return S().hovered.exchange(int(x)) == 3; }\n'
     'inline uint32_t Step(uint32_t m, bool& done) { return 0; }\n', 0),
    ('a local named as a member is not the member',
     'struct State {\n  std::atomic<uint64_t> seen{0};\n};\ninline State& S() { static State s; return s; }\n'
     'inline bool OnUp() {\n  uint64_t seen = 0;\n  seen = S().seen.load();\n  return seen != 0;\n}\n'
     'inline uint32_t Step(uint32_t m, bool& done) { S().seen = 1; return 0; }\n', 0),
    ('mouse_ask words armed by the UI and spent by the step',
     'struct Want {\n  mouse_ask::AskCell hs;\n  mouse_ask::CountCell wheel;\n};\ninline Want& W() { static Want w; return w; }\n'
     'inline uint32_t PickStep(PPCContext& ctx, uint8_t* base, uint32_t m, bool& done) {\n  const mouse_ask::Ask a = W().hs.Load();\n'
     '  W().hs.ClearIf(a);\n  return 0;\n}\n'
     'inline void Send(int h) {\n  W().hs.Click(mouse_ask::Ask{h, 1}, mouse_script::ArmedBy());\n  W().wheel.Add(1, mouse_script::ArmedBy(), -9, 9);\n}\n', 0),
    ('a game-thread counter beside a word (a per-arm restart by mouse_press::Serial) is no atomic',
     'struct Kbd {\n  mouse_ask::AskCell ask;\n  uint32_t arm = 0;\n  int presses = 0;\n};\ninline Kbd& K() { static Kbd k; return k; }\n'
     'inline uint32_t KbdStep(uint32_t w, bool& done) {\n  Kbd& k = K();\n  if (const uint32_t a = mouse_press::Serial(); a != k.arm) k.arm = a, k.presses = 0;\n'
     '  return 0;\n}\n', 0),
    # S114 ARMCORES: the threads across files (a twin's text may be {path: text}, judged together)
    ('touch_tap: a UI-stored state read by a filter that only another file\'s fill calls (through a namespace alias)',
     {'src/touch_x.h': 'namespace wwe2k14::touch_x {\nstruct Guard {\n  std::atomic<uint8_t> state{0};\n};\n'
                       'inline Guard& G() { static Guard g; return g; }\ninline void Arm() { G().state.store(1); }\n'
                       'inline uint32_t Filter(uint32_t bits) {\n  const uint8_t s = G().state.load();\n  return s ? bits : 0;\n}\n}\n',
      'src/mouse_x.h': 'namespace wwe2k14::mouse_x {\nnamespace tx = touch_x;\n'
                       'inline void OnFill(uint32_t m, uint32_t pad) { (void)tx::Filter(m); }\n}\n'}, 1),
    ('the same filter called only from another file\'s UI function is no game use',
     {'src/touch_x.h': 'namespace wwe2k14::touch_x {\nstruct Guard {\n  std::atomic<uint8_t> state{0};\n};\n'
                       'inline Guard& G() { static Guard g; return g; }\ninline void Arm() { G().state.store(1); }\n'
                       'inline uint32_t Filter(uint32_t bits) {\n  const uint8_t s = G().state.load();\n  return s ? bits : 0;\n}\n}\n',
      'src/mouse_x.h': 'namespace wwe2k14::mouse_x {\ninline bool OnClick(float x, float y) { return wwe2k14::touch_x::Filter(1) != 0; }\n}\n'},
     0),
    ('mouse_caa: a game -> UI note stored by a tick that only a REX_HOOK body in another file calls',
     {'src/mouse_h.h': 'namespace wwe2k14::mouse_h {\nstruct State {\n  std::atomic<uint32_t> live{0};\n};\n'
                       'inline State& G() { static State s; return s; }\ninline void NoteTick(uint32_t m) { G().live = m; }\n'
                       'inline uint32_t Step(uint32_t m, bool& done) { return G().live.load(); }\n}\n',
      'src/mouse_k.h': 'REX_HOOK_RAW(sub_82000000) {\n  wwe2k14::mouse_h::NoteTick(ctx.r3.u32);\n}\n'}, 0),
    ('the same tick with no game caller is the UI thread\'s (stored there, read by the step)',
     {'src/mouse_h.h': 'namespace wwe2k14::mouse_h {\nstruct State {\n  std::atomic<uint32_t> live{0};\n};\n'
                       'inline State& G() { static State s; return s; }\ninline void NoteTick(uint32_t m) { G().live = m; }\n'
                       'inline uint32_t Step(uint32_t m, bool& done) { return G().live.load(); }\n}\n'}, 1),
    ('a store through a local of another struct that shares the member name is not the atomic\'s (pause KeyOf, caa Resolve)',
     'struct Key {\n  uint32_t menu = 0;\n};\nstruct State {\n  std::atomic<uint32_t> menu{0};\n};\ninline State& S() { static State s; return s; }\n'
     'inline Key KeyOf() {\n  Key k;\n  k.menu = S().menu.load();\n  return k;\n}\n'
     'inline void OnFill(uint32_t w, uint32_t pad) { S().menu = w; }\n', 0),
    ('a store through a local declared with the atomic\'s own struct is the atomic\'s',
     'struct Key {\n  uint32_t menu = 0;\n};\nstruct State {\n  std::atomic<uint32_t> menu{0};\n};\ninline State& S() { static State s; return s; }\n'
     'inline bool OnClick(float x, float y) {\n  State& s = S();\n  s.menu = 1;\n  return true;\n}\n'
     'inline void OnFill(uint32_t w, uint32_t pad) { (void)S().menu.load(); }\n', 1),
    ('touch_tap direct: a table filled through a range-for alias only at install is no arm',
     'struct Guard {\n  std::array<std::atomic<const void*>, 4> direct{};\n};\ninline Guard& G() { static Guard g; return g; }\n'
     'inline void Register(const void* p) {\n  for (auto& d : G().direct)\n    if (!d.load()) {\n      d.store(p);\n      return;\n    }\n}\n'
     'inline void Install() { Register(nullptr); }\n'
     'inline uint32_t Step(uint32_t m, bool& done) {\n  for (const auto& d : G().direct)\n    if (d.load() == nullptr) return 0;\n  return 1;\n}\n', 0),
    ('mouse_caa ResetWalk: a helper the game thread\'s tick and the UI thread\'s hover both call stores for the UI thread too',
     'struct State {\n  std::atomic<int> steps{0};\n};\ninline State& G() { static State s; return s; }\n'
     'inline void ResetWalk(State& s) { s.steps = 0; }\ninline void OnFill(uint32_t w, uint32_t pad) { ResetWalk(G()); }\n'
     'inline bool OnMove(float x, float y) {\n  ResetWalk(G());\n  return true;\n}\n'
     'inline uint32_t Step(uint32_t m, bool& done) { return uint32_t(G().steps++); }\n', 1),
    ('the same table filled from a UI function too is an arm (the range-for alias store is seen)',
     'struct Guard {\n  std::array<std::atomic<const void*>, 4> direct{};\n};\ninline Guard& G() { static Guard g; return g; }\n'
     'inline void Register(const void* p) {\n  for (auto& d : G().direct)\n    if (!d.load()) {\n      d.store(p);\n      return;\n    }\n}\n'
     'inline void Install() { Register(nullptr); }\ninline bool OnClick(float x, float y) {\n  Register(&x);\n  return true;\n}\n'
     'inline uint32_t Step(uint32_t m, bool& done) {\n  for (const auto& d : G().direct)\n    if (d.load() == nullptr) return 0;\n  return 1;\n}\n', 1),
    # S114 ARMCORES review: a function-local static atomic returned by reference (mouse_caa_wheel.h WheelNotches before its CountCell)
    ('mouse_caa_wheel: notches in a static returned by reference, zeroed by the step and turned by the wheel through bound references',
     'inline std::atomic<int>& Notches() {\n  static std::atomic<int> n{0};\n  return n;\n}\n'
     'inline uint32_t WheelStep(uint32_t m, bool& done) {\n  std::atomic<int>& n = Notches();\n  if (m) n = 0;\n  return uint32_t(n.load());\n}\n'
     'inline bool OnWheel(int d) {\n  std::atomic<int>& n = Notches();\n  int left = n.load();\n  while (!n.compare_exchange_weak(left, left + d)) {\n  }\n'
     '  return true;\n}\n', 1),
    ('the same static called straight from another file\'s UI function, read by the step',
     {'src/mouse_w.h': 'namespace wwe2k14::mouse_w {\ninline std::atomic<int>& Notches() {\n  static std::atomic<int> n{0};\n  return n;\n}\n'
                       'inline uint32_t WheelStep(uint32_t m, bool& done) { return uint32_t(Notches().load()); }\n}\n',
      'src/mouse_v.h': 'namespace wwe2k14::mouse_v {\ninline bool OnWheel(int d) {\n  mouse_w::Notches().fetch_add(d);\n  return true;\n}\n}\n'}, 1),
    ('the same static touched by the UI thread only is no arm',
     'inline std::atomic<int>& Notches() {\n  static std::atomic<int> n{0};\n  return n;\n}\n'
     'inline bool OnWheel(int d) {\n  std::atomic<int>& n = Notches();\n  n.fetch_add(d);\n  return n.load() > 0;\n}\n'
     'inline uint32_t WheelStep(uint32_t m, bool& done) { return 0; }\n', 0),
]

ARMED_BY = 'mouse_script::ArmedBy()'
CROSS_TWIN = ('\nstruct ArmSerialTwin {\n  std::atomic<int> lines{0};\n};\ninline ArmSerialTwin g_arm_serial_twin;\n'
              'inline bool ArmSerialTwinWheel(int d) {\n  g_arm_serial_twin.lines = d;\n  return true;\n}\n'
              'inline uint32_t ArmSerialTwinStep(uint32_t m, bool& done) {\n  done = g_arm_serial_twin.lines.load() == 0;\n  return 0;\n}\n')


def selftest(files):
    """The planted twins: each synthetic text gives the expected number of findings; the real tree with an arm's source turned into a literal,
    and with a clear after a source read put after its first Unheld, fires for every file that has one. [message] of every twin that did not."""
    out = []
    for what, text, want in PLANTS:
        got = len(judge({'plant.h': text}))
        if got != want:
            out.append('twin "%s": %d finding(s), expected %d' % (what, got, want))
    for what, text, want in CROSS_PLANTS:
        got = judge(text if isinstance(text, dict) else {'plant.h': text}, cross_all=True)
        if len(got) != want:
            out.append('twin (cross) "%s": %d finding(s), expected %d%s' % (what, len(got), want, ''.join('\n      ' + g for g in got)))
    n_arm = 0
    for p, t in sorted(files.items()):
        if ARMED_BY in blank_comments(t):
            n_arm += p.count('/') == 1 and os.path.basename(p).startswith('mouse_')  # the cores only (src\mouse_*.h): a family hook's arm is not one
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
    # S114 CLEANUP: the family hooks are in the scan, and in each the PAINTPICK raw form is seen
    family = [p for p in sorted(files) if p.startswith('src/mouse_rules/')]
    if not family:
        out.append('twin: no src\\mouse_rules\\*_sdk.h file was read (the family hooks are outside the scan)')
    if not any(p.startswith('src/touch_') for p in files):
        out.append('twin: no src\\touch_*.h file was read (the touch files are outside the scan)')
    for p in family:
        if not judge({p: files[p] + '\ninline void Twin(Want& w, int d) { w.wheel += d; }\n'}):
            out.append('twin: %s with a raw wheel store appended gave no finding' % p)
    # S114 ARMSERIAL / ARMCORES: the cross rule reads each family file and each judged core: a UI-stored atomic its own appended step reads is seen
    for p in family + [c for c in CROSS_CORES if c in files]:
        if not any(': cross: `lines`' in b for b in judge({p: files[p] + CROSS_TWIN})):
            out.append('twin: %s with a UI-stored atomic read by an appended step gave no cross finding' % p)
    missing = [c for c in CROSS_CORES if c not in files]
    if missing:
        out.append('twin: CROSS_CORES names files that were not read: %s' % ', '.join(missing))
    if not any(cross_scope(p) for p in files):
        out.append('twin: the cross rule read no file (its scope: src\\mouse_rules\\*_sdk.h, src\\touch_*.h, CROSS_CORES)')
    # S115 SPLIT-4: the hook bodies moved to <stem>.hooks.cpp; the threads are only right when each part is read with its header
    if files and not any('REX_HOOK' in blank_comments(t) for t in files.values()):
        out.append('twin: no scanned file holds a REX_HOOK body (the hooks parts <stem>.hooks.cpp were not read with their headers)')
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
    print('mouse_arm_lint: PASS (%d files: every armed word carries its source, every drop takes only the word read, no UI -> game atomic in a family '
          'hook, touch file or judged core; %d + %d planted twins fire)' % (len(files), len(PLANTS), len(CROSS_PLANTS)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
