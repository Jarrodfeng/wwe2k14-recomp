r"""FRAME-IO LINT (S112 lane FRAMEIOLINT): no disk work on the launchers' and the viewer's per-frame drawing path.

The class S112 LAUNCHOPT removed by hand (docs\research\s112\LAUNCHOPT.md): the phone launcher stat'ed its settings file every drawn frame
(SyncSuperstarsKey), stat'ed up to 10 file names per wrestler per frame (music::ThemeFor in MusicGroup), re-listed MODS folders on 0.7-2 s
clocks while the page drew, and opened SAVES' state.txt per frame. A draw runs at the display's rate (120 Hz on a phone, during every
scroll and fling): disk work there must sit behind an event.

  py -I tools\lint\frame_io_lint.py --root .               exit 1 on a finding (each: file + function + the call chain from the root)
  py -I tools\lint\frame_io_lint.py --root . --rev REV     the same on a commit's tree (read through git, no checkout)
  py -I tools\lint\frame_io_lint.py --root . --list        the roots, the indexed files, the click widgets found, the allowed findings
  py -I tools\lint\frame_io_lint.py --root . --selftest    planted twins + the past-bug re-find (LAUNCHOPT's base, 7490c106b)

How it reads (plain text, comments and strings blanked; no build):
- Roots (ROOTS): the phone launcher's App::Frame (src\launcher_mobile\mobile_main.cpp), the PC launcher's Frame
  (src\launcher\app\automation_frame.inc), the viewer's Ui::Draw (src\assets\view\ui.cpp) and its importer's Pump (src\assets\view\
  ui_importer.cpp: run every loop pass by Ui::Pump, outside the frame). The index is every file those reach by
  #include "...", plus the .cpp beside each included header.
- From a root it follows every call to a function of ours (resolved by name: a `ns::` qualifier narrows, a plain call prefers the same
  file then the same folder) to a disk call (SINK_RX: std::filesystem queries / listings / changes, [io]fstream, fopen, Win32 file
  reads, SDL file loads).
- A call or disk call is NOT followed / not a finding when it sits behind a guard:
    hook   the callee is an event hook by name (HOOKS: page open GoPage, Revisit, ModsReadAgain, On<Event>);
    click  the `if` condition holds a click: an ImGui press / edit (CLICK_IMGUI), a bool function of ours that returns one (found by
           reading the bodies), or a local bool set from one (`const bool tap = ImGui::InvisibleButton(...)`); the then-branch only;
    stamp  the `if` condition reads a member (name_) that the guarded code writes (directly or in a function it calls): the
           read-once-until-reset shape (`if (x_checked_.time_since_epoch().count() != 0) return;  x_checked_ = now;`,
           `if (stale_) list_ = ..., stale_ = false;`, a memo `find` then insert). Early returns count: the rest of the block is the region.
- A condition with a clock (TIMER_RX: steady_clock, `now - x`, chrono::seconds / milliseconds, ImGui::GetTime) is never a guard:
  disk work behind it is a TIMER finding (a re-read on an interval while the page draws), even if it also writes a stamp.
Known limits: context-insensitive (a `force` argument is not followed: `RefreshLibrary(true)` per frame would pass); the if-region
reading is lexical (a guard set in one function and tested in another is not seen); a name shared by many functions is followed into all.

Allowlist (ALLOW, in this file): (program, call edge `Caller>Callee` on the chain) -> the reason; only for a named, reasoned exception
(a long list means the rule is wrong). OPEN (tools\lint\frame_io_open.txt): real finds no lane has fixed yet, one edge each with what it
does; they print as OPEN and do not fail. Both ratchet: a line no finding uses fails the lint (fixed: delete it); a new finding fails it.
"""
import os
import posixpath
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))

ROOTS = [  # (label, the program's file the index starts from, the file holding the root, function name): each program's per-frame draw
    ('phone launcher', 'src/launcher_mobile/mobile_main.cpp', 'src/launcher_mobile/mobile_main.cpp', 'Frame'),
    ('PC launcher', 'src/launcher/launcher_main.cpp', 'src/launcher/app/automation_frame.inc', 'Frame'),
    ('viewer', 'src/assets/view/ui.cpp', 'src/assets/view/ui.cpp', 'Draw'),
    # (FRAMEIOCLEAR review) the importer's pass outside the frame: Ui::Pump runs it every loop pass, drawn or not
    ('viewer', 'src/assets/view/ui.cpp', 'src/assets/view/ui_importer.cpp', 'Pump'),
]

# (program, call edge `Caller>Callee` on a finding's chain) -> why the disk work there is accepted (keep short; each a named exception)
ALLOW = {
    ('PC launcher', 'DiagTick>Log'): 'the stuck-arm watchdog of a diagnostic run: logs when an arm overran by 40 s and ends the game',
}
OPEN_FILE = 'tools/lint/frame_io_open.txt'   # real finds not fixed yet (debt, not exceptions): program | edge | what

HOOKS = {'GoPage', 'Revisit', 'ModsReadAgain'}   # + any On<Upper>... name (OnEvent, OnForeground): event handlers
HOOK_RX = re.compile(r'^On[A-Z]')

FS_FUNCS = ('exists|is_regular_file|is_directory|is_empty|last_write_time|file_size|directory_iterator|recursive_directory_iterator|status|'
            'symlink_status|remove|remove_all|rename|copy|copy_file|create_directory|create_directories|space|equivalent|canonical|'
            'weakly_canonical|hard_link_count|resize_file|permissions|read_symlink')
SINK_RX = re.compile(r'\b(?:std\s*::\s*filesystem|fs)\s*::\s*(?:' + FS_FUNCS + r')\b'
                     r'|\b(?:std\s*::\s*)?[io]?fstream\b'
                     r'|\b(?:_w)?fopen(?:_s)?\s*\('
                     r'|\b(?:ReadFile|CreateFile[AW]?|GetFileAttributes(?:Ex)?[AW]?|FindFirstFile(?:Ex)?[AW]?|_w?stat(?:64)?(?:i64)?|SDL_LoadFile|'
                     r'SDL_IOFromFile|opendir|AAssetManager_open)\s*\(')
TIMER_RX = re.compile(r'\bsteady_clock\b|\bsystem_clock\b|\bhigh_resolution_clock\b|\bnow\s*-|-\s*now\b|\bchrono\s*::\s*(?:seconds|milliseconds)\b|'
                      r'\bGetTime\s*\(|\bSDL_GetTicks|\bGetTickCount')
CLICK_IMGUI = {'Button', 'SmallButton', 'ArrowButton', 'InvisibleButton', 'ImageButton', 'Selectable', 'MenuItem', 'Checkbox', 'CheckboxFlags',
               'RadioButton', 'IsItemClicked', 'IsItemActivated', 'IsItemDeactivated', 'IsItemDeactivatedAfterEdit', 'IsItemEdited',
               'IsKeyPressed', 'IsKeyReleased', 'IsKeyChordPressed', 'Shortcut', 'IsMouseClicked', 'IsMouseReleased', 'IsMouseDoubleClicked',
               'InputText', 'InputTextMultiline', 'InputTextWithHint', 'InputInt', 'InputFloat', 'SliderFloat', 'SliderInt', 'DragFloat',
               'DragInt', 'Combo', 'ColorEdit3', 'ColorEdit4', 'TextLink'}
DRAIN_CALL_RX = re.compile(r'^(?:Try)?(?:Pop|Poll|Take|Drain)\w*$')   # while (q.PopMessage(m)) / while (TryPop(x)): a worker's answers
KEYWORDS = {'if', 'for', 'while', 'switch', 'catch', 'return', 'sizeof', 'alignof', 'decltype', 'static_assert', 'defined', 'else', 'do',
            'new', 'delete', 'throw', 'case', '__attribute__', '__declspec', 'noexcept', 'alignas', 'typeid', 'static_cast', 'const_cast',
            'reinterpret_cast', 'dynamic_cast', 'operator', 'template', 'co_return', 'co_await'}
NOT_DEF_PREV = {'return', 'else', 'new', 'delete', 'throw', 'case', 'do', 'co_return', 'co_await', 'sizeof', 'goto', 'and', 'or', 'not'}
MEMBER_STOP = {'size', 'empty', 'begin', 'end', 'find', 'push_back', 'emplace_back', 'clear', 'insert', 'erase', 'c_str', 'data', 'get', 'reset',
               'count', 'at', 'front', 'back', 'substr', 'append', 'resize', 'reserve', 'load', 'store', 'lock', 'unlock', 'join', 'swap', 'str',
               'string', 'wstring', 'value', 'emplace', 'pop_back', 'rfind', 'compare', 'length', 'exchange', 'fetch_add', 'u8string',
               'filename', 'stem', 'extension', 'parent_path'}

BLANK_RX = re.compile(r'//[^\n]*|/\*.*?\*/|R"([^(\s"]{0,16})\(.*?\)\1"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
DIRECTIVE_RX = re.compile(r'^[ \t]*#(?:[^\n]*\\\r?\n)*[^\n]*', re.M)
DEFINE_RX = re.compile(r'^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)\(((?:[^\n]*\\\r?\n)*[^\n]*)', re.M)
INCLUDE_RX = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"]+)"', re.M)
SCOPE_RX = re.compile(r'\b(?:namespace|class|struct)\s+([A-Za-z_][\w:]*)[^;{()=]*\{')
ALIAS_RX = re.compile(r'\bnamespace\s+([A-Za-z_]\w*)\s*=\s*([\w:]+)\s*;')
# a declaration's type and name: `T x`, `T& x`, `T&& x`, `T* x` (the marks on the type, as our code is formatted). A mark with spaces on
# both sides is an operator, not a declaration: `force && x_)` in `if (!force && x_) return;` must not make the stamp x_ a local
# (FRAMEIOCLEAR review: it read `force&& x_`, so the guard was reported as missing).
DECL_MARKS = r'[&*]*\s+'
DECL_RX = re.compile(r'([A-Za-z_][\w:]*(?:\s*<[^;(){}]*>)?)' + DECL_MARKS + r'([A-Za-z_]\w*)\s*(?=[=;({\[:,)])')
NOT_TYPE = {'return', 'else', 'case', 'delete', 'new', 'throw', 'goto', 'co_return', 'using', 'namespace', 'class', 'struct', 'enum', 'typename'}
FOREIGN_TYPE_RX = re.compile(r'^(?:const\s+)?(?:std|ImGui|SDL|fs)\s*::|^(?:const\s+)?(?:Im[A-Z]\w*|SDL_\w+)\b')
ASSIGN_RX = re.compile(r'(?<![\w.>])([A-Za-z_]\w*)\s*=(?!=)')
STAMP_RX = re.compile(r'(?<![\w.>])(?:this\s*->\s*)?([A-Za-z_]\w*)\b((?:\s*(?:\.|->)\s*[A-Za-z_]\w*\b(?!\s*\())*)(?!\s*\()(?!\s*::)')
WRITE_DEPTH = 1   # a stamp guard's write: in the guarded code or a function of the same class it calls (not behind a click there)
# a stamp set back to its empty value (`x = {}`, `x = time_point()`); `x = steady_clock::now()` re-arms the clock (FRAMEIOCLEAR review)
ZERO_TAIL = r'\s*=\s*(?:0|\{\}|false|nullptr|(?![\w:]*\bnow\s*\()[\w:]+\s*\(\s*\))\s*[;,)]'
NAME_PAREN_RX = re.compile(r'(?<![\w.>:])((?:[A-Za-z_]\w*\s*::\s*)*)(~?[A-Za-z_]\w*)\s*\(')
TAIL_RX = re.compile(r'(?:\s|const\b|noexcept\b(?:\s*\([^()]*\))?|override\b|final\b|mutable\b|volatile\b|&&?|->\s*[\w:<>,*&\s]+?(?=\{))*\{')
CALL_RX = re.compile(r'(?<![\w])(~?[A-Za-z_]\w*)\s*\(')
IF_RX = re.compile(r'\bif\b\s*(?:constexpr\s*)?\(')
CTRL_RX = re.compile(r'(if|for|while|switch)\b\s*(?:constexpr\s*)?\(')
ENDS_JUMP_RX = re.compile(r'(?:^|[;{}])\s*(?:return|continue|break)\b[^;{}]*;\s*\}?\s*$')
MEMBER_RX = re.compile(r'(?<![\w.>])(?:this\s*->\s*)?([A-Za-z_]\w*_)\b(?!\s*\()')
CLICKVAR_RX = re.compile(r'(?<![\w.>])([A-Za-z_]\w*)\s*\|?=(?!=)\s*([^;]*);')   # `bool tap = X`, `back = X`, `changed |= X` (X holds a click)
FOR_RX = re.compile(r'\b(for|while)\s*\(')


def name_rx(dotted):
    """`a.b` -> a regex for a.b / a->b (whole words)."""
    return r'(?<![\w.>])' + r'\s*(?:\.|->)\s*'.join(re.escape(p) for p in dotted.split('.')) + r'\b'


def blank(text):
    """Comments, string / char literals and preprocessor lines become spaces (newlines kept): offsets and line numbers stay."""
    sp = lambda m: re.sub(r'[^\n]', ' ', m.group(0))
    return DIRECTIVE_RX.sub(sp, BLANK_RX.sub(sp, text))


def matches(t):
    """Open index -> close index for ( ) and { } (a stray close is dropped; #if twins may leave one open: it maps to the end)."""
    out, stack = {}, []
    pair = {')': '(', '}': '{'}
    for i, c in enumerate(t):
        if c in '({':
            stack.append(i)
        elif c in ')}':
            while stack and t[stack[-1]] != pair[c]:
                out[stack.pop()] = i
            if stack:
                out[stack.pop()] = i
    for i in stack:
        out[i] = len(t) - 1
    return out


class Tree:
    """Our sources: the working tree under `root`, a commit (`rev`, read through git cat-file) or a dict {path: text} (the selftest)."""

    def __init__(self, root, rev=None, files=None):
        self.root, self.rev, self.files, self.cache, self.proc = root, rev, files, {}, None

    def read(self, rel):
        if rel in self.cache:
            return self.cache[rel]
        text = None
        if self.files is not None:
            text = self.files.get(rel)
        elif self.rev:
            if self.proc is None:
                self.proc = subprocess.Popen(['git', '-C', self.root, 'cat-file', '--batch'], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
            self.proc.stdin.write(('%s:%s\n' % (self.rev, rel)).encode())
            self.proc.stdin.flush()
            head = self.proc.stdout.readline().decode().split()
            if len(head) == 3 and head[1] == 'blob':
                data = self.proc.stdout.read(int(head[2]))
                self.proc.stdout.read(1)
                text = data.decode('utf-8', 'replace')
        else:
            p = os.path.join(self.root, rel)
            if os.path.isfile(p):
                with open(p, encoding='utf-8', errors='replace') as f:
                    text = f.read()
        self.cache[rel] = text
        return text

    def close(self):
        if self.proc:
            self.proc.stdin.close()
            self.proc.wait()


class Def:
    def __init__(self, name, quals, scopes, path, pos, bs, be, line, head):
        self.name, self.quals, self.scopes, self.path, self.pos, self.bs, self.be, self.line, self.head = name, quals, scopes, path, pos, bs, be, line, head
        self.regions = None
        self.sites = None

    def label(self):
        q = self.quals or self.scopes[-1:]
        return '::'.join(q + [self.name])


class Index:
    def __init__(self, tree):
        self.tree = tree
        self.text, self.blank, self.match, self.lines = {}, {}, {}, {}
        self.defs = {}      # name -> [Def]
        self.by_file = {}   # path -> [Def]
        self.clicks = set(CLICK_IMGUI)
        self.click_own = set()
        self.alias = {}         # path -> {namespace alias: its last name}
        self.walked = set()     # (lint's union index) the programs whose root was found
        self.paste = {}         # macro name -> the call prefixes its body pastes (`ModsPage##id();` -> ModsPage)
        self.scope_names = set()

    def line_of(self, path, pos):
        return self.blank[path].count('\n', 0, pos) + 1

    def load(self, start_files):
        todo, seen = list(start_files), set()
        while todo:
            rel = todo.pop()
            if rel in seen:
                continue
            seen.add(rel)
            text = self.tree.read(rel)
            if text is None:
                continue
            self.text[rel] = text
            base = posixpath.dirname(rel)
            for inc in INCLUDE_RX.findall(text):
                for cand in (posixpath.normpath(posixpath.join(base, inc)), posixpath.normpath('src/' + inc), posixpath.normpath(inc)):
                    if self.tree.read(cand) is not None:
                        todo.append(cand)
                        if cand.endswith('.h'):
                            cpp = cand[:-2] + '.cpp'
                            if self.tree.read(cpp) is not None:
                                todo.append(cpp)
                        break
        for rel in sorted(self.text):
            for m in DEFINE_RX.finditer(self.text[rel]):   # an X-macro dispatch: the call its body pastes together
                for p in re.findall(r'\b([A-Za-z_]\w*)\s*##\s*[A-Za-z_]\w*\s*\(', m.group(2)):
                    self.paste.setdefault(m.group(1), set()).add(p)
            self._parse(rel)
        self._find_click_wrappers()

    def _parse(self, rel):
        t = blank(self.text[rel])
        self.blank[rel] = t
        mt = matches(t)
        self.match[rel] = mt
        scopes = []
        for m in SCOPE_RX.finditer(t):
            o = m.end() - 1
            names = [n for n in re.split(r'\s*::\s*', m.group(1)) if n]
            scopes.append((o, mt.get(o, len(t) - 1), names))
            self.scope_names.update(names)
        self.alias[rel] = {m.group(1): m.group(2).split('::')[-1] for m in ALIAS_RX.finditer(t)}
        out = []
        for m in NAME_PAREN_RX.finditer(t):
            name = m.group(2)
            if name in KEYWORDS:
                continue
            po = m.end() - 1
            pc = mt.get(po)
            if pc is None:
                continue
            tm = TAIL_RX.match(t, pc + 1)
            if not tm:
                continue
            j = m.start() - 1
            while j >= 0 and t[j] in ' \t\r\n':
                j -= 1
            if j >= 0 and t[j] not in '*&>};{:' and not (t[j].isalnum() or t[j] == '_'):
                continue
            if j >= 0 and (t[j].isalnum() or t[j] == '_'):
                k = j
                while k >= 0 and (t[k].isalnum() or t[k] == '_'):
                    k -= 1
                if t[k + 1:j + 1] in NOT_DEF_PREV:
                    continue
            bs = tm.end() - 1
            be = mt.get(bs)
            if be is None:
                continue
            h0 = max(t.rfind(';', 0, m.start()), t.rfind('{', 0, m.start()), t.rfind('}', 0, m.start())) + 1
            quals = [q for q in re.split(r'\s*::\s*', m.group(1).strip()) if q]
            sc = [n for s in scopes if s[0] < m.start() < s[1] for n in s[2]]
            self.scope_names.update(quals)
            d = Def(name, quals, sc, rel, m.start(2), bs, be, t.count('\n', 0, m.start()) + 1, t[h0:m.start()])
            out.append(d)
            self.defs.setdefault(name, []).append(d)
        self.by_file[rel] = out

    def body(self, d):
        return self.blank[d.path][d.bs:d.be + 1]

    def _find_click_wrappers(self):
        """A bool / int function of ours that RETURNS a click (a click call in a return, or a local set from one) is itself a click
        (fixpoint: a wrapper of a wrapper). A function that only holds a click (a page head returning `true` = draw on) is not one."""
        cands = [d for ds in self.defs.values() for d in ds if re.search(r'\b(?:bool|int)\b', d.head)]   # (an int: which of a chip's parts was hit)
        changed = True
        while changed:
            changed = False
            for d in cands:
                if d.name in self.clicks:
                    continue
                body = self.body(d)
                held = self.click_conds(d, keep=False)
                rets = re.findall(r'\breturn\b([^;]*);', body)
                if any(set(CALL_RX.findall(r)) & self.clicks or set(re.findall(r'[A-Za-z_]\w*', r)) & held for r in rets):
                    self.clicks.add(d.name)
                    self.click_own.add(d.name)
                    changed = True

    # ------------------------------------------------------------------------------------------------------------ guard regions
    def _stmt_end(self, t, mt, i, lim):
        while i < lim and t[i] in ' \t\r\n':
            i += 1
        if i >= lim:
            return lim
        if t[i] == '{':
            return mt.get(i, lim - 1) + 1
        m = CTRL_RX.match(t, i)
        if m and (i == 0 or not (t[i - 1].isalnum() or t[i - 1] == '_')):
            ce = mt.get(m.end() - 1, lim - 1) + 1
            j = self._stmt_end(t, mt, ce, lim)
            if m.group(1) == 'if':
                k = j
                while k < lim and t[k] in ' \t\r\n':
                    k += 1
                if t.startswith('else', k) and not (k + 4 < len(t) and (t[k + 4].isalnum() or t[k + 4] == '_')):
                    return self._stmt_end(t, mt, k + 4, lim)
            return j
        if t.startswith('do', i) and not (t[i + 2].isalnum() or t[i + 2] == '_'):
            j = self._stmt_end(t, mt, i + 2, lim)
            k = t.find(';', j, lim)
            return lim if k < 0 else k + 1
        depth = 0
        while i < lim:
            c = t[i]
            if c in '([{':
                depth += 1
            elif c in ')]}':
                depth -= 1
                if depth < 0:
                    return i
            elif c == ';' and depth == 0:
                return i + 1
            i += 1
        return lim

    def regions(self, d):
        """[(kind, cond, start, end)] of the function: kind then / else / after (the rest of the block after `if (c) return;`)."""
        if d.regions is not None:
            return d.regions
        t, mt = self.blank[d.path], self.match[d.path]
        lim = d.be
        blocks = sorted((o, c) for o, c in mt.items() if d.bs <= o < lim and t[o] == '{')
        out = []
        for m in IF_RX.finditer(t, d.bs, lim):
            co = m.end() - 1
            cc = mt.get(co, lim)
            cond = t[co + 1:cc]
            te = self._stmt_end(t, mt, cc + 1, lim)
            out.append(('then', cond, cc + 1, te))
            k = te
            while k < lim and t[k] in ' \t\r\n':
                k += 1
            if t.startswith('else', k) and not (t[k + 4].isalnum() or t[k + 4] == '_'):
                out.append(('else', cond, k + 4, self._stmt_end(t, mt, k + 4, lim)))
            elif ENDS_JUMP_RX.search(t[cc + 1:te]):
                inner = [c for o, c in blocks if o < m.start() < c]
                end = min(inner) if inner else lim
                out.append(('after', cond, te, end))
        for m in FOR_RX.finditer(t, d.bs, lim):   # a loop over a worker's answers: the queue drained this frame (an event)
            co = m.end() - 1
            cc = mt.get(co, lim)
            head = t[co + 1:cc]
            drain = False
            if m.group(1) == 'while':
                drain = any(DRAIN_CALL_RX.match(n) for n in CALL_RX.findall(head))
            else:
                r = re.search(r'(?<!:):(?!:)\s*([A-Za-z_]\w*)\s*$', head)
                if r:
                    v = re.escape(r.group(1))
                    drain = bool(re.search(r'\bswap\s*\(\s*' + v + r'\s*\)|(?<![\w.>])' + v + r'\s*\.\s*swap\s*\(|(?<![\w.>])' + v
                                           + r'\s*=\s*std\s*::\s*(?:move|exchange)\s*\(', t[d.bs:m.start()]))
            if drain:
                out.append(('drain', head, cc + 1, self._stmt_end(t, mt, cc + 1, lim)))
        d.regions = out
        return out

    def sites(self, d):
        """[(pos, kind, name, quals, member)]: disk calls (kind 'sink') and calls (kind 'call') in the body."""
        if d.sites is not None:
            return d.sites
        t = self.blank[d.path]
        out = []
        for m in SINK_RX.finditer(t, d.bs, d.be):
            out.append((m.start(), 'sink', re.sub(r'\s+', '', m.group(0)).rstrip('('), [], False))
        for m in CALL_RX.finditer(t, d.bs, d.be):
            name = m.group(1)
            if name in KEYWORDS or name not in self.defs:
                continue
            j = m.start() - 1
            while j >= d.bs and t[j] in ' \t\r\n':
                j -= 1
            member = t[j] == '.' or (t[j] == '>' and t[j - 1] == '-')
            obj = None
            if member:
                k = j - (1 if t[j] == '.' else 2)
                while k > d.bs and t[k] in ' \t\r\n':
                    k -= 1
                e = k
                while k > d.bs and (t[k].isalnum() or t[k] == '_'):
                    k -= 1
                obj = t[k + 1:e + 1] or None
            quals = []
            while t[j] == ':' and t[j - 1] == ':':
                j -= 2
                while t[j] in ' \t\r\n':
                    j -= 1
                k = j
                while k >= 0 and (t[k].isalnum() or t[k] == '_'):
                    k -= 1
                quals.insert(0, t[k + 1:j + 1])
                j = k
                while t[j] in ' \t\r\n':
                    j -= 1
            if member and name in MEMBER_STOP:
                continue
            out.append((m.start(), 'call', name, quals, obj if member else False))
        for name, prefixes in self.paste.items():   # `LIST(PAGE_CASE)` with PAGE_CASE pasting `ModsPage##id()`: a call of every ModsPage<Id>
            for m in re.finditer(r'\b' + re.escape(name) + r'\b', t[d.bs:d.be]):
                for p in prefixes:
                    for fn in sorted(n for n in self.defs if n.startswith(p) and n != p):
                        out.append((d.bs + m.start(), 'call', fn, [], False))
        d.sites = sorted(out, key=lambda s: s[0])
        return d.sites

    def type_of(self, caller, obj):
        """The declared type's names of `obj` (a member / local / parameter) from the caller's file or its header: None = not found or
        `auto` (follow every function of the name); an empty set = a type that is not ours (std, ImGui, SDL: follow none)."""
        if obj == 'this':
            return set(caller.scopes + caller.quals) or None
        rx = re.compile(r'([A-Za-z_][\w:]*(?:\s*<[^;(){}]*>)?)' + DECL_MARKS + re.escape(obj) + r'\s*(?=[;={\[(,)])')
        stem = posixpath.splitext(caller.path)[0]
        for path in (caller.path, stem + '.h'):
            t = self.blank.get(path)
            if t is None:
                continue
            for m in rx.finditer(t):
                ty = m.group(1)
                if ty.split('::')[-1].strip() in NOT_TYPE or ty in KEYWORDS:
                    continue
                if re.match(r'^(?:const\s+)?auto\b', ty) or ty == 'const':
                    return None
                ids = set(re.findall(r'[A-Za-z_]\w*', ty))
                ours = ids & self.scope_names
                if ours:
                    return ours
                return set() if FOREIGN_TYPE_RX.match(ty) else None
        return None

    def resolve(self, caller, name, quals, member):
        cands = self.defs.get(name, [])
        if not cands:
            return []
        if quals:   # ns::Name / Class::Name: only a function of that namespace / class (ImGui::, std::, fs:: are not ours: none)
            q = self.alias.get(caller.path, {}).get(quals[-1], quals[-1])
            return [c for c in cands if q in c.scopes + c.quals or posixpath.splitext(posixpath.basename(c.path))[0] == q]
        if member is not False:   # obj.Name / obj->Name: by obj's declared type when it is found
            ty = self.type_of(caller, member) if member else None
            if ty is None:
                return cands
            return [c for c in cands if ty & set(c.scopes + c.quals)]
        same = [c for c in cands if c.path == caller.path]
        if same:
            return same
        folder = [c for c in cands if posixpath.dirname(c.path) == posixpath.dirname(caller.path)]
        return folder or cands

    def writes(self, d, members, s, e, depth=WRITE_DEPTH, seen=None, callee=False):
        """Does the text [s, e) of d (or a function of the same class it calls there, `depth` deep) write one of `members`? In a called
        function a write behind a click does not count (a tab button writing `tab` is not the guarded code resetting its stamp)."""
        t = self.blank[d.path]
        prefixes = {'.'.join(m.split('.')[:i + 1]) for m in members for i in range(m.count('.') + 1)}
        for mname in prefixes:   # the stamp (x_ or obj.field) or the object holding it, never a sibling field of the same object
            if mname.split('.')[0] in self.locals_of(d):
                continue
            n = name_rx(mname)
            rx = re.compile(r'(?:\+\+|--)\s*' + n + r'|' + n + r'\s*(?:\[[^\]]*\]\s*)?(?:=(?!=)|\+=|-=|\|=|\+\+|--)|'
                            + n + r'\s*(?:\.|->)\s*(?:clear|emplace\w*|insert\w*|push_back|erase|assign|reset|swap|try_emplace)\s*\(')
            for m in rx.finditer(t, s, e):
                if not self.clicked(d, m.start()):   # (a write behind a click is a page switch / an action, not the read resetting its stamp)
                    return True
        if depth <= 0:
            return False
        seen = seen if seen is not None else set()
        for pos, kind, name, quals, member in self.sites(d):
            if kind != 'call' or not (s <= pos < e) or self.clicked(d, pos):
                continue
            for c in self.resolve(d, name, quals, member):
                if id(c) in seen or c.scopes != d.scopes:   # a member is written by a function of the same class (or the same namespace)
                    continue
                seen.add(id(c))
                if self.writes(c, members, c.bs, c.be + 1, depth - 1, seen, callee=True):
                    return True
        return False

    def clicked(self, d, pos):
        """Is pos in d behind a click (the then-branch of an `if` whose condition holds a click call or a click local)?"""
        for kind, cond, s, e in self.regions(d):
            if kind == 'then' and s <= pos < e and (set(CALL_RX.findall(cond)) & self.clicks or set(re.findall(r'[A-Za-z_]\w*', cond)) & self.click_conds(d)):
                return True
        return False

    def locals_of(self, d):
        """Names declared in d's parameter list or body (not stamps: a local is made again every call)."""
        if getattr(d, 'locs', None) is None:
            t = self.blank[d.path]
            po = t.find('(', d.pos)
            text = t[po:self.match[d.path].get(po, po) + 1] + ',' + t[d.bs:d.be]
            d.locs = {m.group(2) for m in DECL_RX.finditer(text) if m.group(1).split('::')[-1].strip() not in NOT_TYPE
                      and not re.search(r'\bstatic\s+(?:(?:const|constexpr|inline|thread_local)\s+)*$', text[max(0, m.start() - 40):m.start()])}
            # (a static local outlives the call: it can be a stamp, `static bool looked = false; if (!looked) { looked = true; ... }`)
        return d.locs

    def click_conds(self, d, keep=True):
        """Local names that hold a click: set from a click call where declared, or assigned inside a click's then-branch.
        keep=False: worked out again (the click wrappers are still being found)."""
        if not keep or getattr(d, 'clickvars', None) is None:
            t = self.blank[d.path]
            cv = {m.group(1) for m in CLICKVAR_RX.finditer(t, d.bs, d.be) if set(CALL_RX.findall(m.group(2))) & self.clicks}
            for m in ASSIGN_RX.finditer(t, d.bs, d.be):
                if m.group(1) not in self.locals_of(d):
                    continue
                for kind, cond, s, e in self.regions(d):
                    if kind == 'then' and s <= m.start() < e and (set(CALL_RX.findall(cond)) & self.clicks or set(re.findall(r'[A-Za-z_]\w*', cond)) & cv):
                        cv.add(m.group(1))
                        break
            if not keep:
                return cv
            d.clickvars = cv
        return d.clickvars

    def stamps(self, d, cond):
        """What in a condition can be a stamp: a name (x_, or obj.field down to the first method call) that is not a local, a call or a
        keyword. `obj.Method()` names obj (only a write of obj itself guards); `t_.time_since_epoch()` names t_."""
        out = set()
        for m in STAMP_RX.finditer(cond):
            head = m.group(1)
            if head in self.locals_of(d) or head in KEYWORDS or head in ('true', 'false', 'nullptr', 'this', 'const', 'auto'):
                continue
            out.add('.'.join([head] + re.findall(r'[A-Za-z_]\w*', m.group(2))))
        return out

    def status(self, d, pos, _cache={}):
        """'guarded' / 'timer' / None for the site at pos in d."""
        timer = False
        t = self.blank[d.path]
        for kind, cond, s, e in self.regions(d):
            if not (s <= pos < e):
                continue
            if kind == 'drain':
                return 'guarded'
            stamps = self.stamps(d, cond)
            if TIMER_RX.search(cond):
                # a one-shot deadline (set by an event, zeroed when it fires) is an event; a clock re-armed to `now` is an interval
                if not any(re.search(name_rx(n) + ZERO_TAIL, t[s:e]) for n in stamps):
                    timer = True
                    continue
                return 'guarded'
            if kind != 'else':
                if kind == 'then' and set(CALL_RX.findall(cond)) & self.clicks:   # (the code after `if (click) return;` runs unclicked)
                    return 'guarded'
                if kind == 'then' and set(re.findall(r'[A-Za-z_]\w*', cond)) & self.click_conds(d):
                    return 'guarded'
            key = (id(d), s, e)
            if key not in _cache:
                _cache[key] = bool(stamps) and self.writes(d, stamps, s, e)
            if _cache[key]:
                return 'guarded'
        return 'timer' if timer else None


def walk(ix, root):
    """Every unguarded disk call reachable from root: [(state, chain)] (chain = [(Def, pos, text)] from root to the disk call)."""
    memo, busy = {}, set()

    def go(d):
        if id(d) in memo:
            return memo[id(d)]
        if id(d) in busy:
            return {}
        busy.add(id(d))
        found = {}
        for pos, kind, name, quals, member in ix.sites(d):
            st = ix.status(d, pos)
            if st == 'guarded':
                continue
            if kind == 'sink':
                key = (id(d), pos)
                found.setdefault(key, (st or 'frame', [(d, pos, name)]))
                continue
            if name in HOOKS or HOOK_RX.match(name):
                continue
            for c in ix.resolve(d, name, quals, member):
                if c is d:
                    continue
                for key, (cst, chain) in go(c).items():
                    state = 'timer' if (st == 'timer' or cst == 'timer') else 'frame'
                    old = found.get(key)
                    if old is None or (state == 'timer' and old[0] != 'timer') or (state == old[0] and len(chain) + 1 < len(old[1])):
                        found[key] = (state, [(d, pos, name)] + chain)
        busy.discard(id(d))
        memo[id(d)] = found
        return found

    return go(root)


def lint(tree):
    """[(root label, state, chain, allowed reason or None)], the Index."""
    out = []
    agg = Index(tree)   # the union of the programs' indexes (for --list and the finding lines)
    for label, start, path, name in ROOTS:
        ix = Index(tree)   # each program its own index: the files its root reaches by #include (one program's App is not another's)
        ix.load([start])
        agg.text.update(ix.text), agg.blank.update(ix.blank), agg.by_file.update(ix.by_file), agg.click_own.update(ix.click_own)
        for d in ix.by_file.get(path, []):
            if d.name != name:
                continue
            agg.walked.add(label)
            for key, (state, chain) in sorted(walk(ix, d).items(), key=lambda kv: (kv[1][1][-1][0].path, kv[1][1][-1][1])):
                out.append((label, state, chain, None))
    seen, uniq = set(), []
    for f in out:   # one finding per program and disk call (the viewer's two Draw roots reach the same ones)
        k = (f[0], f[2][-1][0].path, f[2][-1][1])
        if k not in seen:
            seen.add(k)
            uniq.append(f)
    return uniq, agg


def edges(chain):
    names = [c[0].name for c in chain] + [chain[-1][2]]
    return {a + '>' + b for a, b in zip(names, names[1:])}


def load_open(tree):
    """{(program, edge): what} from OPEN_FILE (read from the same tree / commit as the sources)."""
    out = {}
    for ln in (tree.read(OPEN_FILE) or '').splitlines():
        ln = ln.strip()
        if ln and not ln.startswith('#'):
            parts = [p.strip() for p in ln.split('|', 2)]
            if len(parts) == 3:
                out[(parts[0], parts[1])] = parts[2]
    return out


def classify(res, opened, walked):
    """Each finding -> (label, state, chain, (ALLOW|OPEN, reason) or None); the ALLOW / OPEN keys no finding uses (stale)."""
    used, out = set(), []
    for label, state, chain, _ in res:
        tag = None
        for e in sorted(edges(chain)) + [c[0].name for c in chain]:   # an edge `A>B`, or a function F (its own clock / missing guard)
            if (label, e) in ALLOW:
                tag = ('ALLOW', ALLOW[(label, e)])
                used.add(('ALLOW', label, e))
                break
            if (label, e) in opened:
                tag = ('OPEN', opened[(label, e)])
                used.add(('OPEN', label, e))
                break
        out.append((label, state, chain, tag))
    stale = [(t, k[0], k[1]) for t, keys in (('ALLOW', ALLOW), ('OPEN', opened)) for k in keys if (t,) + k not in used and k[0] in walked]
    return out, stale


def fmt(ix, f):
    label, state, chain, tag = f
    d, pos, sink = chain[-1]
    where = '%s:%d %s' % (d.path, ix.line_of(d.path, pos), d.label())
    path = ' -> '.join('%s:%d' % (c[0].label(), ix.line_of(c[0].path, c[1])) for c in chain)   # each function at its call / disk line
    kind = 'TIMER' if state == 'timer' else 'FRAME'
    return '%s %s: %s [%s]  chain: %s -> %s%s' % (kind, label, where, sink, path, sink, ('  (%s: %s)' % (tag[0].lower(), tag[1])) if tag else '')


def run(tree, quiet=False, opened=None):
    """(every finding, the failing ones, stale ALLOW / OPEN keys, the index). `opened` None = OPEN_FILE of the tree."""
    res, ix = lint(tree)
    res, stale = classify(res, load_open(tree) if opened is None else opened, ix.walked)
    bad = [f for f in res if not f[3]]
    if not quiet:
        for f in res:
            print((f[3][0] if f[3] else 'ERROR') + ' ' + fmt(ix, f))
        for s in stale:
            print('ERROR stale %s line: %s | %s (no finding has this edge: fixed? delete the line)' % s)
    return res, bad, stale, ix


# ----------------------------------------------------------------------------------------------------------------------------- selftest
PLANT_FRAME = '''
namespace fs = std::filesystem;
struct App {
  void Frame() {
    if (page_ == kTouch) TouchPage();
    if (ImGui::Button("OPEN")) GoPage(kTouch);
    if (Row("SAVES")) ReadSaves();
    PollThings();
  }
  bool Row(const char* s) { return ImGui::InvisibleButton(s, ImVec2(1, 1)); }
  void GoPage(int p) { page_ = p; if (p == kTouch) ReadLayout(); }
  void ReadLayout() { std::error_code ec; have_ = fs::exists(LayoutPath(), ec); }
  void ReadSaves() { std::ifstream f(SavePath()); }
  void PollThings() {
    if (checked_.time_since_epoch().count() != 0) return;
    checked_ = std::chrono::steady_clock::now();
    Scan();
  }
  void Scan() { for (const auto& e : fs::directory_iterator(Dir())) n_++; }
  void TouchPage() {
    @TOUCH@
  }
};
'''
TOUCH_BAD = 'std::error_code ec; if (fs::exists(LayoutPath(), ec)) DrawLayout();'   # a fresh per-frame stat in a page draw
TOUCH_OK = 'if (have_) DrawLayout();'                                                # the same stat moved into the page-open hook (ReadLayout)
TOUCH_TIMER = ('const auto now = std::chrono::steady_clock::now();\n'
               '    if (now - lay_checked_ > std::chrono::seconds(2)) { lay_checked_ = now; have_ = fs::exists(LayoutPath()); }')
# (FRAMEIOCLEAR review) the clock re-armed with a call to now(), not a local `now`: still an interval (the viewer importer's Pump wrote it so)
TOUCH_TIMER_NOWCALL = ('if (std::chrono::steady_clock::now() - lay_checked_ > std::chrono::seconds(1)) {\n'
                       '      lay_checked_ = std::chrono::steady_clock::now();\n      have_ = fs::exists(LayoutPath());\n    }')
TOUCH_STAMP = 'if (!lay_read_) { lay_read_ = true; have_ = fs::exists(LayoutPath()); }'
# (FRAMEIOCLEAR review) the same stamp behind a force switch: `force && lay_read_)` is a condition, not a declaration of lay_read_
TOUCH_FORCESTAMP = ('const bool force = page_ == 0;\n    if (!force && lay_read_) return;\n'
                    '    lay_read_ = true;\n    have_ = fs::exists(LayoutPath());')
TOUCH_AFTERCLICK = 'if (Row("BACK")) return;\n    std::error_code ec; have_ = fs::exists(LayoutPath(), ec);'   # the code after `if (click) return;` runs unclicked
TOUCH_TAPVAR = 'const bool tap = ImGui::InvisibleButton("x", ImVec2(1, 1));\n    if (tap) ReadLayout();\n    else Scan();'

# LAUNCHOPT's base (the commit before its landing): each removed case must be found; key = the function holding the disk call
PAST_REV = '7490c106b'
PAST_EXPECT = [   # (state, function on the chain, a word of the disk call, what LAUNCHOPT removed)
    ('frame', 'SyncSuperstarsKey', 'last_write_time', 'answer 1: the per-frame settings stat'),
    ('frame', 'ThemeFor', 'is_regular_file', 'answer 2: the per-wrestler ThemeFor loop'),
    ('timer', 'StarsSig', '', 'answer 3: the superstars folder every 1 s'),
    ('timer', 'RefreshSongs', '', 'answer 3: NEW SONGS every 2 s'),
    ('timer', 'Refresh', '', 'answer 3: the song library every 0.7 s (RefreshLibrary -> Library::Refresh)'),
    ('timer', 'TronPreviewCount', '', 'answer 3: the tron previews folder every 2 s'),
    ('timer', 'LogoRefresh', '', 'answer 3: the logo save every 2 s'),
    ('frame', 'SnapTime', 'fstream', 'answer 4: SAVES state.txt per frame'),
    ('frame', 'SavesPage', 'is_directory', 'answer 4: SAVES snapshot folders per frame'),
    ('frame', 'TouchPage', 'exists', 'not touched (SCROLLFEEL review moved it): TOUCH touch_layout.txt per frame'),
    ('frame', 'TronZipImportUi', 'exists', 'not touched (SCROLLFEEL review moved it): MODS trons_pending.txt per frame'),
    ('timer', 'SeatCount', '', 'its review: the superstars fit check / seat count 2-s ask'),
]


# a page dispatched by an X-macro (MODSHOME's LAUNCHER_MODS_PAGE_CASE) behind a page head that returns `true` = draw (not a click)
PLANT_MACRO = '''
namespace fs = std::filesystem;
#define PAGES(X) X(Music) X(Logos)
#define PAGE_CASE(id) \\
  case k##id:         \\
    Page##id();       \\
    break;
struct App {
  void Frame() {
    switch (cat_) { PAGES(PAGE_CASE) default: break; }
  }
  bool Head() {
    if (ImGui::Button("< BACK")) { cat_ = -1; return false; }
    return true;
  }
  void PageMusic() { if (Head()) MusicList(); }
  void PageLogos() { if (Head()) DrawLogos(); }
  void MusicList() { std::error_code ec; if (fs::exists(SongPath(), ec)) Row(); }
};
'''


def _plant(touch):
    return Tree('.', files={'src/launcher_mobile/mobile_main.cpp': PLANT_FRAME.replace('@TOUCH@', touch)})


def selftest(root):
    ok = True

    def expect(what, cond, detail=''):
        nonlocal ok
        print(('PASS ' if cond else 'FAIL ') + what + (('  ' + detail) if detail and not cond else ''))
        ok = ok and cond

    for name, touch, want in (('per-frame fs::exists in a page draw', TOUCH_BAD, [('frame', 'TouchPage')]),
                              ('the same stat in the page-open hook', TOUCH_OK, []),
                              ('a 2-s clock in the page draw', TOUCH_TIMER, [('timer', 'TouchPage')]),
                              ('a 1-s clock re-armed with steady_clock::now()', TOUCH_TIMER_NOWCALL, [('timer', 'TouchPage')]),
                              ('a read-once stamp in the page draw', TOUCH_STAMP, []),
                              ('a read-once stamp tested as `!force && x_`', TOUCH_FORCESTAMP, []),
                              ('a stat after `if (click) return;`', TOUCH_AFTERCLICK, [('frame', 'TouchPage')]),
                              ('a click held in a local bool (its else runs per frame)', TOUCH_TAPVAR, [('frame', 'Scan')])):
        res, bad, stale, ix = run(_plant(touch), quiet=True)
        got = [(f[1], f[2][-1][0].name) for f in bad]
        expect('plant: %s -> %s' % (name, want or 'clean'), got == want, 'got %s' % ([fmt(ix, f) for f in bad],))
    res, bad, stale, ix = run(Tree('.', files={'src/launcher_mobile/mobile_main.cpp': PLANT_MACRO}), quiet=True)
    got = [(f[1], f[2][-1][0].name) for f in bad]
    expect('plant: a macro-dispatched page behind a head that returns true -> [frame MusicList]', got == [('frame', 'MusicList')],
           'got %s' % ([fmt(ix, f) for f in bad],))
    # the OPEN list: a line holds its finding (OPEN, not failing); a line no finding uses is stale (fails)
    res, bad, stale, ix = run(_plant(TOUCH_BAD), quiet=True, opened={('phone launcher', 'TouchPage>fs::exists'): 'planted'})
    expect('open: the line holds the per-frame stat', not bad and not stale and [f[3][0] for f in res] == ['OPEN'])
    res, bad, stale, ix = run(_plant(TOUCH_OK), quiet=True, opened={('phone launcher', 'TouchPage>fs::exists'): 'planted'})
    expect('open: the same line once the stat moved is stale', not bad and stale == [('OPEN', 'phone launcher', 'TouchPage>fs::exists')])
    # the past bug: LAUNCHOPT's base
    try:
        subprocess.run(['git', '-C', root, 'cat-file', '-e', PAST_REV + '^{commit}'], check=True, capture_output=True)
    except (subprocess.CalledProcessError, OSError):
        print('FAIL past bug: commit %s is not in this repository' % PAST_REV)
        return False
    tree = Tree(root, rev=PAST_REV)
    res, bad, stale, ix = run(tree, quiet=True, opened={})
    tree.close()
    for state, fn, word, what in PAST_EXPECT:
        hit = [f for f in bad if f[0] == 'phone launcher' and f[1] == state and any(c[0].name == fn for c in f[2]) and word in f[2][-1][2]]
        expect('past bug %s: %s (%s %s)' % (PAST_REV, what, state.upper(), fn), bool(hit))
    print('frame_io_lint selftest: %s' % ('ok' if ok else 'FAILED'))
    return ok


def main():
    a = sys.argv[1:]
    root = os.path.abspath(a[a.index('--root') + 1]) if '--root' in a else ROOT
    if '--selftest' in a:
        sys.exit(0 if selftest(root) else 1)
    rev = a[a.index('--rev') + 1] if '--rev' in a else None
    tree = Tree(root, rev=rev)
    if '--list' in a:
        for r in ROOTS:
            print('root: %s: %s in %s (index from %s)' % (r[0], r[3], r[2], r[1]))
        for k, v in ALLOW.items():
            print('allow: %s | %s - %s' % (k[0], k[1], v))
    res, bad, stale, ix = run(tree)
    tree.close()
    if '--list' in a:
        print('indexed: %d files, %d functions' % (len(ix.text), sum(len(v) for v in ix.by_file.values())))
        print('click widgets of ours: %s' % ', '.join(sorted(ix.click_own)))
    for r in ROOTS:
        if r[0] not in ix.walked:   # a root renamed or moved: the lint would pass on nothing
            print('ERROR root not found: %s %s in %s (update ROOTS)' % (r[0], r[3], r[2]))
            stale.append(('ROOT',) + r[:2])
    n_open = sum(1 for f in res if f[3] and f[3][0] == 'OPEN')
    print('frame_io_lint: %d root(s), %d file(s) indexed, %d finding(s), %d open (%s), %d allowed, %d stale line(s)%s'
          % (len(ROOTS), len(ix.text), len(bad), n_open, OPEN_FILE, len(res) - len(bad) - n_open, len(stale), (' at ' + rev) if rev else ''))
    sys.exit(1 if bad or stale else 0)


if __name__ == '__main__':
    main()
