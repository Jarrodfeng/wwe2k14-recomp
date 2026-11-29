r"""SHADERMAP rule 1 guard: no tracked file holds a game shader listing.

    py -I tools\shaders\shadermap\listing_lint.py [--root ROOT] [--listing DIR]   exit 0 clean, 1 a file holds listing-shaped lines (named), 2 could not run

The SDK's listing prints one instruction per line: a control-flow / ALU / fetch mnemonic followed by register operands (`mul r1.xyz_, r1.xyzz, c184.zzzz`,
`tfetch2D r2.xyz_, r1.xy, tf6`, with an optional `/* n */` margin, a leading `+` for the scalar half, a `(p0)` predicate). A file fails when THREE OR MORE such
lines follow each other, also when each carries a comment / list / table / line-number prefix (a listing pasted as `// ...` beside a ported shader is the likely
leak). tools\game_text_lint.py checks string-pack text only, so a listing pasted into a doc would pass it; this is the check for microcode. The files the listing
lives in (out\shadermap\) are gitignored and never scanned: ROOT's tracked files (git ls-files; a folder without .git: every file under it), any suffix, are.
An ALLOW file (an invented fixture) is checked line by line against the player's listings (--listing, default out\shadermap\listing of the main checkout)
when they are there: a fixture instruction that occurs verbatim in a game shader fails (allowed_verbatim)."""
import argparse
import os
import re
import subprocess
import sys

MNEMONIC = (r'(?:tfetch\w*|vfetch\w*|setTex\w+|getBCF\w*|get\w+|exece?|cexece?|(?:add|mul|mad|max|min|dp[234]|dst|frc|trunc|floor|cnd\w+|sge|sgt|sne|seq|kill\w*|mov|'
            r'rcp|rsq|exp|log|sqr|sin|cos|cube|set\w+|sub|mova|ret|jmp|loop|call|retain_prev|muls|mads|adds|maxs|mins|subs)\w*)')
# what a pasted line may carry in front of the instruction: a comment marker (// # ; -- *), a quote / list / table mark (> - | `), a line number; then the
# listing's own `/* n */` margin, the `+` of a scalar half and a `(p0)` / `(!p0)` predicate. The first operand is a register, an export or a constant; a
# one-operand instruction (`retain_prev r6._`, `setTexLOD r3.x`) ends the line.
PREFIX = r'^\s*+(?:(?:/{2,}+|#++|;++|-{1,2}+|\*|>|\||`|\d++[.:)]?)\s*+)*+'      # possessive: a line of 400 '#' must not backtrack
LINE = re.compile(PREFIX + r'(?:/\*[^*]*\*/\s*)?\+?\s*(?:\(!?p\d\)\s*)?' + MNEMONIC +
                  r'\s+-?_?(?:[rcoi]\d+|tf\d+|vf\d+|p0|a0|c\[|oPos|oC\d|oDepth|eM\d|eA)\b[\w.\]+]*\s*(?:,|`|\||$)')
# a control-flow line with the listing's margin (`/*  0.1 */  exec`, `/*  1.0 */  cjmp !b3, L10`): it neither counts nor ends a run
CF = re.compile(PREFIX + r'/\*\s*\d+\.\d\s*\*/\s*\w+')
RUN = 3
# tracked files that hold INVENTED listing lines on purpose (a parser's selftest fixture: syntactically a listing, no game shader behind it). Each needs its reason.
# S111 SHADERSHEETS review: qshader_selftest's fixture first held 7 instruction lines found VERBATIM in game listings (up to 67 shaders each); its temp
# registers were renamed. allowed_verbatim() below checks every ALLOW file against the player's listings when out\shadermap\listing is there.
ALLOW = {'tools/q/qshader_selftest.py': 'invented fixture lines for the q shader reader (tools\\q\\qshader.py): no line occurs in a game listing (allowed_verbatim)'}


def listing_runs(text):
    """-> [(first line number, run length)] of runs of >= RUN consecutive listing-shaped lines"""
    out, start, n = [], 0, 0
    for i, ln in enumerate(text.splitlines(), 1):
        if n and CF.match(ln):
            continue
        if LINE.match(ln):
            if not n:
                start = i
            n += 1
        else:
            if n >= RUN:
                out.append((start, n))
            n = 0
    if n >= RUN:
        out.append((start, n))
    return out


# ONE instruction quoted anywhere in a line (`because: mul r1.xyz_, r1.xyzz, c184` inside a sentence): a temp / export register with a swizzle or a bare
# temp, a comma, then a second register or constant operand
INLINE = re.compile(r'\b' + MNEMONIC + r'\s+-?(?:r\d+\.[xyzw_]{1,4}|r\d+|o(?:C|Pos|Depth)?\d*)\s*,\s*-?(?:[rc]\d+|c\[|tf\d+|vf\d+)')


def quoted_instructions(text):
    """-> [line number] of the lines of a labeller's answer that quote a shader instruction (q read store refuses such a batch: rule 1, the stored
    answers must be the labeller's own words). Register names alone (`c56`, `tf0`) are allowed: only an instruction with its operands is a quote."""
    return [i for i, ln in enumerate(text.splitlines(), 1) if LINE.match(ln) or INLINE.search(ln)]


def files_of(root):
    if os.path.isdir(os.path.join(root, '.git')) or os.path.isfile(os.path.join(root, '.git')):
        r = subprocess.run(['git', '-C', root, 'ls-files', '-z'], capture_output=True, timeout=120)
        if r.returncode == 0:
            return [f for f in r.stdout.decode('utf-8', 'replace').split('\0') if f]
    return [os.path.relpath(os.path.join(d, f), root) for d, _dn, fs in os.walk(root) for f in fs]


MARGIN = re.compile(r'^\s*(?:/\*[^*]*\*/)?\s*')


def instr_key(ln):
    """the instruction of a listing-shaped line without margin / prefix / spacing (`(p0) mul r1.x___, r2.xxxx, c3.yyyy`), or None for a line without
    two operands (`exec`, `retain_prev r6._`: too common to say anything)"""
    m = LINE.match(ln)
    if not m or ',' not in ln:
        return None
    s = re.sub(PREFIX, '', ln)
    s = MARGIN.sub('', s)
    return re.sub(r'\s+', ' ', s.strip())


def default_listing():
    try:
        r = subprocess.run(['git', 'rev-parse', '--git-common-dir'], cwd=os.path.dirname(os.path.abspath(__file__)), capture_output=True, text=True, timeout=30)
        c = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), r.stdout.strip()))
        return os.path.join(os.path.dirname(c), 'out', 'shadermap', 'listing')
    except (OSError, subprocess.SubprocessError):
        return ''


def allowed_verbatim(root, listing_dir):
    """-> (problems, note): every ALLOW file's instruction lines that occur verbatim in a game listing (rule 1: an exempt fixture must be invented)"""
    if not listing_dir or not os.path.isdir(listing_dir):
        return [], 'ALLOW files not checked against game listings (%s absent: py -I tools\\shaders\\shadermap\\shadermap.py --build makes it)' % (listing_dir or '?')
    game = set()
    for f in os.listdir(listing_dir):
        try:
            for ln in open(os.path.join(listing_dir, f), encoding='utf-8', errors='replace'):
                k = instr_key(ln)
                if k:
                    game.add(k)
        except OSError:
            continue
    bad = []
    for rel in sorted(ALLOW):
        try:
            text = open(os.path.join(root, rel), encoding='utf-8', errors='replace').read()
        except OSError:
            continue
        for i, ln in enumerate(text.splitlines(), 1):
            k = instr_key(ln)
            if k and k in game:
                bad.append('%s:%d: an ALLOW fixture line occurs verbatim in a game shader listing (rule 1: invent it, e.g. other temp registers)' % (rel, i))
    return bad, 'ALLOW files checked against %d distinct game instruction lines' % len(game)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..')))
    ap.add_argument('--listing', default=None, help='the game listings an ALLOW file is checked against (default: out\\shadermap\\listing of the main checkout)')
    a = ap.parse_args(argv)
    bad, note = allowed_verbatim(a.root, default_listing() if a.listing is None else a.listing)
    for rel in files_of(a.root):
        if rel.replace('\\', '/') in ALLOW:
            continue
        p = os.path.join(a.root, rel)
        try:
            if os.path.getsize(p) > 4_000_000:
                continue
            raw = open(p, 'rb').read()
        except OSError:
            continue
        if b'\0' in raw[:8192]:          # a binary file (every tracked text file is scanned, whatever its suffix: a listing in a .comp / .hlsl / .log fails too)
            continue
        text = raw.decode('utf-8', 'replace')
        for ln, n in listing_runs(text):
            bad.append('%s:%d: %d consecutive listing-shaped lines (rule 1: no microcode listing in a tracked file)' % (rel.replace('\\', '/'), ln, n))
    for b in bad:
        print(b)
    if not bad:
        print('listing_lint: no tracked file holds %d or more consecutive listing lines; %s' % (RUN, note))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
