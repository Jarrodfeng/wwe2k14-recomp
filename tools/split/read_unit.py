"""read_unit: a source file with its split parts expanded back in place.

A split (docs/research/s111/SPLITPLAN.md) moves whole runs of a big file into part files and leaves, at the exact
spot, one line  #include "dir/part.inc"  // split: part
This helper puts the part text back, so a tool that reads the parent by text sees the old file with the old line
numbers.  Only include lines that carry the `// split: NAME` marker are expanded (recursively); every other
#include stays as it is.

  from tools.split.read_unit import read_unit      (or put tools/split on sys.path)
  text = read_unit(root, "src/launcher/launcher_main.cpp")
  py -I tools\\split\\read_unit.py FILE      prints the expanded text to stdout
  py -I tools\\split\\read_unit.py --selftest

A converted header is read as its MODULE (S115 READPATH): SPLIT-4 (tools\\compile\\hook_units.py) moves a header's hook bodies,
mid-asm functions and JNI exports into <stem>.hooks.cpp beside it, so read_text / read_unit / read_path / line_map of a .h whose
hooks part exists give the header (parts expanded) and then the part, on the lines after the header's (no blank line between): the
header's own line numbers are unchanged and a tool that pins a hook body by reading the header finds it. part_files also returns those
hooks parts, so a tree walker that skips part files does not read a hook twice. A tool that needs the header ALONE (the split tools,
a restore check) passes header_only=True or uses expand_bytes.
"""
import os
import re
import sys
from pathlib import Path

MARK = re.compile(rb'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"[ \t]*//[ \t]*split:[ \t]*(\S+)[ \t]*\r?\n?$')


def expand_bytes(path, _depth=0):
    """Bytes of `path` with every marked include line replaced by that part's (expanded) bytes."""
    path = Path(path)
    if _depth > 8:
        raise RuntimeError("split include nesting too deep at " + str(path))
    out = []
    for line in path.read_bytes().splitlines(keepends=True):
        m = MARK.match(line)
        if not m:
            out.append(line)
            continue
        part = path.parent / m.group(1).decode("utf-8")
        if not part.is_file():
            raise FileNotFoundError("split part missing: %s (named in %s)" % (part, path))
        out.append(expand_bytes(part, _depth + 1))
    return b"".join(out)


HOOKS_PART = ".hooks.cpp"


def hooks_part(path):
    """The hooks part of a converted header: <stem>.hooks.cpp beside `path` when `path` is a .h and that file exists, else None."""
    p = Path(path)
    if p.suffix != ".h":
        return None
    part = p.with_name(p.name[:-2] + HOOKS_PART)
    return part if part.is_file() else None


def module_bytes(path, header_only=False):
    """expand_bytes(path); for a converted header (hooks_part) the part's expanded bytes follow on the next line (a line ending is
    added only when the header does not end with one). header_only=True: expand_bytes(path) alone."""
    data = expand_bytes(path)
    part = None if header_only else hooks_part(path)
    if part is None:
        return data
    if data and not data.endswith((b"\n", b"\r")):
        data += b"\r\n" if b"\r\n" in data else b"\n"
    return data + expand_bytes(part)


def read_text(path, errors="replace", header_only=False):
    """`path` with its parts expanded (a converted header with its hooks part after it: module_bytes), as text the way a text-mode
    open() / Path.read_text() gives it: UTF-8, every line ending (CRLF, a lone CR) turned into '\\n'. expand_bytes keeps the checkout's
    CRLF (core.autocrlf), so a tool that read the parent in text mode before the split and switched to expand_bytes().decode() sees
    '\\r\\n': its '\\n' anchors and `$` regexes stop matching without an error (the SPLIT-LAUNCHER review: 4 of ramp_menu_selftest's
    planted twins lost their anchors)."""
    return module_bytes(path, header_only).decode("utf-8", errors=errors).replace("\r\n", "\n").replace("\r", "\n")


def read_unit(root, rel, header_only=False):
    """The parent `rel` (under `root`) as text (read_text), parts expanded, line numbers equal to the pre-split file's (a converted
    header's hooks part follows its last line)."""
    return read_text(Path(root) / rel, header_only=header_only)


def read_path(path, crlf=False, header_only=False):
    """Like open(path, encoding='utf-8', errors='replace').read() but parts expanded (a converted header with its hooks part after it);
    line endings as the default text mode gives them (CRLF -> LF) unless crlf=True (as open(..., newline='') gives)."""
    if not crlf:
        return read_text(path, header_only=header_only)   # text mode: CRLF and lone CR become '\n'
    return module_bytes(path, header_only).decode("utf-8", errors="replace")   # newline='': the checkout's line endings kept


def part_files(src_dir, header_only=False):
    """Resolved Paths of every part file (marked include target) under `src_dir`, and every converted header's hooks part (unless
    header_only): a scanner that walks a tree reads each parent with read_unit / read_path and must then skip these, or it sees their
    text twice."""
    out = set()
    for dp, _, names in os.walk(str(src_dir)):
        for n in names:
            if not n.endswith((".h", ".cpp", ".inc", ".hpp", ".c")):
                continue
            p = Path(dp) / n
            if not header_only and n.endswith(".h") and hooks_part(p) is not None:
                out.add(hooks_part(p).resolve())
            try:
                data = p.read_bytes()
            except OSError:
                continue
            if b"split:" not in data:
                continue
            for line in data.splitlines():
                m = MARK.match(line)
                if m:
                    out.add((p.parent / m.group(1).decode("utf-8")).resolve())
    return out


_PART_EXTS = (".h", ".cpp", ".inc", ".hpp", ".c")
_DIR_MARKS = {}   # folder (str) -> [(includer Path, 1-based line, resolved target Path)]: the marked include lines of the files directly in it


def _dir_marks(d):
    key = str(d)
    if key not in _DIR_MARKS:
        out = []
        try:
            names = sorted(os.listdir(key))
        except OSError:
            names = []
        for n in names:
            if not n.endswith(_PART_EXTS):
                continue
            p = Path(d) / n
            try:
                data = p.read_bytes()
            except OSError:
                continue
            if b"split:" not in data:
                continue
            for i, line in enumerate(data.splitlines(), 1):
                m = MARK.match(line)
                if m:
                    out.append((p, i, (p.parent / m.group(1).decode("utf-8")).resolve()))
        _DIR_MARKS[key] = out
    return _DIR_MARKS[key]


def includer_of(path, levels=3):
    """(includer Path, 1-based line of its `// split:` include line) of part file `path`; None when no file in path's folder or the
    `levels` - 1 folders above it pulls `path` in through a marked include (any file that is not a split part, e.g. an unmarked .inc)."""
    path = Path(path).resolve()
    d = path.parent
    for _ in range(levels):
        for inc, line, target in _dir_marks(d):
            if target == path:
                return inc, line
        if d.parent == d:
            break
        d = d.parent
    return None


def unit_of(path):
    """The split parent a part belongs to (its includer's includer ..., the file the build includes): reader/registry.inc -> reader.h.
    `path` itself (resolved) when it is no part. A tool that keys anything by file name keys a part by this."""
    p = Path(path).resolve()
    seen = set()
    while p not in seen:
        seen.add(p)
        inc = includer_of(p)
        if inc is None:
            return p
        p = inc[0].resolve()
    return p


def line_map(path, _depth=0, header_only=False):
    """[(file, line_no)] for every line of the expanded `path` (read_text's lines: a converted header's hooks part lines follow, each
    mapped to the part file; header_only=True: the header's alone), in order (file is a Path, line_no 1-based)."""
    path = Path(path)
    if _depth > 8:
        raise RuntimeError("split include nesting too deep at " + str(path))
    out = []
    for n, line in enumerate(path.read_bytes().splitlines(keepends=True), 1):
        m = MARK.match(line)
        if not m:
            out.append((path, n))
            continue
        out.extend(line_map(path.parent / m.group(1).decode("utf-8"), _depth + 1, True))
    part = None if header_only or _depth else hooks_part(path)
    if part is not None:
        out.extend(line_map(part, 1, True))
    return out


def _selftest():
    """The module twin: a planted converted header whose hook body lives only in its part; the module form holds it (read_path,
    read_text, read_unit, crlf, line_map naming the part's own line, part_files skipping the part), header_only does not."""
    import tempfile
    bad = []
    d = Path(tempfile.mkdtemp(prefix="read_unit_"))
    (d / "src").mkdir()
    (d / "src" / "a.h").write_bytes(b"#pragma once\r\nREX_EXTERN(sub_1);\r\n")
    (d / "src" / "a.hooks.cpp").write_bytes(b"#include \"a.h\"\r\nREX_HOOK_RAW(sub_1) { body(); }\r\n")
    (d / "src" / "b.h").write_bytes(b"plain")   # no part, no trailing newline: unchanged
    body = "REX_HOOK_RAW(sub_1) { body(); }"
    h = d / "src" / "a.h"
    want = "#pragma once\nREX_EXTERN(sub_1);\n#include \"a.h\"\n" + body + "\n"
    if read_path(h) != want:
        bad.append("read_path(module) = %r" % read_path(h))
    if body in read_path(h, header_only=True):
        bad.append("read_path(header_only) holds the part's hook body")
    if read_text(h) != want or read_unit(d, "src/a.h") != want:
        bad.append("read_text / read_unit miss the part")
    if body + "\r\n" not in read_path(h, crlf=True) or "\r\n\r\n" in read_path(h, crlf=True):
        bad.append("read_path(crlf) = %r" % read_path(h, crlf=True))
    lm = line_map(h)
    if len(lm) != 4 or lm[3] != (d / "src" / "a.hooks.cpp", 2) or len(line_map(h, header_only=True)) != 2:
        bad.append("line_map = %r" % lm)
    if (d / "src" / "a.hooks.cpp").resolve() not in part_files(d / "src") or part_files(d / "src", header_only=True):
        bad.append("part_files does not name the hooks part")
    if read_path(d / "src" / "b.h") != "plain" or line_map(d / "src" / "b.h") != [(d / "src" / "b.h", 1)]:
        bad.append("a header with no part changed")
    for b in bad:
        print("FAIL " + b)
    print("read_unit selftest: %s" % ("PASS" if not bad else "FAIL (%d)" % len(bad)))
    return 1 if bad else 0


def locate(root, rel, line):
    """Where expanded line `line` (1-based, as read_unit counts it) of parent `rel` lives: 'rel/of/part.inc:LINE'
    (relative to `root`, forward slashes); the parent's own 'rel:LINE' when it is not in a part."""
    m = line_map(Path(root) / rel)
    if not 1 <= line <= len(m):
        return "%s:%d" % (rel, line)
    f, n = m[line - 1]
    try:
        f = f.resolve().relative_to(Path(root).resolve())
    except ValueError:
        pass
    return "%s:%d" % (str(f).replace("\\", "/"), n)


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        sys.exit(_selftest())
    if len(sys.argv) == 4 and sys.argv[1] == "--locate":
        sys.exit(print(locate(".", sys.argv[2], int(sys.argv[3]))))
    if len(sys.argv) != 2:
        sys.exit("usage: read_unit.py FILE   |   read_unit.py --locate FILE LINE   (run from the repo root)")
    sys.stdout.buffer.write(expand_bytes(sys.argv[1]))
