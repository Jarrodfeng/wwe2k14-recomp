r"""q answer (S111 QANSWER, Jarrod 2026-11-29: "seconds is the goal"): a symptom -> the settled cause in SECONDS when it is already lodged, no probe.

    py tools/q/q.py answer "SYMPTOM" [--json] [--budget S] [--no-pack] [--out PACK]

Two blind re-find tests (the belt nameplate black bar, the black mini-tron) found the lodged cause with one `q fact` of the symptom's words, after a
probe of 1-2 minutes and 75-86k tokens. This verb reads what such a probe would read first and decides, mechanically (no model), ONE verdict:

  LODGED      a lodged [C] cause answers the symptom: print the top 1-3 (note, game functions, our sites, the one line to act on). No probe.
  PARTIAL     the right area but no [C] cause: print the area and say "send a probe with this pack" + the pack path (the full `q brief`
              pack is written in the BACKGROUND to out\briefs\answer_<slug>.md; ready in about a minute; --no-pack skips it).
  NOT LODGED  nothing scores: said plainly, plus the pack path.

THE SOURCES (every one is read offline, in-process; each honours the holdout WWE_QROUTE_EXCLUDE / out\harness\qholdout.txt of tools\q\qholdout.py):
  claim   a live [C] row of db\claims (qclaimview.all_rows + live: superseded rows struck, excluded notes dropped)
  note    a research note (docs\research\**\*.md) with an `## Answer` / `## Verdict` section holding a [C] mark: title + the lines before the first
          `##` (the report it answers) + the answer text. A settle note IS the lodged cause even when its claims were never lodged to db.
  section a docs\systems / formats / modules section (qfact index, the symptom's words) that carries a [C] mark in its best window: up to 3 lines
          AND up to WIN_CHARS characters (a page bullet is often a whole paragraph of one note: three of them are three notes' facts, and their
          union covered a symptom no one of them answers); the agreement keys are the window's own, not the whole section's
The same reads `q brief` makes run beside it under the wall budget (default 20 s; what was skipped is printed): `settled` (qsettled), `route`
(pages / units: the PARTIAL area), `claims` and `site` (`settled` / `claims` from qbrief.plan, `route` / `site` planned here; run with qbrief.real_runner as a library; the `symptom fact` call is the in-process
qfact search here). qbrief itself is not changed.

THE SCORE RULE.
  T      the symptom's content words, stemmed (trailing s), without STOP + GENERIC (black, screen, match, show, flat, phone, ...: words every bug
         report has). w(t) = ln((N+1)/(df+1)) over the claim rows + notes; t is SPECIFIC when df <= 5 % of N.
  M      the terms of T found in the candidate (a token equals the term, or the term + >= 3 letters at its start / end: `plate` in `nameplate`).
  m      the number of SPECIFIC terms in M.          c = sum w(M) / sum w(T)   (coverage of what the symptom says).
  A candidate QUALIFIES when it is a [C] cause (claim / note answer / section with [C] in the window), has the cause shape (a note answer always;
  a row / section says because / cause / never / instead / fault / wrong / fix ...), m >= min(3, number of specific terms of T) with at least 2
  specific terms in T, and c >= 0.45.
  The qualifying ones AGREE with the best ONLY when they share a game FUNCTION (a `sub_82xxxxxx` the index lists as a function start; never one of our files, a
  note name, or a data global: tools\q\qanswer_game.py, S111 QANSWER2 review F3). The same module holds the other two judgements, stated in its docstring:
  NOT-A-CAUSE notes ("the code did the right thing", "the premise is wrong": verdict `lodged: NOT A BUG (note)`, never LODGED) and notes superseded by a later
  one (WITHDRAWN / "corrects STEM" / "STEM is wrong": dropped), and the GAME RULE + UNREAD tie-in (`LODGED (game rule + UNREAD)`: a [C] rule row names the
  game function and field of an UNREAD lead of `q gamediff`, so our replacement never reads it).
  LODGED  = the best qualifies AND m >= LODGE_M (3: a symptom with only two specific terms qualifies a candidate for PARTIAL, never LODGED)
            AND (a second qualifying candidate agrees with it, the PASSAGES that scored both naming the shared function, OR it is STRONG: c >= 0.90 and
                 m >= 4 and the same coverage with compound / inflection matches (`break` in `breaking`) at half weight, and the covered terms' idf mass >= STRONG_MASS)
            AND no qualifying candidate OUTSIDE the agreeing group covers >= 90 % as much of the symptom as the best (c ratio): that is two causes
            in two areas, PARTIAL with both named. A weaker disagreeing one is printed as `also scores`.
  PARTIAL = something overlaps (a candidate of any mark with m >= 2, a qualifying-but-disagreeing group, or a routed unit naming >= 3 specific terms).
  NOT LODGED = else.   Rule 4: weak overlap (generic words, one or two terms) NEVER prints LODGED; a wrong LODGED costs more than a probe.

THE REPORT (S111 ANSWERWORDS, tools\q\qanswer_report.py): a note's passage is its title + the best window of its ANSWER alone; the note's own `Report:` text (how the bug looked,
in the player's words) is scored apart, and the symptom terms only the report holds count at HALF weight (m, c, the STRONG mass), unless the answer refutes itself ("ruled out",
"not the cause"). A report match alone never lodges: it lets a note whose answer is in other words qualify and then agree with a row on the same game function.
THE TIE-IN: `LODGED (game rule + CLASS)` for UNREAD (tools\q\qanswer_game.py) and DIFFERS / FORMAT / SHADER leads of `q gamediff` (tools\q\qanswer_ties.py: the joins).

Selftest (planted twins, offline): py -I tools\q\qanswer_selftest.py
"""
import argparse
import glob
import json
import math
import os
import re
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
ROOT = os.path.dirname(os.path.dirname(HERE))
import qanswer_game as G  # noqa: E402
import qanswer_report as R  # noqa: E402
BUDGET = 20.0
SPEC_DF = 0.05
MIN_COV = 0.45
STRONG_MASS = 18.0         # ANSWER STRONG: a lone candidate's covered terms weigh >= this (sum of ln((N+1)/(df+1))); the measured lone consistent ones weigh >= 20.9, CAMSLOT's four common words 14.9
STRONG_COV, STRONG_M = 0.90, 4    # a LONE candidate must cover (almost) the whole symptom: the settled note's own report echoes it (the 0.85 of a note on another belt is not enough)
CLASH = 0.90               # a qualifying candidate that does NOT agree with the best and covers >= 90 % as much of the symptom: two causes, PARTIAL
WIN_CHARS = 600            # a section window: at most 3 lines and at most this many characters (one long bullet is a window of its own)
LODGE_M = 3                # Rule 4: LODGED needs the best to hold >= 3 specific terms (two agreeing rows on two terms are weak overlap)
HEAVY_W = 5.0              # a symptom term at least this heavy (log((N+1)/(df+1)): df <= ~0.7 % of the candidates) is DISTINCTIVE: the best must hold it
NOTE_W, NOTE_CHARS = 8, 1600  # a note's scoring passage: its title + the best window of at most 8 lines / 1600 characters of its head and answer
PLANT = ''               # selftest only: 'naive' = any shared word is a LODGED cause (the rule the twins must FAIL)


class AnswerError(Exception):
    pass


STOP = set('the a an of and in is to how what does where which for on by it its with from at as or be do why when who this that these those his her their '
           'our ours was were are has have had not but into over than then them they there here also very just only each all any can could would should '
           'will been being while during after before between across onto upon about again same one two stay stays still too out off per'.split())
GENERIC = set('black screen screens match matches show shows shown showing solid flat part lower upper phone pc alike game original frame frames '
              'wrong bug problem issue broken looks look seems seem appears appear missing instead normal always never again all time times '
              'bright dark white big small left right top bottom turn turns point '
              'settle probe opus s110 s111 run runs'.split())     # the last row: a note's process words (its head says "settle probe, S110, 0 game runs"): never a symptom's content
CAUSE_RE = re.compile(r"\b(because|cause[sd]?|fault|bug|wrong|never|instead|without|fix(?:ed)?|so (?:it|the|ours|that)|drops?|loses?|missing|"
                      r"not (?:set|read|bound|applied|drawn|advanced|updated|written)|only when|until)\b", re.I)
RE_MARK_C = re.compile(r'\[C[\] ,:]')
RE_ADDR = re.compile(r'(?:sub_|0x)(8[23][0-9A-Fa-f]{6})(?![0-9A-Za-z_])')
RE_FILE = re.compile(r'`([\w./\\-]+\.(?:h|cpp|hpp|py|toml))(?::\d+(?:-\d+)?)?`')
RE_ANS = re.compile(r'^##\s+(Answer|Verdict|The answer)\b', re.I)


def stem(w):
    if len(w) > 4 and w.endswith('ies'):
        return w[:-3] + 'y'
    if len(w) > 3 and w.endswith('s') and not w.endswith('ss'):
        return w[:-1]
    return w


GENERIC_S = {stem(w) for w in GENERIC}
STOP_S = STOP | {stem(w) for w in STOP}      # the terms are stemmed before the test: `this` -> `thi`, `does` -> `doe`


def toks(text):
    return [stem(t) for t in re.findall(r'[a-z0-9]+', str(text).lower())]


def terms_of(symptom):
    """-> [stem] the symptom's content words in order, once each"""
    out = []
    for t in toks(re.sub(r"'s\b", '', symptom)):
        if len(t) < 3 and not PLANT == 'naive':
            continue
        if t in STOP_S or (t in GENERIC_S and PLANT != 'naive'):
            continue
        if t.isdigit() or t in out:
            continue
        out.append(t)
    return out


def has(term, tokset, toklist):
    if term in tokset:
        return True
    if len(term) >= 4:
        for tk in toklist:
            if len(tk) - len(term) >= 3 and (tk.startswith(term) or tk.endswith(term)):
                return True
    return False


class Corpus:
    """df / weight per term over a list of document texts"""

    def __init__(self, T, texts):
        sets = [set(toks(x)) for x in texts]
        self.N = max(len(sets), 1)
        self.df = {t: sum(1 for d in sets if t in d) for t in T}
        self.w = {t: math.log((self.N + 1) / (self.df[t] + 1)) for t in T}
        self.spec = {t for t in T if self.df[t] <= SPEC_DF * self.N}


def score_text(T, corp, text):
    """-> (matched terms list, m specific matched, c coverage)"""
    tl = toks(text)
    ts = set(tl)
    M = [t for t in T if has(t, ts, tl)]
    tot = sum(corp.w[t] for t in T) or 1.0
    return M, sum(1 for t in M if t in corp.spec), sum(corp.w[t] for t in M) / tot


def keys_of(text, extra=()):
    k = {'sub_' + a.upper() for a in RE_ADDR.findall(text)}
    k |= {os.path.basename(f.replace('\\', '/')).lower() for f in RE_FILE.findall(text)}
    k |= {str(e).lower() for e in extra if e}
    return k


def first_line(text, n=260):
    for ln in str(text).splitlines():
        s = ln.strip().strip('*').strip()
        if s and not s.startswith('#'):
            return s if len(s) <= n else s[:n - 3] + '...'
    return ''


# ---- the sources ----------------------------------------------------------------------------------------------------------------------------

def claim_cands(rows):
    import qclaimview
    live, _ = qclaimview.live(rows)
    out = []
    for r in live:
        if not str(r.get('mark', '')).strip().upper().startswith('C'):
            continue
        txt = ' '.join(str(r.get(k) or '') for k in ('claim', 'evidence'))
        fn = str(r.get('function') or r.get('address') or '')
        out.append({'kind': 'claim', 'where': str(r.get('note') or '?'), 'text': txt, 'line': str(r.get('claim') or ''), 'fn': fn,
                    'keys': keys_of(txt, [fn.lower() if fn.lower().startswith('sub_') else ('sub_' + fn[2:].upper() if fn.lower().startswith('0x') else fn)]),
                    'cause': bool(CAUSE_RE.search(txt)), 'markC': True})
    return out


_LINES = {}                                              # path -> its first 260 lines (one read per process: the batch asks for the notes once per held-out note)


def read_lines(p):
    if p not in _LINES:
        try:
            with open(p, encoding='utf-8', errors='replace') as f:
                _LINES[p] = f.read().splitlines()[:260]
        except OSError:
            _LINES[p] = None
    return _LINES[p]


def note_cands(files=None, limit_chars=3000, dropped=None):
    """research notes with an `## Answer` section. A note withdrawn or corrected by a later note (qanswer_game.superseded) is dropped (named in `dropped`, a dict, when
    given); a note whose answer says the code is right carries nobug=True (a NOT-A-BUG candidate, never a cause)"""
    import qholdout
    ex = qholdout.stems()
    out, reads = [], {}
    files = files if files is not None else glob.glob(os.path.join(ROOT, 'docs', 'research', '**', '*.md'), recursive=True)
    for p in files:
        stem_ = qholdout.stem_of(p)
        if stem_ in ex:
            continue
        lines = read_lines(p)
        if lines is None:
            continue
        reads[stem_] = ('\n'.join(lines), lines)
        first = next((i for i, ln in enumerate(lines) if ln.startswith('## ')), len(lines))
        head = lines[:first]
        j = next((i for i, ln in enumerate(lines) if RE_ANS.match(ln)), None)
        ans = []
        if j is not None:
            for ln in lines[j + 1:]:
                if ln.startswith('## '):
                    break
                ans.append(ln)
        if not ans:
            continue
        a = '\n'.join(ans)[:limit_chars]
        settled = bool(RE_MARK_C.search(a)) or (not re.search(r'\[[LU][\] ,:]', a) and re.search(r'settle probe', '\n'.join(lines[:3]), re.I) is not None)
        if not settled:                                  # an answer with no [C] counts only when the note calls itself a settle probe and the answer holds no [L] / [U]
            continue
        h = '\n'.join(head[:14])
        rel = os.path.relpath(p, ROOT).replace('/', '\\')
        out.append({'kind': 'note', 'where': rel, 'text': h + '\n' + a, 'line': first_line(a), 'fn': '', 'keys': keys_of(a, [stem_.lower()]) | keys_of(h),
                    'cause': True, 'markC': True, 'nobug': G.is_nobug(a), 'stem': stem_,
                    'ans': a, 'report': '' if R.refuted(a) else R.report_of(lines)})      # ANSWERWORDS: the report is scored beside the answer (qanswer_report); a refuting answer has none
    drop = G.superseded(reads, set(reads))
    if dropped is not None:
        dropped.update(drop)
    return [c for c in out if c['stem'] not in drop]


def section_cands(T, limit=30):
    """docs\\systems / formats / modules sections (the qfact index) the symptom's words reach; scored in a 3-line window with a [C] mark"""
    import qfact
    hits = []
    try:
        con, _ = qfact.connect()
        for kind in ('system', 'format', 'module'):     # per kind: the top 30 overall are mostly claim rows and db entries
            hits.extend(qfact.search(con, T, limit // 2, kind)['hits'])
    except Exception:                                   # the index cannot be had: no section source (said in the report)
        return None
    out = []
    for h in hits:
        row = con.execute('SELECT text FROM chunks WHERE file = ? AND line = ?', (h['file'], h['line'])).fetchone()
        if not row:
            continue
        out.append({'kind': 'section', 'where': '%s:%d' % (h['file'], h['line']), 'heading': h['heading'], 'text': row['text'], 'fn': '', 'keys': keys_of(row['text'])})
    return out


def window_text(T, corp, text, w=3, chars=WIN_CHARS, prefix=''):
    """the best window of a section (at most w lines and `chars` characters; a longer line alone): (window text, matched, m, c) by coverage.
    prefix: a line scored with every window but not part of it (a note's title)"""
    lines = text.splitlines() or ['']
    best = None
    for i in range(len(lines)):
        j = i + 1
        while j < len(lines) and j - i < w and len('\n'.join(lines[i:j + 1])) <= chars:
            j += 1
        win = '\n'.join(lines[i:j])
        M, m, c = score_text(T, corp, prefix + '\n' + win if prefix else win)
        if best is None or (c, m) > (best[3], best[2]):
            best = (win, M, m, c)
    return best


# ---- the decision -----------------------------------------------------------------------------------------------------------------------------

def analyse(symptom, rows, notes, sections, corpus_texts=None, section_source=True, funcs=None, leads=None):
    """-> dict: verdict, terms, cands (scored, best first), top (the printed 1-3), why. rows: claim rows; notes: note_cands(); sections: section_cands()
    (None = source unavailable). funcs: the set of game function starts (None = the index's; a selftest plants its own); leads: qanswer_game.load_leads() rows
    (None = no gamediff tie-in). Verdicts: LODGED (basis '' or 'game rule + UNREAD'), NOT A BUG (a note's answer says the code is right), PARTIAL, NOT LODGED."""
    T = terms_of(symptom)
    cands = claim_cands(rows) + list(notes)
    texts = corpus_texts if corpus_texts is not None else [c['text'] for c in cands]
    corp = Corpus(T, texts) if T else None
    res = {'terms': T, 'verdict': 'NOT LODGED', 'top': [], 'weak': [], 'why': '', 'sources': {'claims': len(rows), 'notes': len(notes), 'sections': -1 if sections is None else len(sections)}}
    if not T:
        res['why'] = 'the symptom has no content words beyond the generic ones (black, screen, match, show ...)'
        return res
    spec = [t for t in T if t in corp.spec]
    need = min(3, len(spec))
    res['specific'] = spec
    scored = []
    for c in cands:
        rep, awin = [], None
        if c['kind'] == 'note':          # ANSWER14: a note's terms must meet in ONE passage (its title + a NOTE_W-line window), not be spread over a long answer: a long
            title, _, rest = c['text'].partition('\n')         # note about another thing scatters the words of any symptom (CACCAM -> a Create-a-Finisher note)
            _w, M, m, cov = window_text(T, corp, rest, w=NOTE_W, chars=NOTE_CHARS, prefix=title)
            awin = None
            if c.get('report') and c.get('ans') is not None and _w not in c['ans']:      # ANSWERWORDS: the best window is in the HEAD (the report): the note's own best ANSWER window names its cause (below: wfk)
                aw = window_text(T, corp, c['ans'], w=NOTE_W, chars=NOTE_CHARS, prefix=title)
                awin = aw[0] if aw[1] else None
            _w = title + '\n' + _w                  # the passage that scored = title + window
            if c.get('report'):                     # ANSWERWORDS: the symptom's terms only the REPORT holds count at half weight (qanswer_report)
                Mr, _m, _c = score_text(T, corp, title + '\n' + c['report'])
                rep = [t for t in Mr if t not in M]
                M = M + rep
                m += sum(1 for t in rep if t in corp.spec)
                cov = (sum(corp.w[t] for t in M if t not in rep) + R.REPORT_W * sum(corp.w[t] for t in rep)) / (sum(corp.w[t] for t in T) or 1.0)
        else:
            _w = c['text']
            M, m, cov = score_text(T, corp, c['text'])
        if M:
            scored.append(dict(c, M=M, m=m, c=cov, win=_w, Mrep=rep, awin=awin))
    for s in sections or []:
        win, M, m, cov = window_text(T, corp, s['text'])
        if M:
            scored.append(dict(s, text=win, win=win, keys=keys_of(win), M=M, m=m, c=cov, markC=bool(RE_MARK_C.search(win)), cause=bool(CAUSE_RE.search(win)),
                               line=first_line('\n'.join(l for l in win.splitlines() if RE_MARK_C.search(l)) or win)))
    for s in scored:
        s['score'] = round(s['c'] + 0.05 * s['m'], 3)
        if PLANT == 'naive':
            s['qual'] = bool(s['M'])
        else:
            s['qual'] = bool(s['markC'] and s['cause'] and len(spec) >= 2 and s['m'] >= need and s['c'] >= MIN_COV)
    scored.sort(key=lambda s: -s['score'])
    fset = G.funcs() if funcs is None else funcs
    for s in scored:
        s['fk'] = G.fkeys(s['keys'], fset)           # the game FUNCTIONS of the candidate: the only thing two candidates agree on (qanswer_game)
        s['wfk'] = G.fkeys(keys_of(s['win']), fset) if s['kind'] == 'note' else s['fk']   # ANSWER STRONG: the functions of the PASSAGE that scored (a long note names many elsewhere)
        if s.get('awin'):                # ANSWERWORDS: the passage that scored is the REPORT (in the head): the note's cause is its best answer window (a symptom term in it)
            s['wfk'] = s['wfk'] | G.fkeys(keys_of(s['awin']), fset)
    res['cands'] = scored
    qual = [s for s in scored if s['qual']]
    if qual:
        best = qual[0]
        nb = bool(best.get('nobug'))                 # the best is a note saying the code is right: a NOT-A-BUG candidate, never a cause
        agree = lambda s: bool(s['fk'] & best['fk'])
        group = [s for s in qual if s is best or (agree(s) and bool(s.get('nobug')) == nb)]
        contra = [s for s in qual if s is not best and agree(s) and bool(s.get('nobug')) != nb]     # a cause and a "not a bug" on the same function: they disagree
        other = [s for s in qual if s not in group and s not in contra]
        clash = [s for s in other if s['c'] >= CLASH * best['c']] + contra
        res['near'] = other[:3]
        # ANSWER STRONG: a LONE candidate is strong only when (a) its coverage holds with a compound / inflection match (`break` in `breaking`, `mean` in
        # `meaning`) counted at half, and (b) its covered terms carry >= STRONG_MASS of idf weight (four common words are not a cause); two candidates agree
        # only when the PASSAGES that scored name the shared function
        wt = set(toks(best['win']))
        solid = sum(corp.w[t] * (1.0 if t in wt else 0.5) for t in best['M']) / (sum(corp.w[t] for t in T) or 1.0)
        mass = sum(corp.w[t] * (R.REPORT_W if t in best.get('Mrep', ()) else 1.0) for t in best['M'])      # a report-only term weighs half here too
        strong = best['c'] >= STRONG_COV and best['m'] >= STRONG_M and solid >= STRONG_COV and mass >= STRONG_MASS
        wgroup = [s for s in group if s is best or bool(s['wfk'] & best['wfk'])]
        # S111 2026-11-29: a best note whose answer names no game function (GLAREROT: "a_i = ... + S+200 ...") agrees with nothing, so the rule
        # row naming F + the offset (POSTDEFAULTS) sits outside its group. The wider search over every qualifying row runs ONLY then, and a tie it
        # finds counts only when the lead's offset is in the best's own text: the best and the rule row speak of the same field. (Unrestricted,
        # it lodged LOGOSTAGE / STOREABSENT / CACCAM / CUTREACH2 on STAGELESS2 through the light manager's +100, a field ~20 functions read:
        # STRUCTWIDE's batch.)
        tie = None if (nb or clash or best['m'] < LODGE_M) else G.tie_in(group, leads or [], symptom)
        if tie is None and not (nb or clash or best['m'] < LODGE_M) and not best.get('fk'):
            wide = G.tie_in(qual, leads or [], symptom)
            if wide and any(G.lead_named(l, best['text']) for l in wide[1]):
                tie = (wide[0], [l for l in wide[1] if G.lead_named(l, best['text'])])
        # ANSWER14: a symptom's DISTINCTIVE words (df >= 1 in the library, weight >= HEAVY_W: "style", "chcommon", "condition") name what is wrong; a best that
        # holds none of one of them answers a neighbour topic (CHCOMMONCUBE -> a stage-cube note), never LODGED (the rule row of a gamediff tie-in is judged by its function)
        miss = [t for t in T if corp.df[t] >= 1 and corp.w[t] >= HEAVY_W and t not in best['M']]
        if miss and not tie and PLANT != 'naive':
            res['verdict'] = 'PARTIAL'
            res['top'] = qual[:3]
            res['why'] = 'the best covers %.2f of the symptom but holds none of its distinctive term(s) %s: a neighbour topic, not the cause' % (best['c'], ' '.join(miss))
            return res
        if PLANT == 'naive' or tie or (not clash and best['m'] >= LODGE_M and (len(wgroup) >= 2 or strong)):
            res['verdict'] = 'NOT A BUG' if (nb and PLANT != 'naive') else 'LODGED'
            res['basis'] = 'game rule + ' + tie[1][0].get('cls', 'UNREAD') if tie else ''
            if tie:
                group = [tie[0]] + [g for g in group if g is not tie[0]]
                res['unread'] = {'rule': tie[0], 'leads': tie[1]}
            res['top'] = group[:3]
            res['why'] = ('the rule row names the game function and field / role / shader of a %s lead of q gamediff; ' % tie[1][0].get('cls', 'UNREAD') if tie else '') + \
                '%d agreeing qualifying candidate(s)%s; best c %.2f, %d specific terms' % (len(group), ', STRONG' if strong else '', best['c'], best['m'])
            return res
        res['verdict'] = 'PARTIAL'
        res['top'] = qual[:3]
        res['why'] = ('qualifying causes in different areas score alike (c within %.0f %%), or a "not a bug" note and a cause share a function: %s'
                      % ((1 - CLASH) * 100, ' vs '.join(s['where'] for s in [best] + clash[:2]))
                      if clash else 'the best holds %d specific terms: LODGED needs >= %d' % (best['m'], LODGE_M) if best['m'] < LODGE_M
                      else 'not strong (c %.2f, solid c %.2f, %d specific terms, idf mass %.1f: needs c and solid c >= %.2f, m >= %d, mass >= %.0f) and no second '
                      'candidate whose passage names the same game function (%d agree on the note / row as a whole)'
                      % (best['c'], solid, best['m'], mass, STRONG_COV, STRONG_M, STRONG_MASS, len(group) - 1))
        return res
    res['weak'] = [s for s in scored if s['m'] >= 2][:5]
    if res['weak']:
        res['verdict'] = 'PARTIAL'
        res['why'] = 'candidates overlap on >= 2 specific terms but none is a [C] cause that covers the symptom (c >= %.2f, m >= %d)' % (MIN_COV, need)
    else:
        res['why'] = 'no claim row, note answer or system section scores (no candidate with 2 specific terms)'
    return res


def area_from_route(route_text, spec):
    """the route section's unit lines naming >= 3 specific terms -> [line]"""
    out = []
    for ln in str(route_text).splitlines():
        m = re.match(r'\s+(\d+)\s+score ([\d.]+)\s+words: ([^|]*?)\s{2,}pages: (.*?)\s{2,}', ln)
        if m:
            ws = {stem(w.strip()) for w in m.group(3).split(',')}
            if len(ws & set(spec)) >= 3:
                out.append(ln.strip())
    return out


# ---- the run ----------------------------------------------------------------------------------------------------------------------------------

def slug_of(s):
    return re.sub(r'[^A-Za-z0-9_-]+', '_', ' '.join(s.split()[:6])).strip('_')[:40] or 'symptom'


def start_pack(symptom, out):
    os.makedirs(os.path.dirname(out), exist_ok=True)
    flags = getattr(subprocess, 'CREATE_NO_WINDOW', 0) | getattr(subprocess, 'DETACHED_PROCESS', 0) | getattr(subprocess, 'CREATE_NEW_PROCESS_GROUP', 0)
    subprocess.Popen([sys.executable, '-I', os.path.join(HERE, 'q.py'), 'brief', symptom, '--out', out], cwd=ROOT, stdin=subprocess.DEVNULL,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=flags)


def run(symptom, budget=BUDGET, pack=True, out=None):
    import qbrief
    import qclaimview
    t0 = time.time()
    deadline = t0 + budget
    skipped = []
    L, _unc = qbrief.extract(symptom)
    P = qbrief.plan(L)
    named = [t for t in L['addr'] if t.startswith('sub_')]
    site_targets = list(dict.fromkeys(['unit:' + u for u in L['unit']] + named))[:6]
    if L['route']:                                       # q brief no longer plans these two (BRIEFLEAN); the answer verb still reads them
        P.append(('route', qbrief.qcall('route', '--words', ' '.join(L['route']))))
    if site_targets:
        P.append(('site', qbrief.qcall('ours', 'for', *site_targets, '--per-unit', 12)))
    want = [(t, a) for t, a in P if t in ('settled', 'route', 'claims', 'site')]
    ex = ThreadPoolExecutor(max_workers=4)
    futs = {t: ex.submit(qbrief.run_one, qbrief.real_runner, a, 15, deadline) for t, a in want}
    rows = qclaimview.all_rows()
    dropped = {}
    notes = note_cands(dropped=dropped)
    T = terms_of(symptom)
    sections = section_cands(T) if T else []
    if sections is None:
        skipped.append('sections (the library index could not be opened)')
    res = analyse(symptom, rows, notes, sections, leads=G.load_leads())
    res['dropped'] = dropped
    got = {}
    for t, f in futs.items():
        try:
            rc, txt = f.result(timeout=max(deadline - time.time(), 0.5))
        except Exception:
            rc, txt = 124, 'not finished in the budget'
        if rc == 124:
            skipped.append('%s (%s)' % (t, txt.strip()[:60]))
        got[t] = txt if rc == 0 else ''
    ex.shutdown(wait=False, cancel_futures=True)
    res['symptom'] = symptom
    res['skipped'] = skipped
    res['area'] = area_from_route(got.get('route', ''), res.get('specific', []))
    res['route'] = got.get('route', '')
    res['settled'] = got.get('settled', '')
    res['claims'] = got.get('claims', '')
    res['site'] = got.get('site', '')
    if res['verdict'] == 'NOT LODGED' and res['area']:
        res['verdict'] = 'PARTIAL'
        res['why'] = 'no [C] cause scores, but a routed unit names >= 3 specific terms of the symptom'
    res['pack'] = None
    if res['verdict'] not in ('LODGED', 'NOT A BUG') and pack:
        res['pack'] = out or os.path.join(ROOT, 'out', 'briefs', 'answer_' + slug_of(symptom) + '.md')
        try:
            start_pack(symptom, res['pack'])
        except OSError as e:
            skipped.append('pack (%s)' % e)
            res['pack'] = None
    if res['verdict'] == 'LODGED':               # our sites: `q ours for` of the winners' game functions, inside what is left of the budget
        addrs = list(dict.fromkeys(a for s in res['top'] for a in sorted(s['fk'])))[:6]
        left = deadline - time.time()
        res['ours_for'] = ''
        if addrs and left > 2:                   # cached on the stores `ours for` reads (qanswer_game.ours_for_cached): the cold run is 8 s and more, the warm one is a read
            rc, txt, _hit = G.ours_for_cached(addrs, lambda: qbrief.real_runner(qbrief.qcall('ours', 'for', *addrs, '--per-unit', 6), min(left, 8)))
            res['ours_for'] = txt if rc == 0 else ''
            if rc == 124:
                skipped.append('ours for (time)')
    res['seconds'] = round(time.time() - t0, 1)
    return res


def render(res, budget):
    o = []
    head = {'LODGED': 'LODGED' + (' (%s)' % res['basis'] if res.get('basis') else ''), 'NOT A BUG': 'lodged: NOT A BUG (note)'}.get(res['verdict'], res['verdict'])
    o.append('q answer: %s   (%.1f s of %.0f s; %s)' % (head, res['seconds'], budget, res['why']))
    o.append('symptom terms: %s%s' % (' '.join(res['terms']) or '(none)', '   [specific: %s]' % ' '.join(res.get('specific', [])) if res.get('specific') else ''))
    s = res['sources']
    o.append('read: %d [C]+L claim rows, %d settle notes with a [C] answer, %s system / format sections%s' % (
        s['claims'], s['notes'], 'no' if s['sections'] < 0 else s['sections'], ('; SKIPPED: ' + '; '.join(res['skipped'])) if res['skipped'] else ''))
    if res.get('dropped'):
        o.append('notes dropped as superseded: ' + ', '.join('%s (%s)' % kv for kv in sorted(res['dropped'].items())[:8]))
    if res['verdict'] in ('LODGED', 'NOT A BUG'):
        o.append('')
        for i, c in enumerate(res['top'], 1):
            o.append('%d. [%s] %s   c %.2f, %d specific terms (%s)' % (i, c['kind'], c['where'], c['c'], c['m'], ' '.join(c['M'])))
            o.append('     ' + ('NOT A BUG, the note says: ' if c.get('nobug') else 'ACT ON: ') + c['line'])
            fns = sorted(c['fk'])
            files = sorted(k for k in c['keys'] if not k.startswith('sub_') and re.search(r'\.(h|cpp|hpp|py|toml)$', k))
            if fns:
                o.append('     game functions: ' + ' '.join(fns[:8]))
            if files:
                o.append('     our files named: ' + ' '.join(files[:8]))
        for l in (res.get('unread') or {}).get('leads', [])[:3]:
            o.append('%s (q gamediff): %s' % (l.get('cls', 'UNREAD'), l['line'][len('Lead (not probed): '):]))
            f = G.our_file(l['ours'])
            if l.get('cls', 'UNREAD') == 'UNREAD':
                o.append('     our function %s%s never reads +%d of %s (read by the game in %s)' % (l['ours'], ' in ' + f if f else '', l['off'], l['root'], ' '.join(sorted(l['readers']))[:80]))
            else:
                o.append('     ours: %s%s differs from the game on %s %s' % (l['ours'], ' in ' + f if f else '', l['head'], '(game %s, ours %s)' % (l['gv'][:60], l['ov'][:60])))
        if res.get('ours_for'):
            o.append('our sites (q ours for the functions):')
            o.extend('  ' + ln for ln in res['ours_for'].splitlines()[:14])
        for c in res.get('near', []):
            o.append('also scores (another area, weaker): [%s] %s  c %.2f: %s' % (c['kind'], c['where'], c['c'], c['line'][:140]))
        o.append('')
        if res['verdict'] == 'NOT A BUG':
            o.append('A settled note says the code is right (the premise does not hold): read it. This is NOT a cause: nothing to fix by it.')
        else:
            # S112 ANSWERPREC: LODGED was right 2 of 8 on the frozen held set (all 6 wrong ones were word matches, e.g. CUTGREY for the
            # crowd flicker CUTCROWD settled); a verdict that tells a probe to skip the work at 25 % precision misleads, so it never says so
            o.append('A STRONG LEAD, not a settled cause: confirm the note above covers THIS symptom (same object, same game functions) '
                     'before building on it. (S112: LODGED was right 2 of 8 on held-out bugs.)')
    else:
        if res['top']:
            o.append('')
            o.append('best [C] candidates (not enough to call it lodged):')
            for c in res['top']:
                o.append('  [%s] %s  c %.2f, m %d: %s' % (c['kind'], c['where'], c['c'], c['m'], c['line'][:200]))
        if res['weak']:
            o.append('')
            o.append('overlapping, not a [C] cause:')
            for c in res['weak']:
                o.append('  [%s] %s  c %.2f, m %d (%s): %s' % (c['kind'], c['where'], c['c'], c['m'], ' '.join(c['M']), c['line'][:160]))
        if res['area']:
            o.append('')
            o.append('area (route: units naming >= 3 specific terms):')
            o.extend('  ' + a[:200] for a in res['area'][:4])
        elif res['verdict'] == 'PARTIAL' and res.get('route'):
            o.append('')
            o.append('area (route, top lines):')
            o.extend('  ' + ln[:200] for ln in res['route'].splitlines()[3:9])
        for k in ('settled', 'claims', 'site'):
            if res.get(k, '').strip():
                o.append('')
                o.append('%s (q brief section):' % k)
                o.extend('  ' + ln[:200] for ln in res[k].splitlines()[:6])
        o.append('')
        if res['verdict'] == 'PARTIAL':
            o.append('Send a probe with this pack.')
        else:
            o.append('Not lodged: send a probe.')
        if res['pack']:
            o.append('pack: %s   (written in the background by q brief; ready in about a minute, then name it in the probe brief)' % res['pack'])
    return '\n'.join(o) + '\n'


def main(argv):
    ap = argparse.ArgumentParser(prog='q answer', description='a symptom -> the lodged [C] cause in seconds, or PARTIAL / NOT LODGED + the pack')
    ap.add_argument('symptom', help='the symptom text (or a file holding it)')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--budget', type=float, default=BUDGET, help='wall seconds for the reads (default %d)' % BUDGET)
    ap.add_argument('--no-pack', action='store_true', help='do not start the background q brief pack')
    ap.add_argument('--out', help='pack file (default out\\briefs\\answer_<slug>.md)')
    a = ap.parse_args(argv)
    text = a.symptom
    if os.path.isfile(text):
        with open(text, encoding='utf-8', errors='replace') as f:
            text = f.read()
    if not text.strip():
        raise AnswerError('empty symptom')
    res = run(text.strip(), a.budget, not a.no_pack, a.out)
    if a.json:
        keep = {k: v for k, v in res.items() if k not in ('cands',)}
        for k in ('top', 'weak'):
            keep[k] = [{x: (sorted(y) if isinstance(y, set) else y) for x, y in c.items() if x != 'text'} for c in res[k]]
        print(json.dumps(keep, indent=1))
    else:
        sys.stdout.write(render(res, a.budget))
    return 0 if res['verdict'] == 'LODGED' else 1
