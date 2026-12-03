"""S114 ROWNAMES: rewrite the mouse rule rows as designated initialisers, so a struct field can never shift a row again.

The rows of src\\mouse_rules\\*.inc (kRules: one `Rule` per row) and every positional `Cells{...}` / `Value{...}` / `Strip{...}` /
`Adapter{...}` / `Axis{...}` aggregate in src\\mouse_mixin_page_rules.h and src\\mouse_rules\\*.h are rewritten as
`{.name = ..., .hook = ..., ...}` in declaration order, leaving out every field equal to its default (C++20: designated initialisers must
follow declaration order and cannot mix with positional ones). The field order and the defaults are READ from the struct definitions in
src\\mouse_mixin_page_rules.h (never copied here), so a new field needs no change in this tool. Already-designated rows stay as they are
(a positional nested value inside one is converted); an aggregate with a comment inside its braces is not touched and is listed.

  py -I tools\\menus\\rows_by_name.py            # rewrite in place, print a count per file
  py -I tools\\menus\\rows_by_name.py --check    # write nothing, exit 1 when a positional aggregate is left (the lint's engine)
  py -I tools\\menus\\rows_by_name.py --selftest # planted cases

Proof that a rewrite changes nothing: tools\\menus\\rules_dump (the dump of every kRules field, byte-identical before and after).
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / "src" / "mouse_mixin_page_rules.h"
RULES_DIR = ROOT / "src" / "mouse_rules"
STRUCTS = ("Rule", "Cells", "Value", "Strip", "Adapter", "Axis")
SCAN_TYPES = set(STRUCTS)
WIDTH = 140
BRK = "\x01"  # a place a long row may be wrapped (after a ", ")


# ---------------------------------------------------------------------------------------------------------------- tokens
class Tok:
    __slots__ = ("kind", "text", "start", "end")

    def __init__(self, kind: str, text: str, start: int):
        self.kind, self.text, self.start, self.end = kind, text, start, start + len(text)


_TOKEN = re.compile(
    r"""(?P<ws>\s+)|(?P<lc>//[^\n]*)|(?P<bc>/\*.*?\*/)|(?P<str>(?:u8|u|U|L)?"(?:\\.|[^"\\\n])*")|(?P<chr>'(?:\\.|[^'\\\n])*')
        |(?P<num>(?:0[xX][0-9a-fA-F']+|\d[\d']*(?:\.\d*)?(?:[eE][-+]?\d+)?)[uUlLfF]*)|(?P<id>[A-Za-z_]\w*)|(?P<op>::|->|.)""",
    re.S | re.X)


def tokenize(src: str) -> list[Tok]:
    out = []
    for m in _TOKEN.finditer(src):
        out.append(Tok(m.lastgroup, m.group(), m.start()))
    return out


def is_sig(t: Tok) -> bool:
    return t.kind not in ("ws", "lc", "bc")


def match_close(toks: list[Tok], i: int) -> int:
    """Index of the bracket closing the one at toks[i] ((), [], {} only)."""
    pairs = {"(": ")", "[": "]", "{": "}"}
    stack = [pairs[toks[i].text]]
    j = i + 1
    while j < len(toks):
        t = toks[j]
        if t.kind == "op":
            if t.text in pairs:
                stack.append(pairs[t.text])
            elif t.text in (")", "]", "}"):
                if t.text != stack[-1]:
                    return -1
                stack.pop()
                if not stack:
                    return j
        j += 1
    return -1


def template_end(toks: list[Tok], i: int) -> int:
    """toks[i] is `<` right after an identifier: the index of its closing `>` when it is a template argument list, else -1."""
    depth, j = 0, i
    while j < len(toks):
        t = toks[j]
        if t.kind in ("ws",):
            j += 1
            continue
        if t.kind == "op":
            if t.text == "<":
                depth += 1
            elif t.text == ">":
                depth -= 1
                if depth == 0:
                    return j
            elif t.text not in (",", "::", "-", "*", "&"):
                return -1
        elif t.kind not in ("id", "num"):
            return -1
        j += 1
    return -1


# ---------------------------------------------------------------------------------------------------------------- structs
class Field:
    def __init__(self, name: str, type_name: str, default: str | None):
        self.name, self.type, self.default = name, type_name, default  # default None = no initialiser (value-initialised)


def _split_top(toks: list[Tok], sep: str) -> list[list[Tok]]:
    parts, cur, depth = [], [], 0
    for t in toks:
        if t.kind == "op":
            if t.text in "([{":
                depth += 1
            elif t.text in ")]}":
                depth -= 1
            elif t.text == sep and depth == 0:
                parts.append(cur)
                cur = []
                continue
        cur.append(t)
    parts.append(cur)
    return parts


def _joined(toks: list[Tok]) -> str:
    """The tokens' text with the original spacing, newlines collapsed to one space, comments refused by the callers."""
    s = ""
    for t in toks:
        s += (" " if "\n" in t.text else t.text) if t.kind == "ws" else t.text
    return s.strip()


def parse_structs(header_text: str) -> dict[str, list[Field]]:
    toks = [t for t in tokenize(header_text) if t.kind not in ("lc", "bc")]
    out: dict[str, list[Field]] = {}
    i = 0
    while i < len(toks):
        if toks[i].kind == "id" and toks[i].text == "struct":
            j = i + 1
            while j < len(toks) and toks[j].kind == "ws":
                j += 1
            name = toks[j].text if j < len(toks) and toks[j].kind == "id" else ""
            k = j + 1
            while k < len(toks) and toks[k].kind == "ws":
                k += 1
            if name in STRUCTS and k < len(toks) and toks[k].text == "{":
                e = match_close(toks, k)
                out[name] = _parse_body(toks[k + 1:e])
                i = e
        i += 1
    for n in STRUCTS:
        if n not in out:
            raise SystemExit(f"rows_by_name: struct {n} not found in {HEADER}")
    return out


def _parse_body(body: list[Tok]) -> list[Field]:
    fields: list[Field] = []
    for decl in _split_top(body, ";"):
        sig = [t for t in decl if is_sig(t)]
        if not sig:
            continue
        txt = [t.text for t in sig]
        if "(" in txt and txt[txt.index("(") + 1:txt.index("(") + 2] == ["*"]:  # a function pointer: type (*name)(...) = init
            p = txt.index("(")
            name = txt[p + 2]
            dflt = None
            if "=" in txt:
                dflt = "".join(txt[len(txt) - 1 - txt[::-1].index("=") + 1:])
            fields.append(Field(name, "fnptr", dflt))
            continue
        if "(" in txt:  # a method: not a field
            continue
        decls = _split_top(sig, ",")
        first = decls[0]
        ft = [t.text for t in first]
        cut = len(ft)
        for k, w in enumerate(ft):
            if w in ("=", "{"):
                cut = k
                break
        type_name = " ".join(ft[:cut - 1])
        base_type = [w for w in ft[:cut - 1] if w not in ("const", "constexpr", "static", "inline")]
        tname = base_type[-1] if base_type else ""
        fields.append(Field(ft[cut - 1], tname, _init_text(ft[cut:])))
        for d in decls[1:]:
            dt = [t.text for t in d]
            c2 = len(dt)
            for k, w in enumerate(dt):
                if w in ("=", "{"):
                    c2 = k
                    break
            fields.append(Field(dt[c2 - 1], tname, _init_text(dt[c2:])))
    return fields


def _init_text(ft: list[str]) -> str | None:
    if not ft:
        return None
    if ft[0] == "=":
        return "".join(ft[1:])
    return "".join(ft)  # {} / {x}


_INT = re.compile(r"^(-?)(0[xX][0-9a-fA-F]+|\d+)[uUlL]*$")


def norm(s: str | None) -> str:
    """A normal form of a scalar / empty-aggregate text, for the 'equals its default' test."""
    if s is None:
        return "0"
    s = re.sub(r"\s+", "", s)
    m = _INT.match(s)
    if m:
        v = int(m.group(2), 0)
        return str(-v if m.group(1) else v)
    if s in ("false", "nullptr", "{}"):
        return "0"
    if s == "true":
        return "1"
    s = re.sub(r"^[A-Za-z_][\w:]*\{\}$", "0", s)  # Cells{} / mr::Axis{}
    return s


# ---------------------------------------------------------------------------------------------------------------- groups
class Arg:
    def __init__(self, toks: list[Tok], designator: str | None):
        self.toks = toks  # significant range with the ws / comments between (first and last are significant)
        self.designator = designator
        self.has_comment = any(t.kind in ("lc", "bc") for t in toks)

    def text(self) -> str:
        return _joined(self.toks)


def parse_group(toks: list[Tok], lb: int, rb: int) -> list[Arg]:
    """The args of the brace group toks[lb]..toks[rb]."""
    args: list[Arg] = []
    cur: list[Tok] = []
    depth = 0
    j = lb + 1
    while j < rb:
        t = toks[j]
        if t.kind == "op" and t.text in "([{":
            e = match_close(toks, j)
            cur.extend(toks[j:e + 1])
            j = e + 1
            continue
        if t.kind == "op" and t.text == "<" and j > 0 and toks[j - 1].kind == "id":
            e = template_end(toks, j)
            if e > 0:
                cur.extend(toks[j:e + 1])
                j = e + 1
                continue
        if t.kind == "op" and t.text == ",":
            args.append(_mk_arg(cur))
            cur = []
        else:
            cur.append(t)
        j += 1
    if any(is_sig(t) for t in cur):
        args.append(_mk_arg(cur))
    return [a for a in args if a is not None]


def _mk_arg(cur: list[Tok]) -> Arg | None:
    a = 0
    while a < len(cur) and not is_sig(cur[a]):
        a += 1
    b = len(cur)
    while b > a and not is_sig(cur[b - 1]):
        b -= 1
    core = cur[a:b]
    if not core:
        return None
    lead_comments = [t for t in cur[:a] + cur[b:] if t.kind in ("lc", "bc")]
    arg = Arg(core, None)
    if lead_comments:
        arg.has_comment = True
    if core[0].text == "." and len(core) > 2 and core[1].kind == "id":
        k = 2
        while k < len(core) and core[k].kind == "ws":
            k += 1
        if k < len(core) and core[k].text == "=":
            arg.designator = core[1].text
            arg.toks = core[k + 1:]
            while arg.toks and arg.toks[0].kind == "ws":
                arg.toks = arg.toks[1:]
    return arg


def brace_value(arg: Arg):
    """(prefix text, lb index in arg.toks, rb index) when the arg is `Type{...}` or `{...}` ending at its last token, else None."""
    toks = arg.toks
    for j, t in enumerate(toks):
        if t.kind == "op" and t.text == "{":
            if match_close(toks, j) == len(toks) - 1 and all(u.kind in ("id", "ws") or u.text == "::" for u in toks[:j]):
                return _joined(toks[:j]), j, len(toks) - 1
            return None
        if t.kind == "op" and t.text in "([":
            return None
    return None


def is_positional(toks: list[Tok], lb: int, rb: int) -> bool:
    for t in toks[lb + 1:rb]:
        if is_sig(t):
            return t.text != "."
    return False  # empty


# ---------------------------------------------------------------------------------------------------------------- render
class Stats:
    def __init__(self):
        self.rows = 0      # top-level Rule rows converted
        self.nested = 0    # nested / declared aggregates converted
        self.skipped: list[str] = []


def render(structs, sname: str, args: list[Arg], st: Stats, where: str) -> str | None:
    """The designated initialiser text (with break marks) of the positional args of struct sname; None = a comment in the way."""
    fields = structs[sname]
    if len(args) > len(fields):
        raise SystemExit(f"rows_by_name: {where}: {len(args)} initialisers for {sname} ({len(fields)} fields)")
    pieces = []
    for a, f in zip(args, fields):
        if a.has_comment:
            st.skipped.append(f"{where}: a comment inside {sname}'s braces")
            return None
        val = a.text()
        bv = brace_value(a) if f.type in STRUCTS else None
        mandatory = f.default is None  # no initialiser: the row names it whenever it supplies it
        if bv:
            prefix, lb, rb = bv
            inner = a.toks
            if is_positional(inner, lb, rb):
                sub = render(structs, f.type, parse_group(inner, lb, rb), st, where)
                if sub is None:
                    return None
                st.nested += 1
                val = prefix + sub
            else:
                val = a.text()  # already designated: kept
            if norm(val) == norm(f.default) and not mandatory:
                continue
        elif norm(val) == norm(f.default) and not mandatory:
            continue
        pieces.append(f".{f.name} = {val}")
    return "{" + (("," + BRK).join(pieces)) + "}"


def wrap(text: str, col: int, indent: int, trailer: int = 2) -> str:
    chunks = text.split(BRK)
    out, cur = [], col
    line = ""
    for k, c in enumerate(chunks):
        add = c if k == 0 else " " + c
        last = k == len(chunks) - 1
        if k and cur + len(add) + (trailer if last else 0) > WIDTH:
            out.append(line)
            line = " " * indent + c
            cur = indent + len(c)
        else:
            line += add
            cur += len(add)
    out.append(line)
    return "\n".join(out)


def line_indent(src: str, pos: int) -> int:
    s = src.rfind("\n", 0, pos) + 1
    n = 0
    while s + n < len(src) and src[s + n] == " ":
        n += 1
    return n


def col_of(src: str, pos: int) -> int:
    return pos - (src.rfind("\n", 0, pos) + 1)


# ---------------------------------------------------------------------------------------------------------------- files
def convert_text(src: str, kind: str, structs, where: str, st: Stats, check: list | None = None) -> str:
    """kind 'inc': the file is the body of kRules (every top-level {..} a Rule row); 'h': find typed / declared aggregates."""
    toks = tokenize(src)
    edits: list[tuple[int, int, str]] = []  # (start, end, text) of the brace span

    def do_group(sname: str, lb: int, rb: int, top: bool):
        args = parse_group(toks, lb, rb)
        if not args or not is_positional(toks, lb, rb):
            # designated (or empty): convert positional nested values of struct-typed fields only
            if args and sname == "Rule":
                fl = {f.name: f for f in structs["Rule"]}
                for a in args:
                    f = fl.get(a.designator or "")
                    bv = brace_value(a) if f and f.type in STRUCTS and not a.has_comment else None
                    if bv and is_positional(a.toks, bv[1], bv[2]):
                        if check is not None:
                            check.append(f"{where}:{src.count(chr(10), 0, a.toks[bv[1]].start) + 1}: positional {f.type}{{...}}")
                        sub = render(structs, f.type, parse_group(a.toks, bv[1], bv[2]), st, where)
                        if sub is not None:
                            st.nested += 1
                            edits.append((a.toks[bv[1]].start, a.toks[bv[2]].end, sub.replace(BRK, " ")))
            return
        if check is not None:
            check.append(f"{where}:{src.count(chr(10), 0, toks[lb].start) + 1}: positional {sname}{{...}}")
        text = render(structs, sname, args, st, f"{where}:{src.count(chr(10), 0, toks[lb].start) + 1}")
        if text is None:
            return
        pos = toks[lb].start
        ind = line_indent(src, pos)
        new = wrap(text, col_of(src, pos), ind + (1 if top else 4))
        if top:
            st.rows += 1
        else:
            st.nested += 1
        edits.append((pos, toks[rb].end, new))

    if kind == "inc":
        j = 0
        while j < len(toks):
            if toks[j].kind == "op" and toks[j].text == "{":
                e = match_close(toks, j)
                do_group("Rule", j, e, True)
                j = e + 1
            else:
                j += 1
    else:
        j = 0
        while j < len(toks):
            t = toks[j]
            if t.kind == "id" and t.text in SCAN_TYPES:
                p = j - 1
                while p >= 0 and not is_sig(toks[p]):
                    p -= 1
                prev = toks[p].text if p >= 0 else ""
                skip = prev in ("struct", "class", "enum", "using")
                if prev == "::" and p >= 1 and toks[p - 1].text == "cf":
                    skip = True  # the colour field's own Axis
                n = j + 1
                while n < len(toks) and not is_sig(toks[n]):
                    n += 1
                if not skip and n < len(toks):
                    if toks[n].text == "{":
                        e = match_close(toks, n)
                        do_group(t.text, n, e, False)
                        j = e
                    elif toks[n].kind == "id":  # `Adapter kName{...}`
                        m = n + 1
                        while m < len(toks) and not is_sig(toks[m]):
                            m += 1
                        if m < len(toks) and toks[m].text == "{":
                            e = match_close(toks, m)
                            do_group(t.text, m, e, False)
                            j = e
            j += 1
    # an aggregate nested inside a converted one is part of its text: drop inner edits that lie within an outer edit
    edits.sort()
    keep: list[tuple[int, int, str]] = []
    for ed in edits:
        if keep and ed[0] < keep[-1][1]:
            continue
        keep.append(ed)
    for s, e, txt in reversed(keep):
        src = src[:s] + txt + src[e:]
    return src


def rule_files() -> list[tuple[Path, str]]:
    out: list[tuple[Path, str]] = [(HEADER, "h")]
    for p in sorted(RULES_DIR.iterdir()):
        n = p.name
        if n.endswith("_sdk.h") or n.endswith("_hooks.inc"):
            continue
        if p.suffix == ".inc":
            out.append((p, "inc"))
        elif p.suffix == ".h":
            out.append((p, "h"))
    return out


def load_structs():
    return parse_structs(HEADER.read_text(encoding="utf-8", errors="replace"))


def find_positional(files: list[tuple[Path, str]] | None = None) -> list[str]:
    """Every positional aggregate left in the rule files (the lint's engine)."""
    structs = load_structs()
    found: list[str] = []
    for p, kind in files or rule_files():
        convert_text(p.read_text(encoding="utf-8", errors="replace"), kind, structs, p.relative_to(ROOT).as_posix(), Stats(), found)
    return found


def main(argv: list[str]) -> int:
    if "--selftest" in argv:
        return selftest()
    structs = load_structs()
    check = "--check" in argv
    total = Stats()
    left: list[str] = []
    for p, kind in rule_files():
        raw = p.read_bytes()
        src = raw.decode("utf-8", errors="replace")
        crlf = "\r\n" in src
        s = src.replace("\r\n", "\n")
        st = Stats()
        new = convert_text(s, kind, structs, p.relative_to(ROOT).as_posix(), st, left if check else None)
        total.rows += st.rows
        total.nested += st.nested
        total.skipped += st.skipped
        if new != s and not check:
            p.write_bytes((new.replace("\n", "\r\n") if crlf else new).encode("utf-8"))
        if st.rows or st.nested:
            print(f"{p.relative_to(ROOT).as_posix()}: {st.rows} rows, {st.nested} nested")
    print(f"total: {total.rows} rows, {total.nested} nested aggregates")
    for s in total.skipped:
        print("SKIPPED", s)
    if check:
        for f in left:
            print("POSITIONAL", f)
        return 1 if left else 0
    return 0


# ---------------------------------------------------------------------------------------------------------------- selftest
def selftest() -> int:
    structs = load_structs()
    fails = 0

    def expect(label: str, got, want):
        nonlocal fails
        if got != want:
            fails += 1
            print(f"FAIL {label}\n  got : {got!r}\n  want: {want!r}")

    row = '{"x", Hook::MixinFill, 0x821B5078, 28, kMixinRow, kNoAxis, 0, true,\n Cells{48, 1064, 1, 0, -1, -1, true, 0, -1}, "n", 0, 0, nullptr,\n Value{.rows = 8}},\n'
    out = convert_text(row, "inc", structs, "t", Stats())
    expect("row", re.sub(r"\s+", " ", out),'{.name = "x", .hook = Hook::MixinFill, .page_vt = 0x821B5078, .page_off = 28, .row = kMixinRow, '
           '.col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = 1064, .settled = true}, '
           '.note = "n", .value = Value{.rows = 8}}, ')
    found: list[str] = []
    convert_text(row, "inc", structs, "t", Stats(), found)
    expect("planted positional row is found", len(found), 1)
    found = []
    convert_text(out, "inc", structs, "t", Stats(), found)
    expect("the converted row is clean", found, [])
    found = []
    convert_text('inline constexpr Adapter kA{nullptr, nullptr, &S, &T};\ninline constexpr Adapter kB{.element = &E};\n', "h", structs, "t", Stats(), found)
    expect("positional Adapter declaration found, designated not", len(found), 1)
    found = []
    convert_text("g.ax = cf::Axis{a, b, c, d};\nstruct Axis {\n  int cur = 0;\n};\n", "h", structs, "t", Stats(), found)
    expect("another namespace's Axis and the struct definition are not rows", found, [])
    print("rows_by_name selftest:", "ok" if not fails else f"{fails} FAILED")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
