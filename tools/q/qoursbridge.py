r"""q ours bridge (S111 OURS100 lane B OURSBRIDGE): per decision site of OUR code, the answers of the verbs that tie it to the game.

    py -I tools\q\qoursbridge.py --sites FILE.jsonl [--json]        one JSON object per line (the shape lane C's site table gives)
    py -I tools\q\qoursbridge.py --namecmp SRCFILE [--json]         stand-in site finder: every compare against a string literal in SRCFILE

A site record is a plain dict / JSON line:  {"file": "src/renderer_scene/front_end.cpp", "function": "ChooseEffect", "line": 355,
"kind": "pick", "text": "<the statement>" (optional: read from the file), "end_line": 357 (optional: a statement over several lines)}.
It depends on no other lane's code. Per site the bridge asks (answers are read from the verbs' own output, never guessed):

  feed     q feed FILE                       the guest-memory reads of the file (family, reader, writer status) at the site's lines
  pairs    q pairs FILE --all --json         game addresses cited within 3 lines of the site (MIRRORS / WATCHES / CITES)
  ostate   q ostate --fn F --facts --json    the render-state facts our function sets, at the site's lines
  diff     q exprdiff --all --json, q texdiff --json, q variantdiff     the diff rows whose "ours" side is the site's file:line;
           none of the three, and no ostate fact at the site: "no diff tool covers this site" (the queue's diff target)
  str      q str (namecmp sites only)        each string literal the site compares against: "image string at 0x.. (N code refs)",
           "no exact image string; N contain it (first 0x..)" (a prefix test), or "none"

A verb that fails or prints what this reader cannot parse gives "UNAVAILABLE (verb: why)" for the cell, never an empty answer.
Verb runs are one per RUN (feed: `q feed --table FILES` from a content-keyed cache; ostate: `--facts` for every function, then filtered here) or one per
FILE (pairs); `Bridge.prefetch(files)` makes them before the first site (S111 SHEETFAST). The string lookups go in one `q multi`. The Runner is injectable (the selftest fakes it).
"""
import argparse
import fnmatch
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
PLANT = os.environ.get('WWE_QOURSSHEET_PLANT', '')
NO_COVER = 'no diff tool covers this site'
CITE_WINDOW = 3          # q assume's rule: addresses cited within 3 lines of the site
MAX_SHOWN = 2            # answers listed per cell before "+N more"
LIT_MAX = 80


class BridgeError(Exception):
    pass


class Runner:
    """Runs q verbs as `py tools\\q\\q.py ...` from this checkout. run(argv) -> (rc, text); multi(list of argv) -> [(rc, text)]."""

    def __init__(self, root=ROOT):
        self.root = root

    def run(self, argv, timeout=900):
        p = subprocess.run([sys.executable, os.path.join(self.root, 'tools', 'q', 'q.py')] + list(argv), cwd=self.root,
                           capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=timeout)
        return p.returncode, p.stdout

    def multi(self, argvs, timeout=900):
        import shlex
        rc, text = self.run(['multi'] + [shlex.join(a) for a in argvs], timeout)
        return parse_multi(text, len(argvs)) if rc == 0 else [(rc, text)] * len(argvs)


_SEC = re.compile(r'^== \[(\d+)/(\d+)\] ')
_END = re.compile(r'^-- \[(\d+)/(\d+)\] exit (\d+)')


def parse_multi(text, n):
    """`q multi` output -> [(rc, body)] in question order."""
    out = {}
    cur, body = None, []
    for ln in text.splitlines():
        m = _END.match(ln)
        if m and cur is not None and int(m.group(1)) == cur:
            out[cur] = (int(m.group(3)), '\n'.join(body))
            cur, body = None, []
            continue
        m = _SEC.match(ln)
        if m and cur is None:
            cur, body = int(m.group(1)), []
            continue
        if cur is not None:
            body.append(ln)
    return [out.get(i + 1, (1, 'multi: no answer for question %d' % (i + 1))) for i in range(n)]


def _norm(p):
    return p.replace('\\', '/')


def _first(text):
    for ln in (text or '').splitlines():
        if ln.strip():
            return ln.strip()[:100]
    return 'no output'


def _json(text):
    i = text.find('{')
    if i < 0:
        raise ValueError('no JSON object')
    return json.loads(text[i:])


_AT = re.compile(r'([A-Za-z0-9_./\\-]+\.[A-Za-z0-9]+):(\d+)(?:-(\d+))?')


def _ats(strings):
    """['src/a.cpp:12', 'src/b.h:3-9'] -> [(file, lo, hi)]."""
    out = []
    for s in strings or ():
        for m in _AT.finditer(s):
            lo = int(m.group(2))
            out.append((_norm(m.group(1)), lo, int(m.group(3) or lo)))
    return out


def _overlap(lo, hi, a, b):
    return lo <= b and a <= hi


def _cap(items, shown=MAX_SHOWN):
    items = list(dict.fromkeys(items))
    s = '; '.join(items[:shown])
    return s + ('; +%d more' % (len(items) - shown) if len(items) > shown else '')


# ---------------------------------------------------------------------------------------------------------------------------------
class Bridge:
    def __init__(self, runner=None):
        self.r = runner or Runner()
        self._reset()

    def _reset(self):
        self._feed, self._pairs, self._ostate, self._diff, self._ostate_all = {}, {}, {}, None, None

    # -- per-verb indexes, each one run, each failure kept as the cell's text -----------------------------------------------
    def prefetch(self, files, fns=True):
        """The whole run's tables, each verb ONCE: `q feed --table` for all `files` (the content-keyed cache of qoursfeedtab.py), `q ostate --facts`
        for every function, the three diff verbs. Pairs stay one run per file (0.4 s). A sheet run calls this with its files before the first sheet."""
        todo = [f for f in dict.fromkeys(_norm(x) for x in files) if f not in self._feed]
        if todo:
            self._feed_fetch(todo)
        if fns:
            self._ostate_load()
        self.diff_index()

    def _feed_fetch(self, files):
        rc, text = self.r.run(['feed', '--table'] + list(files))
        if rc != 0:
            for f in files:
                self._feed[f] = 'UNAVAILABLE (feed: %s)' % _first(text)
            return
        by = {f: [] for f in files}
        for ln in text.splitlines():
            m = re.match(r'^(\S+?):(\d+)\s+(.*)$', ln)
            if m and m.group(1) in by:
                by[m.group(1)].append((int(m.group(2)), re.sub(r'\s+', ' ', m.group(3)).strip()[:110]))
        self._feed.update(by)

    def feed_rows(self, f):
        if f not in self._feed:
            self._feed_fetch([f])
        return self._feed[f]

    def pairs_rows(self, f):
        if f not in self._pairs:
            rc, text = self.r.run(['pairs', f, '--all', '--json'])
            try:
                if rc != 0:
                    raise ValueError(_first(text))
                rows = [(p.get('file', '').replace('\\', '/'), int(p.get('line', 0)), p.get('game', ''), p.get('rel', ''))
                        for p in _json(text).get('pairs', [])]
            except (ValueError, TypeError, KeyError) as e:
                rows = 'UNAVAILABLE (pairs: %s)' % e
            self._pairs[f] = rows
        return self._pairs[f]

    def _ostate_load(self):
        """`q ostate --facts` ONCE per run (it builds every function's facts whatever --fn asks for: 5 s a call)"""
        if self._ostate_all is None:
            rc, text = self.r.run(['ostate', '--facts'])
            try:
                if rc != 0:
                    raise ValueError(_first(text))
                self._ostate_all = list(_json(text).get('facts', []))
            except (ValueError, TypeError, KeyError) as e:
                self._ostate_all = 'UNAVAILABLE (ostate: %s)' % e
        return self._ostate_all

    def ostate_facts(self, fn):
        if fn not in self._ostate:
            allf = self._ostate_load()
            if isinstance(allf, str):
                self._ostate[fn] = allf
                return allf
            facts = []
            for x in allf:
                name = x.get('fn', '')                   # qostate.select's rule for --fn
                if not (fn == name or fnmatch.fnmatchcase(name, fn) or name.endswith('::' + fn) or fn in x.get('game', [])):
                    continue
                at = _ats([x.get('at', '')])
                v = x.get('value')
                v = v.get('rule', v) if isinstance(v, dict) else v
                facts.append((at[0] if at else ('', 0, 0), '%s=%s' % (x.get('field', '?'), str(v)[:50])))
            self._ostate[fn] = facts
        return self._ostate[fn]

    def diff_index(self):
        """{tool: rows | 'UNAVAILABLE ...'}, rows = [(file, lo, hi, summary)] read from the three diff verbs' own output."""
        if self._diff is None:
            d = {}
            for tool, argv in (('exprdiff', ['exprdiff', '--all', '--json']), ('texdiff', ['texdiff', '--json']),
                               ('variantdiff', ['variantdiff'])):
                rc, text = self.r.run(argv)
                try:
                    if rc != 0:
                        raise ValueError(_first(text))
                    d[tool] = getattr(self, '_rows_' + tool)(text)
                except (ValueError, TypeError, KeyError) as e:
                    d[tool] = 'UNAVAILABLE (%s: %s)' % (tool, e)
            self._diff = d
        return self._diff

    @staticmethod
    def _rows_exprdiff(text):
        out = []
        for r in _json(text).get('rows', []):
            for f, lo, hi in _ats(r.get('ours_at')):
                out.append((f, lo, hi, '%s %s' % (r.get('input', '?'), r.get('verdict', '?'))))
        return out

    @staticmethod
    def _rows_texdiff(text):
        out = []
        for r in _json(text).get('rows', []):
            for o in r.get('ours', []):
                for f, lo, hi in _ats(o.get('at')):
                    out.append((f, lo, hi, '%s:%s s%s %s' % (r.get('effect', '?'), r.get('stage', '?'), r.get('slot', '?'),
                                                              o.get('flag', r.get('flag', '?')))))
        return out

    @staticmethod
    def _rows_variantdiff(text):
        out = []
        tail = re.compile(r'\[((?:[A-Za-z0-9_./\\-]+\.[A-Za-z0-9]+:\d+(?:-\d+)?(?:, )?)+)\]\s*$')
        for ln in text.splitlines():
            m = tail.search(ln)
            if m:
                summ = re.sub(r'\s+', ' ', ln.split('--')[0]).strip()[:90]
                for f, lo, hi in _ats([m.group(1)]):
                    out.append((f, lo, hi, summ))
        return out

    # -- one site -------------------------------------------------------------------------------------------------------------
    def site_text(self, s):
        if s.get('text'):
            return s['text']
        try:
            with open(os.path.join(self.r.root, s['file']), encoding='utf-8', errors='replace') as fh:
                lines = fh.read().splitlines()
            return ' '.join(lines[s['line'] - 1:int(s.get('end_line') or s['line'])])
        except (OSError, IndexError):
            return ''

    def answer(self, s, strmap=None):
        if PLANT == 'bridge_per_site':       # the selftest's planted twin: every site re-runs its verbs (the S111 20-minute run)
            self._reset()
        f = _norm(s['file'])
        lo = int(s['line'])
        hi = int(s.get('end_line') or lo)
        a = {}
        rows = self.feed_rows(f)
        if isinstance(rows, str):
            a['feed'] = rows
        else:
            hit = ['L%d %s' % (l, t) for l, t in rows if lo <= l <= hi]
            a['feed'] = ('%d feed row(s): %s' % (len(hit), _cap(hit, 1))) if hit else 'no feed row'
        rows = self.pairs_rows(f)
        if isinstance(rows, str):
            a['pairs'] = rows
        else:
            hit = ['0x%s %s (L%d)' % (g, rel, l) for pf, l, g, rel in rows if pf == f and lo - CITE_WINDOW <= l <= hi + CITE_WINDOW]
            a['pairs'] = ('%d cite(s): %s' % (len(set(hit)), _cap(hit))) if hit else 'no cite within %d lines' % CITE_WINDOW
        fn = s.get('function', '')
        facts = self.ostate_facts(fn) if fn else 'UNAVAILABLE (ostate: no function on the site)'
        nostate = 0
        if isinstance(facts, str):
            a['ostate'] = facts
        else:
            hit = [t for (ff, l, h), t in facts if ff == f and _overlap(lo, hi, l, h)]
            nostate = len(hit)
            a['ostate'] = ('%d fact(s): %s' % (len(hit), _cap(hit))) if hit else 'no fact at this site (%d in the function)' % len(facts)
        cover, bad = [], []
        for tool, rows in self.diff_index().items():
            if isinstance(rows, str):
                bad.append(rows)
                continue
            hit = [t for ff, l, h, t in rows if ff == f and _overlap(lo, hi, l, h)]
            if hit:
                cover.append('%s: %d row(s) %s' % (tool, len(set(hit)), _cap(hit, 1)))
        if cover:
            a['diff'] = ' / '.join(cover)
        elif bad:
            a['diff'] = ' / '.join(bad)             # a failed verb is not "none covers it"
        elif nostate:
            a['diff'] = 'ostate fact only (q codediff pairs it when the block is a MIRRORS pair)'
        else:
            a['diff'] = NO_COVER
        if s.get('kind') == 'namecmp':
            lits = literals(self.site_text(s))
            a['str'] = _cap(['"%s": %s' % (x, (strmap or {}).get(x, 'UNAVAILABLE (str: not looked up)')) for x in lits], 99) \
                if lits else 'no string literal on the site'
        a['covered'] = bool(cover) or bool(nostate)
        a['line'] = ' | '.join('%s: %s' % (k, a[k]) for k in ('feed', 'pairs', 'ostate', 'diff', 'str') if k in a)
        return a

    def run_sites(self, sites):
        sites = [dict(s) for s in sites]
        lits = []
        for s in sites:
            if s.get('kind') == 'namecmp':
                lits += literals(self.site_text(s))
        strmap = self.lookup_strings(sorted(set(lits)))
        for s in sites:
            s['bridge'] = self.answer(s, strmap)
        return sites

    # -- string lookups ---------------------------------------------------------------------------------------------------------
    def lookup_strings(self, lits):
        """{literal: 'image string at 0x.. (N code refs)' | 'no exact image string; N contain it (first 0x..)' | 'none'}"""
        if not lits:
            return {}
        qs = []
        for x in lits:
            qs.append(['str', '^' + re.escape(x) + '$', '--unref'])
            qs.append(['str', re.escape(x), '--unref'])
        res = self.r.multi(qs)
        out = {}
        for i, x in enumerate(lits):
            (rc1, t1), (rc2, t2) = res[2 * i], res[2 * i + 1]
            if rc1 != 0:
                out[x] = 'UNAVAILABLE (str: %s)' % _first(t1)
                continue
            m = re.search(r'^\s+(0x[0-9A-Fa-f]{8}) "', t1, re.M)
            if m:
                body = t1[m.end():].split('\n  0x')[0]
                refs = len(re.findall(r'\bsub_[0-9A-Fa-f]{8}\b', body)) + len(re.findall(r'data words pointing', body))
                out[x] = 'image string at %s (%d code/data ref%s)' % (m.group(1), refs, '' if refs == 1 else 's')
                continue
            m = re.match(r'(\d+) strings match', t2.strip()) if rc2 == 0 else None
            if rc2 != 0:
                out[x] = 'UNAVAILABLE (str: %s)' % _first(t2)
            elif m and int(m.group(1)) > 0:
                first = re.search(r'^\s+(0x[0-9A-Fa-f]{8}) "', t2, re.M)
                out[x] = 'no exact image string; %s contain it%s' % (m.group(1), ' (first %s)' % first.group(1) if first else '')
            else:
                out[x] = 'none'
        return out


# ---------------------------------------------------------------------------------------------------------------------------------
_LIT = r'"((?:[^"\\\n]|\\.)*)"'
_CMP = [re.compile(r'(?:==|!=)\s*' + _LIT), re.compile(_LIT + r'\s*(?:==|!=)'),
        re.compile(r'(?:strcmp|strncmp|stricmp|rfind|compare|find|starts_with|ends_with|StartsWith|EndsWith|EqualsIgnoreCase)\s*\([^;"]*?,\s*' + _LIT),
        re.compile(r'(?:strcmp|strncmp|stricmp|rfind|compare|find|starts_with|ends_with|StartsWith|EndsWith|EqualsIgnoreCase)\s*\(\s*' + _LIT)]


def literals(text):
    """The string literals a statement compares against (a name test), in order, without duplicates."""
    found = {}
    for p in _CMP:
        for m in p.finditer(text):
            if m.group(1) and len(m.group(1)) <= LIT_MAX:
                found.setdefault(m.group(1), m.start(1))
    return sorted(found, key=found.get)


def scan_namecmp(path, root=ROOT):
    """Stand-in site finder for the proof: one site per line that compares against a literal (comments cut). Lane C's site table
    replaces it; the function name is the nearest preceding line shaped like a definition (a guess: the bridge only uses it for ostate)."""
    full = path if os.path.isabs(path) else os.path.join(root, path)
    rel = _norm(os.path.relpath(full, root))
    defn = re.compile(r'^[A-Za-z_][\w:<>,\s\*&~]*?\b([A-Za-z_~]\w*)\s*\([^;]*\)\s*(?:const\s*)?(?:noexcept\s*)?\{\s*$')
    fn, sites = '', []
    with open(full, encoding='utf-8', errors='replace') as fh:
        for n, ln in enumerate(fh.read().splitlines(), 1):
            m = defn.match(ln)
            if m and m.group(1) not in ('if', 'for', 'while', 'switch', 'catch'):
                fn = m.group(1)
            code = re.sub(r'//.*$', '', ln)
            if literals(code):
                sites.append({'file': rel, 'function': fn, 'line': n, 'kind': 'namecmp', 'text': code.strip()})
    return sites


def format_rows(sites):
    out = []
    for s in sites:
        out.append('%s:%s %s %s  %s' % (s['file'], s['line'], s.get('function', ''), s.get('kind', ''), s['bridge']['line']))
    return '\n'.join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(description='the bridge answers per decision site of our code (S111 OURS100 lane B)')
    ap.add_argument('--sites', help='JSON lines: {file, function, line, kind, [text], [end_line]}')
    ap.add_argument('--namecmp', help='a source file: its compares against string literals as sites')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    if bool(a.sites) == bool(a.namecmp):
        ap.error('give exactly one of --sites / --namecmp')
    if a.namecmp:
        sites = scan_namecmp(a.namecmp)
    else:
        with open(a.sites, encoding='utf-8') as fh:
            sites = [json.loads(x) for x in fh if x.strip()]
    sites = Bridge().run_sites(sites)
    print(json.dumps(sites, indent=1) if a.json else format_rows(sites))
    return 0


if __name__ == '__main__':
    sys.exit(main())
