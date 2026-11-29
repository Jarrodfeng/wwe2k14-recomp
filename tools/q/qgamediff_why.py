r"""qgamediff_why (S111 DIFFSHAPE): why a (function of ours, game function) pair of `q gamediff` could not be compared, as a CLASS, and the pairs that CAN be compared
here: the pure-function comparer (qgamediff_pure) over the body of ours and the `q decomp` listing of the game function.

    py tools\q\qgamediff_why.py [--rows]        the classes of the CANNOT-COMPARE rows of out\harness\gamediff.tsv with counts (needs `q gamediff` run once)

The class of a CANNOT-COMPARE pair says what each side is, from facts both sides hold (never a reading of intent):
  hook:raw-observer      a REX_HOOK_RAW(sub_X) body that calls the original once at its top level, never returns early and assigns no ctx register: it
                         observes (the helpers it calls are not read: a helper may still write, so this is a class, not a verdict)
  hook:raw-changes       a REX_HOOK_RAW body that assigns a register, returns early, or does not call the original: a deliberate change of the game function
  hook:cites-other       a REX_HOOK_RAW of ANOTHER game function that names this one (a comment / a helper): no twin
  hook:named / hook:config   a hook function of ours that is not a whole-function hook (a probe / patch at an address: a named src function, or a config toml entry)
  game-big               the game function is over 120 instructions: ours cites a rule inside it (one rule of many; no whole-function twin)
  ours-big               ours is over 30 lines and the game function is not over 120 instructions: ours does more than that one rule
  small-unreadable:WHY   both sides small; the pure-function comparer could not read one (WHY = its reason head: a member, a non-integer parameter, a call, a
                         listing line it does not model, ...): the next comparer to build
  no-body                the function of ours has no body in the ours store (a macro entry, a table row, a config line)
A pair the comparer reads is SAME or DIFFERS and has no class.
"""
import csv
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import qgamediff_pure as Pu  # noqa: E402

OUT_REBUILDS = {'out/harness/gamediff.tsv': 'qgamediff_fresh.refresh'}   # out_reader_lint: main() brings it up to date
BIG_GAME = 120          # game instructions
BIG_OURS = 30           # lines of ours
CONST_RE = re.compile(r'\b(?:constexpr|const)\s+(?:u?int(?:8|16|32|64)?_t|int|unsigned|size_t|long)\s+(\w+)\s*=\s*([^;,{}]+?)\s*[;,]')
ENV_RE = re.compile(r'^\s*(?:inline\s+)?(?:static\s+)?(?:constexpr|const)\s')


WHY_HEADS = (('a member of a class', 'a member of a class'), ('return type', 'return type not integer'), ('parameter', 'parameter not integer / bool'),
             (r'\d+ parameters', 'no or 3+ parameters'), ('call of', 'calls a function'), ('statement not modelled', 'statement shape'),
             ('listing line not modelled', 'listing: load / store / call / phi'), ('name ', 'name not a literal / parameter / constant'),
             ('the game function has no decomp', 'no game decomp'), ('unmodelled token', 'float / member / pointer token'),
             ('no r3 return', 'listing returns no r3'), ('ours falls off', 'ours falls off its body'), ('arithmetic', 'wrapping arithmetic'))


def scan_consts(root, files=None):
    """{name: int}: the unique integer constants of ours (`constexpr uint32_t kName = 0x20;`); a name defined twice with two values is dropped"""
    vals, bad = {}, set()
    base = os.path.join(root, 'src')
    for dp, dn, fn in os.walk(base):
        dn.sort()
        for f in sorted(fn):
            if not f.endswith(('.h', '.cpp', '.hpp')):
                continue
            try:
                txt = open(os.path.join(dp, f), encoding='utf-8', errors='replace').read()
            except OSError:
                continue
            for m in CONST_RE.finditer(txt):
                try:
                    v = Pu.ev(Pu.parse_expr(m.group(2)), Pu.Env({}, False, vals))
                except (Pu.Unsupported, IndexError, TypeError):
                    continue
                n = m.group(1)
                if n in vals and vals[n] != v:
                    bad.add(n)
                vals.setdefault(n, v)
    return {k: v for k, v in vals.items() if k not in bad}


def cut_hook(text, game):
    """the body of `REX_HOOK_RAW(sub_X) {...}` in a file's text (brace matched), or None"""
    m = re.search(r'REX_HOOK_RAW\(\s*%s\s*\)\s*\{' % re.escape(game), text)
    if not m:
        return None
    depth, i = 0, m.end() - 1
    while i < len(text):
        c = text[i]
        depth += c == '{'
        depth -= c == '}'
        if depth == 0:
            return text[m.start():i + 1]
        i += 1
    return None


def hook_kind(body, game):
    """raw-observer | raw-changes (a class of the hook's own body)"""
    b = Pu.strip_comments(body)
    inner = b[b.index('{') + 1:]
    calls = [m.start() for m in re.finditer(r'__imp__%s\s*\(' % re.escape(game), inner)]
    if len(calls) != 1:
        return 'raw-changes'
    pre = inner[:calls[0]]
    depth = pre.count('{') - pre.count('}')
    last = re.split(r'[;{}]', pre)[-1].strip()
    if depth != 0 or re.match(r'(if|else|for|while)\b', last) or re.search(r'\breturn\b', inner):
        return 'raw-changes'
    if re.search(r'\bctx\.\w+(?:\.\w+)?\s*(?:[-+*|&^]?=)(?!=)', inner) or re.search(r'\b(?:StoreGuest\w*|Store[A-Z]\w*|St32|PokeGuest\w*)\s*\(', inner):
        return 'raw-changes'
    return 'raw-observer'


class Sharpener:
    """sharpen(ours, file, game, src, n_game_cites) -> {'cclass', 'reason', 'pure'}; fns = rows of the ours fn table [{file, name, start, end}]"""

    def __init__(self, root, fns, decomp, gsize, consts=None):
        self.root, self.decomp, self.gsize = root, decomp, gsize
        self.by = collections.defaultdict(list)
        for f in fns:
            self.by[f['file']].append(f)
        self._text, self.consts = {}, consts

    def text(self, file):
        if file not in self._text:
            try:
                self._text[file] = open(os.path.join(self.root, file), encoding='utf-8', errors='replace').read()
            except OSError:
                self._text[file] = ''
        return self._text[file]

    def body(self, ours, file, game):
        """(text from the signature to the closing brace, db name) or (None, ''): the ours fn table first, else the one definition of the name in the file's text"""
        txt = self.text(file)
        if ours.startswith('REX_HOOK_RAW'):
            m = re.match(r'REX_HOOK_RAW\((sub_[0-9A-Fa-f]+)\)', ours)
            return cut_hook(txt, m.group(1) if m else 'sub_%08X' % game), ours
        short = re.sub(r'\(.*$', '', ours)
        c = [f for f in self.by.get(file, ()) if f['name'] == ours or f['name'].startswith(ours + '(')]
        if len(c) == 1 and txt:
            L = txt.split('\n')
            return '\n'.join(L[c[0]['start'] - 1:c[0]['end']]), c[0]['name']
        last = short.split('::')[-1]
        defs = list(re.finditer(r'(?m)^(?!\s*(?:if|else|while|for|switch|return|do)\b)[^\n;{}()=]*[\s&*]%s\s*\([^;{}]*\)\s*(?:const\s*|noexcept\s*)*\{' % re.escape(last), txt)) \
            if txt and last else []
        if len(defs) != 1:
            return None, ''
        depth, i = 0, defs[0].end() - 1
        while i < len(txt):
            depth += txt[i] == '{'
            depth -= txt[i] == '}'
            if depth == 0:
                return txt[defs[0].start():i + 1], short
            i += 1
        return None, ''

    def sharpen(self, ours, file, game, src, n_cites=1):
        is_hook = 'hook' in src
        body, name = self.body(ours, file, game) if file else (None, '')
        if self.consts is None:
            self.consts = scan_consts(self.root)
        if ours.startswith('REX_HOOK_RAW'):
            if body is None:
                return {'cclass': 'hook:cites-other', 'reason': 'no REX_HOOK_RAW(sub_%08X) in %s: the hook that names this function is the hook of another one' % (game, file), 'pure': None}
            k = hook_kind(body, 'sub_%08X' % game)
            return {'cclass': 'hook:' + k, 'reason': 'a whole-function hook; ' + ('it calls the original at its top level and writes no register itself (the helpers it calls are not read)'
                    if k == 'raw-observer' else 'it assigns a register, returns early, or does not call the original once at its top level'), 'pure': None}
        if is_hook:
            return {'cclass': 'hook:config' if file.endswith('.toml') else 'hook:named', 'reason': 'a probe / patch at an address of the game function: no whole-function twin (a hook is a deliberate change, not compared)', 'pure': None}
        gs = self.gsize(game)
        if body is None:
            return {'cclass': 'no-body', 'reason': 'no unique function body of %s in %s' % (ours, file or '(no file)'), 'pure': None}
        n = body.count('\n') + 1
        if gs > BIG_GAME:
            return {'cclass': 'game-big', 'reason': 'the game function is %d instructions: ours cites a rule inside it' % gs, 'pure': None}
        if n > BIG_OURS:
            return {'cclass': 'ours-big', 'reason': 'ours is %d lines: more than the one rule of the %d-instruction game function' % (n, gs), 'pure': None}
        # both small: the pure-function comparer
        why = ''
        try:
            if name and '::' in name and name.split('(')[0].split('::')[-2][:1].isupper():
                raise Pu.Unsupported('a member of a class')
            lines = self.decomp(game)
            if lines is None:
                raise Pu.Unsupported('the game function has no decomp')
            res = Pu.compare(body, lines, self.consts, self.decomp)
            if res['verdict'] == 'DIFFERS' and n_cites > 1:
                return {'cclass': 'small-ambiguous', 'reason': 'ours cites %d game functions; it differs from this one (%s) and may mirror another' % (n_cites, res['detail']), 'pure': None}
            return {'cclass': '', 'reason': '', 'pure': res}
        except Pu.Unsupported as e:
            why = str(e)
        except (IndexError, ValueError, KeyError, TypeError) as e:       # a body shape the parsers do not take: unreadable, never a verdict
            why = 'body shape (%s)' % type(e).__name__
        head = next((h for p, h in WHY_HEADS if why.startswith(p) or re.match(p, why)), 'other')
        return {'cclass': 'small-unreadable:' + head, 'reason': 'both sides small; not read: ' + why[:120], 'pure': None}


def class_counts(rows):
    return collections.Counter(r.get('cclass') or '(none)' for r in rows if r['verdict'] == 'CANNOT-COMPARE')


def main(argv):
    import qgamediff_fresh                           # out\ is scratch: bring gamediff.tsv up to date first (cached, ~1 s warm)
    qgamediff_fresh.refresh()
    path = os.path.join(os.path.dirname(HERE), '..', 'out', 'harness', 'gamediff.tsv')
    path = os.path.abspath(path)
    try:
        rows = list(csv.DictReader(open(path, encoding='utf-8'), delimiter='\t'))
    except OSError:
        print('no %s: run `py tools\\q\\q.py gamediff` first' % path)
        return 2
    c = collections.Counter(r.get('cclass') or '(none)' for r in rows if r['verdict'] == 'CANNOT-COMPARE')
    for k, v in c.most_common():
        print('%5d  %s' % (v, k))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
