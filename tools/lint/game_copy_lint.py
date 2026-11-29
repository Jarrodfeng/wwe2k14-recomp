r"""S111 RULE1LINT (CLAUDE.md hard rule 1: nothing from the game is ever committed): a VERBATIM COPY of the game's data on a line a change ADDS to a committed file.

    py -I tools\lint\game_copy_lint.py [--root R] [--base REF] [--tree REV] [--staged] [--all] [--blob REV:PATH ...] [--rebuild] [--allow FILE]
    exit 0 = none; 1 = a copy (file:line, kind, what, the first words only); 2 = could not run (the player's index is missing: BLOCKED, never a pass)

  table    a run of more than 8 (9 or more) CONSECUTIVE entries of one game table, found in the player's own data: a string table of string.pac (every language and the
           newest DLC pack), a /CSDT caption list, a pointer table of the image (the on-screen keyboard's character table is one: its key grid copied as a table of
           characters is exactly what this was made for) or a run of strings that follow each other in the image (tools\lint\game_copy_index.py: what is kept and how).
           The match is by tokens (letters / digits as words, one punctuation mark each; case-folded; spaces, backticks and `|` ignored), so a markdown table, a code
           span and a row of characters read alike. A short quote passes: an id, a name, a string the note discusses, up to 8 entries of a table in a row.
  listing  7 or more lines of a pasted disassembly or decompilation (q asm: `82xxxxxx  lwz r3,..  [:N]`, `0x82xxxxxx: lwz r3,...`; q decomp: `+38  call#38 sub_..`,
           `@8290B458  [listing :N]`, `r11 = u32 [..]`, `if (ret#38 != 0) {   // +40, skips to @..`), blank lines, braces and one prose line between them allowed.
  Scope  the lines the change adds (git diff -U0 against --base, default HEAD, plus untracked files; --tree REV = the commit REV against --base; --staged); docs\, db\, tools\,
         src\ (and .claude\) only; --all = every tracked file of those. --blob REV:PATH counts the whole file at REV (a proof of one note at one commit).
  Allow  tools\lint\game_copy_allow.txt: `path-glob | table|listing|* | reason` (the reason is mandatory).
The index is built once from the player's files (cached in out\harness\index, never committed); it holds hashes, no text. 0 game runs."""
import argparse
import fnmatch
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import diff_scope as ds   # noqa: E402

PREFIXES = ('docs/', 'db/', 'tools/', 'src/', '.claude/')
SKIP_EXT = ('.png', '.jpg', '.jpeg', '.ico', '.svg', '.bin', '.dll', '.exe', '.zip', '.gz', '.apk', '.jar', '.spv', '.ttf', '.otf', '.woff', '.pdf', '.rec', '.so', '.a',
            '.lib', '.obj', '.pyc', '.7z', '.mp4', '.gif', '.pkl', '.db')
MAX_FILE = 3 * 1024 * 1024
LISTING_MIN = 7
ALLOW_FILE = os.path.join(HERE, 'game_copy_allow.txt')

MNEM = ('lwz lwzu lwzx lwzux lbz lbzu lbzx lhz lhzu lhzx lha lhax lfs lfsx lfd lfdx stw stwu stwx stb stbu stbx sth sthu sthx stfs stfsx stfd stfdx li lis addi addis addic '
        'add adde subf subfc subfe neg mr mflr mtlr mfctr mtctr mfcr mtcr bl blr bctr bctrl b beq bne blt bgt ble bge bdnz bdz cmpw cmpwi cmplw cmplwi cmpd cmpdi cmpld cmpldi '
        'mullw mulli mulhw mulhwu divw divwu slw srw sraw srawi rlwinm rlwimi rlwnm clrlwi clrrwi slwi srwi extsb extsh extsw cntlzw and andi andc or ori oris xor xori xoris nor '
        'nop sync isync fadd fadds fsub fsubs fmul fmuls fdiv fdivs fmadd fmadds fmsub fmsubs fnmsub fneg fabs fmr frsp fctiwz fcmpu fsel fsqrt vaddfp vsubfp vmaddfp vperm '
        'lvx stvx lvlx lvrx stvlx stvrx vor vxor vand vspltw vmrghw vmrglw sld srd rldicl rldicr rldic rldimi extsw mulld divd twi tw trap dcbt dcbz dcbf').split()
MN = '(?:%s)[.+-]?' % '|'.join(sorted(set(MNEM), key=len, reverse=True))
PREFIX = re.compile(r'^[\s>*|\-`]*(?=\S)')
ASM_A = re.compile(r'^(?:0x)?8[23][0-9A-Fa-f]{6}:?\s+' + MN + r'(?:\s|$)')
ASM_B = re.compile(r'\s\[:\d+\]\s*(?:(?:=>|<=)\s*\S.*)?$')
DEC_A = re.compile(r'^\+[0-9A-F]{1,5}\s+(?:v?call#|tail\s|return\b|if\s*\(|goto\b|[rf]\d+\s*=|cr\d\s*=|[A-Za-z_]\w*\s*=|\*?\(|ret#)')
DEC_B = re.compile(r'^@8[23][0-9A-F]{6}\s+\[listing\s+:\d+\]')
DEC_C = re.compile(r'(?://\s*\+[0-9A-F]{1,5},\s*skips to @8[23]|=\s*one of:\s*@8[23][0-9A-F]{6}|^(?:if|\}\s*else)\b.*\bret#[0-9A-F]+\b)')
NEUTRAL = re.compile(r'^[\s{}();]*$|^```')


def is_listing(line):
    s = PREFIX.sub('', line.rstrip('\r\n'), count=1)
    if not s:
        return False
    return bool(ASM_A.match(s) or (ASM_B.search(s) and re.match(r'^8[23][0-9A-Fa-f]{6}\s', s)) or DEC_A.match(s) or DEC_B.match(s) or DEC_C.search(s))


def listing_blocks(lines):
    """lines: [(n, text)] of one run of added lines -> [(first n, last n, count)] of the blocks with >= LISTING_MIN listing lines. Blank / brace / fence lines are
    neutral; ONE other line between two listing lines is tolerated (a caption), two in a row end the block."""
    out, cnt, first, last, other = [], 0, None, None, 0

    def close():
        if cnt >= LISTING_MIN:
            out.append((first, last, cnt))
    for n, t in lines:
        if is_listing(t):
            if cnt == 0:
                first = n
            cnt += 1
            last = n
            other = 0
        elif NEUTRAL.match(t):
            continue
        else:
            other += 1
            if other >= 2 and cnt:
                close()
                cnt, other = 0, 0
    if cnt:
        close()
    return out


def load_allow(path=ALLOW_FILE):
    rows = []
    if not os.path.exists(path):
        return rows
    for i, raw in enumerate(open(path, encoding='utf-8'), 1):
        s = raw.strip()
        if not s or s.startswith('#'):
            continue
        parts = [x.strip() for x in s.split('|')]
        if len(parts) < 3 or not parts[2] or parts[1] not in ('table', 'listing', '*'):
            raise SystemExit('%s:%d: an allow row is `path-glob | table|listing|* | reason` (the reason is mandatory)' % (path, i))
        rows.append((parts[0], parts[1], parts[2]))
    return rows


def allowed(allow, path, kind):
    return any(fnmatch.fnmatch(path, g) and k in ('*', kind) for g, k, _r in allow)


def runs_of(rows, wanted):
    """[(n, text)] of the lines in `wanted`, split where line numbers are not consecutive."""
    cur, out = [], []
    for n, t in rows:
        if n in wanted:
            if cur and n != cur[-1][0] + 1:
                out.append(cur)
                cur = []
            cur.append((n, t))
    if cur:
        out.append(cur)
    return out


def scan(path, text, added, index, allow):
    """-> [(line, kind, message)] for one file; `added` = the set of added line numbers; index None = table check off."""
    rows = list(enumerate(text.splitlines(), 1))
    hits = []
    for run in runs_of(rows, added):
        if not allowed(allow, path, 'listing'):
            for a, b, c in listing_blocks(run):
                hits.append((a, 'listing', '%d lines of a disassembly / decompilation listing (lines %d-%d)' % (c, a, b)))
        if index is not None and not allowed(allow, path, 'table'):
            for line, ntok, label, first3 in index.find(run):
                hits.append((line, 'table', 'a run of the game\'s table copied (%d tokens in a row, from %s; starts "%s ...")' % (ntok, label, first3)))
    return hits


def run(scope, index, allow, paths=None, out=print):
    hits, nfiles = [], 0
    added = scope.added()
    todo = sorted(paths) if paths is not None else sorted(added)
    for p in todo:
        if not p.startswith(PREFIXES) or p.lower().endswith(SKIP_EXT):
            continue
        text = scope.text(p) if not scope.blobs else scope.text(p, next(r for r, q in scope.blobs if q == p))
        if text is None or len(text) > MAX_FILE or '\0' in text[:4096]:
            continue
        nfiles += 1
        want = set(added.get(p, [])) if paths is None else set(range(1, len(text.splitlines()) + 1))
        for line, kind, msg in scan(p, text, want, index, allow):
            hits.append('%s:%d: [%s] %s' % (p, line, kind, msg))
    return hits, nfiles


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=REPO)
    ap.add_argument('--base', default=None)
    ap.add_argument('--tree', default=None)
    ap.add_argument('--staged', action='store_true')
    ap.add_argument('--all', action='store_true')
    ap.add_argument('--blob', action='append', default=[], help='REV:PATH, the whole file at REV counts as added')
    ap.add_argument('--rebuild', action='store_true')
    ap.add_argument('--allow', default=ALLOW_FILE)
    a = ap.parse_args(argv)
    t0 = time.time()
    root = os.path.abspath(a.root)
    blobs = [tuple(b.split(':', 1)) for b in a.blob]
    scope = ds.Scope(root, a.base, a.tree, a.staged, blobs)
    allow = load_allow(a.allow)
    try:
        import game_copy_index as gi
        index, why = gi.load(a.rebuild), None
    except Exception as e:   # the player's files are missing: the listing check still runs, the table check is BLOCKED
        index, why = None, '%s: %s' % (type(e).__name__, e)
    try:
        paths = [p for p in scope.tracked(PREFIXES)] if a.all else ([p for _r, p in blobs] if blobs else None)
        hits, n = run(scope, index, allow, paths)
    except ds.ScopeError as e:
        print('game_copy_lint: could not run: %s' % e)
        return 2
    for h in hits:
        print(h)
    if hits:
        print('game_copy_lint: %d hit(s) in %d file(s) (rule 1: a run of the game\'s own data is not committed; say the ids, the count and the command that prints it). %.1f s' % (len(hits), n, time.time() - t0))
        return 1
    if why:
        print('game_copy_lint: could not run the table check (the player\'s index is missing): %s' % why)
        return 2
    print('game_copy_lint: %d file(s) with added lines, no copied game table, no pasted listing. %.1f s' % (n, time.time() - t0))
    return 0


if __name__ == '__main__':
    sys.exit(main())
