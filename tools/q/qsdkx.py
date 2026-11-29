"""qsdkx: `q ours --sdk ...` and `q sdk export|text` = the ReXGlue SDK's guest-visible side (S111 QSDK): which SDK function answers an import the game calls, whether it is a
stub, and a plain text search over the SDK source (strings, comments, the export_table.inc files included, which the lexer index of `q sdk` does not read).

    py tools/q/q.py sdk export NAME              the export NAME (an import of the game: NtQueryInformationFile, XamContentCreateEx ...) -> its module / ordinal (export_table.inc),
                                                 its registration (REX_EXPORT / REX_EXPORT_STUB / REX_EXPORT_STUB_RETURN, file:line), the implementing function (file:first-last),
                                                 the status (IMPLEMENTED / STUB / NOT REGISTERED), every unimplemented / stub / unsupported marker in the body, and the switch cases
                                                 (the information classes) with their status, plus the labels a helper accepts that the body's switch does not handle
    py tools/q/q.py sdk body NAME                the source of that implementation
    py tools/q/q.py sdk text WORD [WORD..] [-E] [--and] [--in PATH] [--all]   raw text search of the SDK's src + include (whole word for an identifier-like word, case-sensitive)
    py tools/q/q.py ours --sdk fn|body|text|def|refs|callers|outline ...     the same through `q ours`: fn = export, def/refs/callers = the lexer index, outline FILE = its definitions
There is NO index of its own: the SDK's kernel tree is ~1000 files, read live in ~1 s, so the answer is always the checkout's current text (the git HEAD is in the header; the lexer
index behind def / refs / callers refreshes itself on every call, see qsdk.py). Read-only. Nothing is copied; only SDK file paths and lines are printed.
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

EXTS = ('.h', '.hpp', '.cpp', '.inl', '.inc', '.cc', '.c')
TREES = ('src', 'include')
XE_EXPORT = re.compile(r'^\s*XE_EXPORT\(\s*(\w+)\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*(\w+)\s*,\s*(\w+)\s*\)', re.M)
REG_FULL = re.compile(r'^\s*REX_EXPORT\(\s*(?:__imp__)?(\w+)\s*,\s*([\w:]+)\s*\)', re.M)
REG_STUB = re.compile(r'^\s*REX_EXPORT_STUB\(\s*(?:__imp__)?(\w+)\s*\)', re.M)
REG_STUB_RET = re.compile(r'^\s*REX_EXPORT_STUB_RETURN\(\s*(?:__imp__)?(\w+)\s*,\s*([^)]*)\)', re.M)
STRONG = re.compile(r'(?i)unimplemented|not implemented|not yet implemented|\bstub\b|\[stub\]|not supported|unsupported|assert_always|assert_unhandled|TODO\b')
UNIMPL = re.compile(r'(?i)unimplemented|not implemented|not yet implemented')
CASE = re.compile(r'^\s*(case\s+([\w:]+)\s*:|default\s*:)')


class SdkxError(Exception):
    pass


def sdk_root(root=ROOT):
    import qx5
    sdk = qx5.sdk_root(root)
    if not sdk or not os.path.isdir(sdk):
        raise SdkxError('q sdk: the SDK source was not found (thirdparty/rexglue-sdk-src in this checkout or the main one)')
    return sdk


def sdk_head(sdk):
    try:
        r = subprocess.run(['git', '-C', sdk, 'rev-parse', '--short=10', 'HEAD'], capture_output=True, text=True, timeout=20)
        return r.stdout.strip() if r.returncode == 0 else '?'
    except (OSError, subprocess.SubprocessError):
        return '?'


def load(sdk):
    """{rel path: [lines]} of every source file of src + include (live, a ~1 s read)"""
    files = {}
    for top in TREES:
        base = os.path.join(sdk, top)
        for dp, dn, fn in os.walk(base):
            dn[:] = [d for d in dn if d not in ('.git', '__pycache__')]
            for f in fn:
                if f.endswith(EXTS):
                    fp = os.path.join(dp, f)
                    try:
                        with open(fp, encoding='utf-8', errors='replace') as h:
                            files[os.path.relpath(fp, sdk).replace('\\', '/')] = h.read().split('\n')
                    except OSError:
                        continue
    return files


def lineno(text, pos):
    return text.count('\n', 0, pos) + 1


def registry(files):
    """-> (exports {name: [(module, ordinal, kind, file, line)]}, regs {name: [(how, target, file, line)]})"""
    exports, regs = {}, {}
    for rel, lines in files.items():
        text = '\n'.join(lines)
        if 'XE_EXPORT' in text and os.path.basename(rel).startswith('export_table'):
            for m in XE_EXPORT.finditer(text):
                exports.setdefault(m.group(3), []).append((m.group(1), m.group(2), m.group(4), rel, lineno(text, m.start(1))))
        if 'REX_EXPORT' in text:
            for m in REG_FULL.finditer(text):
                regs.setdefault(m.group(1), []).append(('REX_EXPORT', m.group(2), rel, lineno(text, m.start(1))))
            for m in REG_STUB.finditer(text):
                regs.setdefault(m.group(1), []).append(('REX_EXPORT_STUB', '', rel, lineno(text, m.start(1))))
            for m in REG_STUB_RET.finditer(text):
                regs.setdefault(m.group(1), []).append(('REX_EXPORT_STUB_RETURN', m.group(2).strip(), rel, lineno(text, m.start(1))))
    return exports, regs


def blank_code(lines):
    """the lines with string / char literals and comments blanked (a brace in them must not count); same line count"""
    out, in_block = [], False
    for ln in lines:
        s, i, n, buf = ln, 0, len(ln), []
        while i < n:
            c = s[i]
            if in_block:
                if s.startswith('*/', i):
                    in_block = False
                    buf.append('  ')
                    i += 2
                else:
                    buf.append(' ')
                    i += 1
            elif s.startswith('/*', i):
                in_block = True
                buf.append('  ')
                i += 2
            elif s.startswith('//', i):
                break
            elif c in '"\'':
                j = i + 1
                while j < n and s[j] != c:
                    j += 2 if s[j] == '\\' else 1
                buf.append(' ' * (min(j, n - 1) - i + 1))
                i = j + 1
            else:
                buf.append(c)
                i += 1
        out.append(''.join(buf))
    return out


def find_fn(files, short, prefer=None):
    """definitions of function `short`: [(file, first line, last line)] (a name at the start of a definition, its parameter list followed by `{` before any `;`); the file `prefer` first"""
    hits = []
    for rel, lines in files.items():
        if short not in '\n'.join(lines):
            continue
        code = blank_code(lines)
        for i, ln in enumerate(code):
            if not ln or ln[0] in ' \t#}':
                continue
            if not re.match(r'[\w:<>,\*&~\s]*\b' + re.escape(short) + r'\s*\(', ln):
                continue
            depth, j, opened, ok = 0, i, False, False
            while j < len(code):
                for ch in code[j]:
                    if not opened and ch == ';':
                        break
                    if ch == '{':
                        opened, depth = True, depth + 1
                    elif ch == '}':
                        depth -= 1
                    if opened and depth == 0:
                        ok = True
                        break
                else:
                    j += 1
                    if j - i > 900:
                        break
                    continue
                break
            if ok:
                hits.append((rel, i + 1, j + 1))
    hits.sort(key=lambda h: (h[0] != prefer, h[0], h[1]))
    return hits


def unquote(s):
    m = re.search(r'"([^"]*)"', s)
    return m.group(1) if m else s.strip()


def case_report(lines, first, last):
    """-> [(labels, status, first line, evidence text)] for the switch cases of the body first..last (1-based): consecutive labels share a block"""
    out, i = [], first - 1
    body = lines[first - 1:last]
    idx = [k for k, ln in enumerate(body) if CASE.match(ln)]
    k = 0
    while k < len(idx):
        labels = []
        s = idx[k]
        while k < len(idx):
            m = CASE.match(body[idx[k]])
            labels.append(m.group(2) or 'default')
            nxt = idx[k + 1] if k + 1 < len(idx) else len(body)
            blk = body[idx[k] + 1:nxt]
            k += 1
            if any(b.strip() for b in blk if not b.strip().startswith('//')):
                break
        blk_text = body[s:nxt]
        status, ev = 'ok', ''
        for off, b in enumerate(blk_text):
            m = STRONG.search(b)
            if m and 'TODO' not in m.group(0):        # a TODO comment alone is not a status
                kind = 'UNIMPLEMENTED' if UNIMPL.search(' '.join(blk_text[off:off + 2])) else 'STUB' if re.search(r'(?i)stub', m.group(0)) else 'unsupported'
                if status == 'ok' or kind in ('UNIMPLEMENTED', 'STUB'):
                    prev = blk_text[off - 1].strip() + ' ' if off and b.strip().startswith('"') else ''
                    status, ev = kind, f'{first + s + off}: {prev}{b.strip()}'
                    if kind in ('UNIMPLEMENTED', 'STUB'):
                        break
        if status == 'ok' and re.search(r'X_STATUS_INVALID_\w+|X_STATUS_NOT_IMPLEMENTED|X_STATUS_NOT_SUPPORTED', '\n'.join(blk_text)) and 'default' in labels:
            status, ev = 'unsupported', f'{first + s}: default case returns an error status'
        out.append((labels, status, first + s, ev))
    return out


def helper_labels(files, rel, lines, first, last):
    """labels a helper of the SAME file called from the body switches over, which the body itself does not handle: [(helper, line, [labels])]"""
    body_text = '\n'.join(lines[first - 1:last])
    mine = {l for lab, _, _, _ in case_report(lines, first, last) for l in lab}
    res = []
    for m in set(re.findall(r'\b([A-Za-z_]\w*)\s*\(', body_text)):
        for h in find_fn({rel: lines}, m):
            if h[1] > last or h[2] < first:
                labs = [l for lab, _, _, _ in case_report(lines, h[1], h[2]) for l in lab if l != 'default' and l not in mine]
                if labs and any(CASE.match(x) for x in lines[h[1] - 1:h[2]]):
                    res.append((m, h[1], labs))
    return res


def export_answer(files, name, hdr):
    exports, regs = registry(files)
    ex, rg = exports.get(name, []), regs.get(name, [])
    out = []
    if not ex and not rg:
        near = sorted(n for n in set(exports) | set(regs) if name.lower() in n.lower())
        return [f'sdk export {name}: no such export in export_table.inc and no registration  {hdr}'] + ([f'  names containing it ({len(near)}): ' + ', '.join(near[:20]) + (' ...' if len(near) > 20 else '')] if near else [])
    out.append(f'sdk export {name}  {hdr}')
    for mod, ordn, kind, rel, ln in ex:
        out.append(f'  export table: {mod} ordinal {ordn} {kind}   ({rel}:{ln})')
    if not rg:
        out.append('  registration: NONE: in the export table, but no REX_EXPORT / REX_EXPORT_STUB for it anywhere in src: NOT REGISTERED (a guest call finds no host function)')
        return out
    impls = []
    for how, target, rel, ln in rg:
        out.append(f'  registration: {how}' + (f' -> {target}' if target and how == 'REX_EXPORT' else f' (returns {target})' if target else '') + f'   ({rel}:{ln})')
        if how == 'REX_EXPORT':
            impls.append((target.split('::')[-1], rel))
    if not impls:
        out.append('  status: STUB: the registration is REX_EXPORT_STUB (logs "<name> STUB" at warning level and returns; r3 untouched / the value above)')
        return out
    for short, rel in impls:
        analyse(files, short, rel, out, '  ', 0)
    return out


def analyse(files, short, rel, out, ind, depth):
    """one implementing function: where, status, switch cases, markers; a body that is only `return other(...)` is followed one level (a wrapper such as XamContentCreateEx)"""
    hits = find_fn(files, short, rel)
    if not hits:
        out.append(f'{ind}implementation: {short}: no definition found (the registration names it; a lambda / macro form?)')
        return
    frel, a, b = hits[0]
    lines = files[frel]
    out.append(f'{ind}implementation: {frel}:{a}-{b}  ({b - a + 1} lines)' + (f'   [{len(hits) - 1} more definitions of {short}: ' + ', '.join(f'{h[0]}:{h[1]}' for h in hits[1:4]) + ']' if len(hits) > 1 else ''))
    marks = [(i, lines[i - 1]) for i in range(a, b + 1) if STRONG.search(lines[i - 1])]
    cases = case_report(lines, a, b)
    bad = [c for c in cases if c[1] != 'ok']
    code = ' '.join(x.strip() for x in blank_code(lines[a - 1:b]))
    body = code[code.find('{') + 1:code.rfind('}')].strip() if '{' in code else ''
    const = re.fullmatch(r'return\s+[\w:]+\s*;', body) is not None
    deleg = re.fullmatch(r'return\s+([\w:]+)\s*\([^;]*\)\s*;', body)
    status = 'IMPLEMENTED' + (f', {len(bad)} switch case(s) unimplemented / stub / unsupported' if bad else '') + (', the body is `return <constant>;`' if const else '')
    if not bad and any(UNIMPL.search(m[1]) for m in marks):
        status += ', its body mentions "unimplemented" outside a switch case'
    ex = re.search(r'\b(exit|abort|_exit|quick_exit)\s*\(', code)
    if ex:
        status += f', it ENDS THE PROCESS: calls {ex.group(1)}(...)'
    out.append(f'{ind}status: {status}')
    if cases:
        out.append(f'{ind}switch cases in the body:')
        for labels, st, ln, ev in cases:
            out.append(f'{ind}  {", ".join(labels):<44} {st:<13}' + (f' {ev}' if ev else ''))
        for h, hl, labs in helper_labels(files, frel, lines, a, b):
            out.append(f'{ind}  accepted by {h} ({frel}:{hl}) but with NO case in the body: {", ".join(labs)}  (fall to the default case)')
    shown = [m for m in marks if not any(m[0] == int(c[3].split(':')[0]) for c in cases if c[3])]
    for i, t in shown[:12]:
        out.append(f'{ind}marker {frel}:{i}: {t.strip()}')
    if deleg and depth == 0 and deleg.group(1).split('::')[-1] != short:
        out.append(f'{ind}delegates to {deleg.group(1)}:')
        analyse(files, deleg.group(1).split('::')[-1], frel, out, ind + '    ', 1)


def body_answer(files, name, hdr):
    exports, regs = registry(files)
    for how, target, rel, ln in regs.get(name, []):
        if how == 'REX_EXPORT':
            hits = find_fn(files, target.split('::')[-1], rel)
            if hits:
                frel, a, b = hits[0]
                return [f'sdk body {name}: {frel}:{a}-{b}  {hdr}'] + [f'{i:<6} {files[frel][i - 1]}' for i in range(a, b + 1)]
    hits = find_fn(files, name.split('::')[-1])
    if hits:
        frel, a, b = hits[0]
        return [f'sdk body {name}: {frel}:{a}-{b}  {hdr}'] + [f'{i:<6} {files[frel][i - 1]}' for i in range(a, b + 1)]
    return [f'sdk body {name}: no implementation found  {hdr}']


def text_answer(files, words, regex=False, and_=False, in_path=None, limit=40, hdr='', show_all=False):
    pats = []
    for w in words:
        if regex:
            pats.append(re.compile(w))
        elif re.fullmatch(r'\w+', w):
            pats.append(re.compile(r'\b' + re.escape(w) + r'\b'))
        else:
            pats.append(re.compile(re.escape(w)))
    norm = (lambda s: re.sub(r'[\\/]', '/', s).lower())
    hits = []
    for rel in sorted(files):
        if in_path and norm(in_path) not in norm(rel):
            continue
        lines = files[rel]
        for i, ln in enumerate(lines, 1):
            ms = [bool(p.search(ln)) for p in pats]
            if (all(ms) if and_ else any(ms)):
                hits.append((rel, i, ln))
    nfiles = len({h[0] for h in hits})
    out = [f'sdk text {" | ".join(words)}: {len(hits)} lines in {nfiles} files  {hdr}']
    cap = len(hits) if show_all else limit
    for rel, i, ln in hits[:cap]:
        out.append(f'  {rel}:{i}  {ln.strip()[:200]}  [in {enclosing(files[rel], i)}]')
    if len(hits) > cap:
        out.append(f'  ... {len(hits) - cap} more lines: add --all (or --in PATH to narrow)')
    if not regex and len(words) == 1 and re.fullmatch(r'\w+', words[0]):
        ex, regs = registry(files)
        if words[0] in ex or words[0] in regs:
            out.append(f'  (an export: `q sdk export {words[0]}` names its implementation and status)')
    return out


def enclosing(lines, i):
    """name of the function / namespace-level definition a line sits in: the nearest earlier column-0 line holding `name(`; '<file scope>' when none"""
    for k in range(i - 1, max(-1, i - 600), -1):
        ln = lines[k]
        if ln and ln[0] not in ' \t#}/*)' and '(' in ln and not ln.startswith(('namespace', 'REX_', 'XE_', 'static_assert')):
            m = re.search(r'([~\w:]+)\s*\(', ln)
            if m:
                return m.group(1)
    return '<file scope>'


def outline_answer(sdk, root, arg, hdr_unused=''):
    import qsdk
    con = qsdk.connect(root)
    rows = con.execute("SELECT file, line, kind, qname FROM defs WHERE file LIKE ? AND kind IN ('function', 'method', 'class', 'struct', 'enum', 'macro', 'cvar') ORDER BY file, line",
                       ('%' + arg.replace('\\', '/') + '%',)).fetchall()
    out = [f'sdk outline {arg}: {len(rows)} definitions in {len({r[0] for r in rows})} files  {qsdk.HEADER}']
    for r in rows[:400]:
        out.append(f'  {r[0]}:{r[1]}  {r[2]:<9} {r[3]}')
    if len(rows) > 400:
        out.append(f'  ... {len(rows) - 400} more: narrow the path')
    return out


def run(cmd, arg, root=ROOT, sdk=None, regex=False, and_=False, in_path=None, limit=40, show_all=False):
    """one answer as a list of lines; `cmd` in export | fn | body | text | outline"""
    sdk = sdk or sdk_root(root)
    if cmd == 'outline':
        return outline_answer(sdk, root, arg[0])
    files = load(sdk)
    hdr = f'[SDK {os.path.basename(sdk)} HEAD {sdk_head(sdk)}, {len(files)} src + include files read live]'
    if cmd in ('export', 'fn'):
        out = export_answer(files, arg[0], hdr)
        if cmd == 'fn' and out and 'no such export' in out[0]:
            out.append('  (not an import: `q ours --sdk def NAME` / `q sdk def NAME` finds an ordinary SDK function)')
        return out
    if cmd == 'body':
        return body_answer(files, arg[0], hdr)
    return text_answer(files, arg, regex, and_, in_path, limit, hdr, show_all)


def ours_sdk(argv, root=ROOT):
    """`q ours --sdk CMD ...` (qours.main hands the argv here with --sdk removed)"""
    import argparse
    ap = argparse.ArgumentParser(prog='q ours --sdk', description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('cmd', choices=['fn', 'export', 'body', 'text', 'lit', 'str', 'def', 'refs', 'callers', 'outline'])
    ap.add_argument('arg', nargs='+')
    ap.add_argument('-E', '--re', dest='regex', action='store_true')
    ap.add_argument('--and', dest='and_', action='store_true')
    ap.add_argument('--any', action='store_true')
    ap.add_argument('--in', dest='in_path', default=None)
    ap.add_argument('--all', action='store_true')
    ap.add_argument('--limit', type=int, default=40)
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--root', default=root)
    ap.add_argument('--part', default=None)
    a = ap.parse_args(argv)
    if a.cmd in ('def', 'refs', 'callers'):
        import qsdk
        extra = (['--part', a.part] if a.part else []) + (['--json'] if a.json else []) + ['--limit', str(a.limit)]
        return qsdk.main([a.cmd, a.arg[0], '--root', a.root] + extra)
    cmd = {'lit': 'text', 'str': 'text'}.get(a.cmd, a.cmd)
    try:
        out = run(cmd, a.arg, a.root, None, a.regex, a.and_, a.in_path, a.limit, a.all)
    except SdkxError as e:
        print(e, file=sys.stderr)
        return 2
    print('\n'.join(out))
    return 0
