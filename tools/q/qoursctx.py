"""q ours text --ctx [N] / --defs / --bare (S111 OURSCTX, speed plan item 4): `ours text` hits with the code a probe reads next.

  --ctx [N]   each hit grouped by its enclosing function (else the enclosing type; a python def / class by the ast), the function's signature line(s) and N lines
              (default 4) around every hit, hits that share a function printed once together, a cut says the total and the exact call for the rest.
              The hit lines keep the plain form `file:line [kind]  text`, so `--where` and any parser of the old output still see them.
  --defs      only the hits that DEFINE (or declare) the word: a function, type, alias, macro, enumerator, variable / field / constant, a REXCVAR_DEFINE_*, a python
              def / class / NAME =, a ps1 function. A comment or string hit is never one.
  --fn        the hits fall in at most WHOLE_MAX functions: each whole function is printed (WHOLE_LINES cap, the rest named as a q show call); else the +-4 windows.
  --bare      accepted, a no-op: the one-line-per-hit form is the default (no --docs / --branch context either). All three modes are opt-in.

Hooked from qours.text_cmd_x6 (apply) and qx6-style printing here (print_ctx). Pure text: no index.
"""
import ast
import re

import qsym

DEFAULT_CTX = 4
WHOLE_MAX = 3            # hits in at most this many functions (--fn): each whole function is printed
WHOLE_LINES = 150        # ... up to this many lines of it; the rest is named as a q show call
SIG_MAX = 3              # signature lines shown (head line .. opening brace)
GROUP_MAX_LINES = 80     # one group's printed lines (a huge function with hits all over it)
PY_EXT = ('.py',)


class CtxError(Exception):
    pass


def tails(words):
    """the identifiers --defs looks for: the last ::-part of every plain word"""
    out = []
    for w in words:
        w = w.strip()
        t = re.split(r'::|\.', w)[-1].lstrip('~') if w else ''
        if re.fullmatch(r'[A-Za-z_]\w*', t):
            out.append(t)
    return out


def _py_defs(rel_text):
    try:
        tree = ast.parse(rel_text)
    except (SyntaxError, ValueError):
        return []
    out = []
    for n in ast.walk(tree):
        if isinstance(n, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
            out.append({'kind': 'func' if not isinstance(n, ast.ClassDef) else 'type', 'name': n.name, 'qual': n.name, 'start': n.lineno,
                        'open': n.body[0].lineno - 1 if n.body and n.body[0].lineno > n.lineno else n.lineno, 'end': n.end_lineno or n.lineno})
    return out


class FileCtx:
    """one file's lines and the span lookup of a hit line"""

    def __init__(self, root, rel):
        self.rel = rel
        self.src = None
        self.pyspans = None
        ext = '.' + rel.rsplit('.', 1)[-1].lower() if '.' in rel else ''
        if rel.endswith(qsym.CPP):
            self.src = qsym.Src(root, rel)
            self.lines = self.src.lines
        else:
            try:
                with open(root + '/' + rel, encoding='utf-8', errors='replace') as f:
                    self.lines = f.read().split('\n')
            except OSError:
                self.lines = []
            if ext in PY_EXT:
                self.pyspans = _py_defs('\n'.join(self.lines))

    def span(self, ln):
        """-> (key, label, start, open, end) of the function / type holding line ln, or (None, '', 1, 1, len) for file level"""
        end = len(self.lines)
        if self.src is not None:
            f = self.src.func_at(ln)
            if f is not None:
                return ('f', f['start']), f['qual'] or f['name'], f['start'], f['open'], f['end']
            self.src._scan()
            i = self.src._sc_at[ln] if ln < len(self.src._sc_at) else None
            while i is not None:
                sp = self.src.spans[i]
                if sp['kind'] in ('type', 'enum') and sp['qual']:
                    return ('t', sp['start']), f'(in {sp["qual"]})', sp['start'], sp['open'], min(sp['end'], end)
                i = sp['pidx']
        elif self.pyspans:
            best = None
            for sp in self.pyspans:
                if sp['start'] <= ln <= sp['end'] and (best is None or sp['start'] >= best['start']):
                    best = sp
            if best:
                return ('p', best['start']), best['qual'], best['start'], best['open'], min(best['end'], end)
        return None, '', 1, 1, end

    def is_def(self, ln, kind, tl):
        """-> 'function' / 'class' / ... (+ ' decl' for a declaration without a body) when line ln defines one of the identifiers tl, else None"""
        if kind in ('comment', 'string'):
            return None
        text = self.lines[ln - 1] if ln - 1 < len(self.lines) else ''
        for t in tl:
            n = re.escape(t)
            if re.search(r'REXCVAR_DEFINE_\w+\(\s*' + n + r'\b', text):
                return 'cvar'
            if self.src is not None:
                ml = self.src.mlines[ln - 1] if ln - 1 < len(self.src.mlines) else ''
                d = qsym.def_kind(ml, t, self.src.scope_kind(ln))
                if d is None and self.src.defines_function(ln, t):
                    d = ('function', True)
                if d:
                    return d[0] + ('' if d[1] else ' decl')
            elif self.pyspans is not None or self.rel.endswith('.py'):
                m = re.match(r'^\s*(?:async\s+)?(def|class)\s+' + n + r'\b', text) or re.match(r'^' + n + r'\s*(?::[^=]+)?=(?!=)', text)
                if m:
                    return m.group(1) if m.lastindex else 'variable'
            elif self.rel.endswith(('.ps1', '.psm1')):
                if re.match(r'^\s*function\s+' + n + r'\b', text, re.I):
                    return 'function'
        return None


def apply(root, r, words, ctx, defs, bare, docs=False, rev=None, regex=False, fn=False):
    """r: qx6.cmd_text's answer (after --in scoping). Fills r['ctx'] (N or None), r['groups'] (when ctx) and, under defs, narrows r['hits'] to the definitions."""
    files = {}

    def fc(rel):
        x = files.get(rel)
        if x is None:
            x = files[rel] = FileCtx(root, rel)
        return x

    if defs:
        if regex:
            raise CtxError('--defs takes plain words (a name or Scope::name), not -E')
        tl = tails(words)
        if not tl:
            raise CtxError('--defs: give a name (an identifier or Scope::name)')
        before = r['n']
        keep = []
        for h in r['hits']:
            d = None if docs or rev else fc(h['file']).is_def(h['line'], h.get('kind', ''), tl)
            if d:
                h = dict(h)
                h['def'] = d
                h['kind'] = d      # the one-line form prints it as the tag
                keep.append(h)
        r['hits'] = keep
        r['n'] = len(keep)
        r['files'] = len({h['file'] for h in keep})
        r['defs_of'] = before
    on = (ctx is not None or fn) and not bare and not docs and not rev      # opt-in only: the default stays the one-line form (S111 OURSCTX, rule 6: no evidence for a default change)
    r['ctx'] = (ctx if ctx is not None else DEFAULT_CTX) if on else None
    if not on:
        return
    n = r['ctx']
    groups = {}
    for h in r['hits']:
        f = fc(h['file'])
        key, label, start, opn, end = f.span(h['line'])
        g = groups.setdefault((h['file'], key), {'file': h['file'], 'label': label, 'start': start, 'open': opn, 'end': end, 'hits': [], 'fn': bool(key and key[0] in ('f', 'p'))})
        g['hits'].append(h)
    # no count asked and the hits sit in at most WHOLE_MAX functions: print each whole function (the follow-up Reads of the mined data were whole functions)
    whole = fn and 0 < sum(1 for g in groups.values() if g['fn']) <= WHOLE_MAX      # a type / file-level group beside them keeps its +-N windows
    r['whole'] = whole
    out = []
    for g in groups.values():
        f = fc(g['file'])
        need = set()
        if g['label']:      # signature: the head line .. the opening brace
            need.update(range(g['start'], min(g['open'], g['start'] + SIG_MAX - 1) + 1))
        if whole and g['fn']:
            need.update(range(g['start'], min(g['end'], g['start'] + WHOLE_LINES - 1) + 1))
            g['whole_cut'] = max(0, min(g['end'], len(f.lines)) - g['start'] + 1 - WHOLE_LINES)
            g['span_end'] = min(g['end'], len(f.lines))
        for h in g['hits']:
            lo, hi = max(g['start'] if g['label'] else 1, h['line'] - n), min(g['end'], h['line'] + n)
            need.update(range(lo, hi + 1))
        lines = sorted(x for x in need if 1 <= x <= len(f.lines))
        g['lines'] = [{'line': x, 'text': f.lines[x - 1].rstrip()} for x in lines]
        g['hits'] = [{'line': h['line'], 'kind': h.get('kind', ''), 'def': h.get('def'), 'text': h['text']} for h in g['hits']]
        g['sig_lines'] = [x for x in lines if g['label'] and g['start'] <= x <= g['open']][:SIG_MAX]
        del g['open'], g['end'], g['fn']
        out.append(g)
    out.sort(key=lambda g: (g['file'], g['hits'][0]['line']))
    r['groups'] = out


def print_ctx(r):
    import qcap
    words = (' | ' if r.get('any') else ' ').join(r['words'])
    extra = f'  [--defs: {r["n"]} of {r["defs_of"]} hits define it]' if r.get('defs_of') is not None else ''
    print(f'text {words}: {r["n"]} lines in {r["files"]} files' + extra)
    if not r['n']:
        if r.get('defs_of'):
            print(f'  (--defs: none of the {r["defs_of"]} lines defines it: a definition is a function, type, alias, macro, enumerator, variable / field, REXCVAR_DEFINE_*, py def / class)')
        return
    gs = r['groups']
    nshow = qcap.cut_n(len(gs), r['limit_files'], r['per_file'] >= 10**9)
    for g in gs[:nshow]:
        head = g['label'] or '(file level)'
        print(f'  {g["file"]}  {head}')
        hit_at = {h['line']: h for h in g['hits']}
        prev = None
        shown = 0
        for ent in g['lines']:
            x = ent['line']
            if not g.get('span_end') and shown >= GROUP_MAX_LINES and x not in hit_at:
                continue
            if prev is not None and x != prev + 1:
                print('      ...')
            prev = x
            shown += 1
            h = hit_at.get(x)
            if h:
                tag = ' [' + (h['def'] if h.get('def') else h['kind']) + ']' if (h.get('def') or h['kind']) else ''
                print(f'  {g["file"]}:{x}{tag}  {ent["text"].strip()[:200]}')
            else:
                print(f'  {x:7d}  {ent["text"][:200]}')
        if g.get('whole_cut'):
            print(f'      ({g["whole_cut"]} more lines of this function past the {WHOLE_LINES}-line cap: q show {g["file"]}:{g["start"] + WHOLE_LINES}-{g["span_end"]})')
        elif not g.get('span_end') and shown >= GROUP_MAX_LINES:
            print(f'      ({len(g["lines"]) - shown} more context lines of this function cut: q show {g["file"]}:{g["start"]}-N)')
    if nshow < len(gs):
        print('  ' + qcap.trim_line(nshow, len(gs), 'places (functions)', r.get('again') or '--all'))
