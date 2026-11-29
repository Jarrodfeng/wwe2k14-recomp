r"""q brief, the leads qbrief.extract does not take from a path / address / name (S111 QBRIEF2).

Found on the nine MENUS100 close-out briefs (MC_*.txt): a brief written the way our docs write it names (BRIEFLEAN removed the field-offset and
"who calls" leads: their calls were slow guesses)

  a q command         q consumers --stores 48 --hit 80,81 ; q when sub_X   -> run as given (a read-only verb; a trailing option with no value, or
                      words after the arguments, are cut: `q consumers --stores per byte` has no runnable form and is left to the offset leads)
  a vtable address    vtable 0x82047548 | vt:0x82047548                     -> q vtable --dump ADDR 32
  a text id           text 1319 | text ids 1327 / 1311 / 1309               -> q text ID [ID ...]   (4-5 digits next to the word "text")

Everything here is a pure function of the text (no tool is run); qbrief.plan turns the result into calls.
"""
import re

RE_CMD = re.compile(r'(?<![\w.\\/-])q\s+([a-z][a-z0-9_]*)\b([^\n]*?)(?=(?<![\w.\\/-])q\s+[a-z][a-z0-9_]*\b|$)')
RE_VTABLE = re.compile(r'\b(?:vtables?\s*(?:at|=|:|@)?\s*|vt:)(0x8[0-9A-Fa-f]{7})\b')
RE_TEXT = re.compile(r'\btext(?:\s+ids?)?\s*[:#]?\s*((?:\d{4,5})(?:\s*(?:/|,|and|or)\s*\d{4,5})*)\b|\b(\d{4,5})\s+text\b', re.I)

# the verbs a quoted command may run: read-only questions (nothing builds, writes, or starts the game)
CMD_VERBS = {'consumers', 'field', 'when', 'vtable', 'decomp', 'text', 'seqids', 'callers', 'callees', 'look', 'fn', 'asm', 'slice', 'struct',
             'tables', 'class', 'find', 'fact', 'msgbox', 'words', 'cstr', 'callargs', 'gstate', 'obj', 'menu', 'strings', 'enum', 'const'}
NOARG_OK = {'seqids'}
# QBRIEF2 review: the options a quoted command may carry are the read-only ones (VALUE_OPTS and these flags, which only shape the answer); any
# other option (--rebuild, --no-cache, --out FILE, --build, --update ...) refuses the whole command, which is named as not classified, never run
READ_FLAGS = {'--writes', '--reads', '--values', '--dump', '--fields', '--all', '--json', '--setters', '--writers', '--struct', '--and', '--docs',
              '--full', '--plain'}
# options that take a value (a trailing one with none is cut)
VALUE_OPTS = {'--field', '--stores', '--hit', '--from', '--arg', '--off', '--depth', '--limit', '--where', '--context', '--range', '--callers',
              '--lang', '--root-name', '--vtable', '--global', '--type', '--func', '--in', '--width', '--co', '--slots', '--slot', '--budget',
              '--strides', '--of'}
WORD_OPTS = {'--where', '--in', '--type', '--root-name', '--func', '--from', '--global', '--vtable', '--range'}   # these may take a bare word
RE_VALUE = re.compile(r'^(?:-?\d+|0x[0-9A-Fa-f]+|sub_[0-9A-Fa-f]{8}|(?:g|vt):0?x?[0-9A-Fa-f]+(?:\+\w+)?|[0-9A-Fa-f]{8}|'
                      r'[\w+.\\/:-]*\d[\w+.\\/:-]*(?:\.\.[\w+.\\/:-]+)?|\d+(?:,\d+)+)$')


def _clean(tok):
    return tok.rstrip('.,;:)]\'"`')


def commands(text, refused=None):
    """-> [argv tail after q, e.g. ['consumers', '--stores', '48', '--hit', '80,81']]: each quoted q command, cut to what is runnable.
    A command with an option outside VALUE_OPTS / READ_FLAGS is not returned; `refused` (a list) gets it, named. No shell: the argv is a list."""
    out = []
    for ln in text.splitlines():
        for m in RE_CMD.finditer(ln):
            verb = m.group(1)
            if verb not in CMD_VERBS:
                continue
            # S111 QMISS8: a QUOTED `--where "a b"` is ONE argument (its space, `;` `(` `)` are the regex's own, not the end of the clause): the quoted spans are held
            # back as placeholders while the clause is cut and split, then put back as one token
            spans = []

            def _hold(mm):
                spans.append(mm.group(1) if mm.group(1) is not None else mm.group(2))
                return '@@Q%d@@' % (len(spans) - 1)
            held = re.sub(r'"([^"]*)"|\'([^\']*)\'', _hold, m.group(2))
            rest = re.split(r'[;`(]|\.(?:\s|$)|\)', held)[0]
            toks = []
            for raw in rest.split():
                qm = re.fullmatch(r'@@Q(\d+)@@', raw)
                if qm:
                    if toks and toks[-1] == '--where' and spans[int(qm.group(1))]:
                        toks.append(spans[int(qm.group(1))])
                        continue
                    break                   # a quoted word that is not a --where regex: prose
                t = _clean(raw)
                prev = toks[-1] if toks else ''
                if not t or not (t.startswith('-') or RE_VALUE.match(t) or (prev in WORD_OPTS and re.fullmatch(r'[\w:|.*\\-]+', t))):
                    break                   # prose ("per byte", "from the manager"): the command ends before it
                toks.append(t)
                if raw != t:
                    break                   # the clause ended here ("sub_X," then prose)
            bad = [t for t in toks if re.match(r'--?[A-Za-z]', t) and t not in VALUE_OPTS and t not in READ_FLAGS]
            if bad:
                if refused is not None:
                    r = '`q %s` (%s: not a read-only option)' % (' '.join([verb] + toks), bad[0])
                    if r not in refused:
                        refused.append(r)
                continue
            ok = []                         # an option wanting a value and having none (the next token is an option, or nothing) is cut
            for i, t in enumerate(toks):
                nxt = toks[i + 1] if i + 1 < len(toks) else None
                if t in VALUE_OPTS and (nxt is None or nxt.startswith('-')):
                    continue
                ok.append(t)
            if not ok and verb not in NOARG_OK:
                continue
            argv = [verb] + ok
            if argv not in out:
                out.append(argv)
    return out


def vtables(text):
    out = []
    for m in RE_VTABLE.finditer(text):
        v = '0x' + m.group(1)[2:].upper()
        if v not in out:
            out.append(v)
    return out


def text_ids(text):
    out = []
    for m in RE_TEXT.finditer(text):
        blob = m.group(1) or m.group(2)
        for n in re.findall(r'\d{4,5}', blob):
            if n not in out:
                out.append(n)
    return out
