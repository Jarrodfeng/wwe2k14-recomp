r"""q brief (S111 QBRIEF, lean since BRIEFLEAN): a bug report / brief draft -> ONE pre-run pack of tool output, in seconds.

    py tools/q/q.py brief TEXT_OR_FILE [--out FILE] [--budget N] [--section-cap N] [--plan]

Reads the text (or the file), extracts the DIRECT leads mechanically and runs the one-call tool for each, in parallel (4 threads), into one markdown
pack (default out\briefs\<slug>_<hash of the full text>.md; --plan = print the calls, run nothing). Only leads the text names are run: nothing is
guessed from loose words (the route / chain / pre-read / gamediff / follow-up / look / field / ours-text rounds were removed: 190 s on a real question,
a ~1% share of what the probes looked up; an agent calls any of those verbs itself).

  lead                                   call
  a quoted `q VERB ARGS` (read-only verb) run as given (a dangling option / trailing prose is cut)   [S111 QBRIEF2]
  sub_X / unit N / 0x8xxxxxxx            qsettled (the live [C] claims on them) and `claims` (every lodged claim on the function / address leads)
  sub_X (every named function)           q decomp sub_X                (capped: MAX_DECOMP)
  vtable 0x8xxxxxxx / vt:ADDR            q vtable --dump ADDR 32
  text 1319 / text ids 1327 / 1311       q text ID [ID ...]            (4-5 digit ids next to the word "text")
  message id 5xxxx                       q msgbox --where "ID|ID"      (one call for all ids: the catalogue is read once)
  *.log path                             py -I tools\bench\run_read.py PATH
  *.zip path                             py -I tools\report\intake.py PATH   (then intake.md is read)
  a screen the text names                q screens --input NAME  and  q screens --mouse --screen NAME   [S111 BRIEFSCREEN]
  plain words of the text                q fact W1 W2 ..   (the symptom's own words, rank 0) and q fact WORD for the 3 most frequent system words
  a wrong-look word (RE_LOOK)            q fact --kind diff --limit 6 W1 W2 ..   (the q gamediff rows where our draw departs from the game's)   [S112 SHAPE-LOOK]
  a wrong-size word (RE_SIZE)            q fact --kind create --limit 6 W1 W2 ..   (q createscale's rows: the create step's scale against ours)   [S112 SHAPE-CREATE]
  a draw-order word (RE_ORDER)           q draworder --flag DIFF UNSETTLED --words W1 W2 ..   (the game's colour-pass order against ours, the families the words name)   [S112 SHAPE-TIMING]
  a timing word (RE_TIMING)              q clocks --no-rebuild --limit 6 W1 W2 ..  and  q fact --kind seam --limit 4 W1 W2 ..   (which period our record takes a value from; the game's)   [S112 SHAPE-TIMING]

Size: each section shows at most --section-cap lines (default 64) and the whole pack at most --budget lines (default 800); lines go by rank
(quoted commands, claims and the symptom fact first, then screens / decomps, then the facts); a capped section ends with
`... cut N of M lines (...); the rest: <the exact call>`; a section the budget never reached is listed with its call.

Every section is headed with the exact call. The first line lists the leads found and the ones it could not classify.
Each call has its own time cap (--call-timeout, default 30 s; the whole process tree is killed): a call over it is listed as skipped with its exact
command. The pack file is written after EVERY finished call. The pack has its own time too: it ends MARGIN s before q's own watchdog
(WWE_Q_TIMEOUT, default 120 s): a call running then is cut, a call not started is listed with its command.
"""
import argparse
import hashlib
import os
import re
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qbrief_leads as QL  # noqa: E402
import qbrief_where as QW  # noqa: E402  (S112 levers 1 + 3: where to look, the top functions' q branches rows)
import qtimeout  # noqa: E402
ROOT = os.path.dirname(os.path.dirname(HERE))


class BriefError(Exception):
    pass


RE_SUB = re.compile(r'\bsub_[0-9A-Fa-f]{8}\b')
RE_ADDR = re.compile(r'(?<![\w+@:])0x8[0-9A-Fa-f]{7}\b(?!\s*[+@])')
RE_MSG = re.compile(r'(?<![\w.+@:#-])(5\d{4})(?![\w.])')
RE_PATH = re.compile(r'(?:[A-Za-z]:)?(?:[\w.~-]+[\\/])+[\w.~-]+|\b[\w-]+(?:\.[\w-]+)*\.(?:log|zip)\b')
WORDS = ('save', 'title', 'msgbox', 'message', 'userdata', 'mirror', 'dlc', 'arena', 'logo', 'cutscene', 'entrance', 'camera',
         'audio', 'music', 'input', 'controller', 'profile', 'caw', 'menu', 'crowd', 'ring', 'wrestler', 'replay', 'loading', 'texture', 'shader')
MAX_ADDR, MAX_FACT = 16, 3
MAX_DECOMP, MAX_CMD, MAX_VT, MAX_TEXT = 6, 8, 3, 12
BUDGET = 800                               # lines in the whole pack (--budget)
SECTION_CAP = 64                           # lines of one section (--section-cap); the cut names the call for the rest
CALL_TIMEOUT = 30                          # seconds, per call (--call-timeout)
MARGIN = 15                                # the pack ends this many seconds before q's watchdog (qtimeout.DEADLINE): the cut calls' kill and the last write
PACK_TIME = "it ends %d s before q's own WWE_Q_TIMEOUT; raise that for a longer brief" % MARGIN
RE_UNIT = re.compile(r'\bunits?((?:\s*(?:,|/|&|and|or)?\s*\d{3,6}\b)+)', re.I)   # "units 14270 16241 / 26252": unit ids the question names (S111 FASTSETTLE)
KINDS = ('unit', 'addr', 'cmd', 'decomp', 'vtable', 'text', 'msg', 'log', 'zip', 'fact', 'route', 'screen', 'drops', 'look', 'gates', 'size', 'order', 'timing')
# S112 (Jarrod: "Yes, add it"): a symptom that says something is not drawn gets our renderer's known drop sites (q drops) in the pack
RE_NOTDRAWN = re.compile(r"(?i)\b(?:not|isn'?t|aren'?t|never|no longer)\s+(?:drawn|visible|showing|shown|rendered|there|appear\w*)|"
                         r"\b(?:invisible|missing|disappear\w*|vanish\w*|floating|floats?|gone|hidden)\b|"
                         r"\b(?:solid|all|plain|just|pure)\s+black\b|\b(?:black|blank|empty)\s+(?:screens?|box(?:es)?|quads?|textures?|squares?)\b|"
                         r"\b(?:display|show|draw|render|turn|go|stay)\w*\s+(?:as\s+)?(?:(?:solid|completely|totally|fully|entirely|all|just|pure)\s+)?(?:black|blank)\b|"
                         r"\b(?:completely|totally|fully|entirely)\s+(?:black|blank)\b")   # S112 TRONTEST: a black / blank stand-in is a substitute site; STAGEBLACK: "show as completely black"
# S112 SHAPE-LOOK: a symptom that says something is drawn with the wrong look gets the look-difference rows (q fact kind diff = the q gamediff lead rows)
RE_LOOK = re.compile(r"(?i)\b(?:colou?rs?|colou?red|tint\w*|hue|light|lights|lighting|lit|unlit|dark\w*|bright\w*|dim|dimmer|glow\w*|glare|shiny|shine\w*|"
                     r"gloss\w*|wet|sweat\w*|dull|flat|washed|pale|saturat\w*|contrast|gr[ae]y|black|white|shade|shaded|shading|shadows?|textur\w*|"
                     r"blurr?y|pixel\w*|banding|rim|specular|reflect\w*|fog\w*)\b|"
                     r"\blook(?:s|ed|ing)?\s+(?:wrong|off|different|odd|weird)\b|\bwrong\s+(?:colou?r|look|texture)\b")
# S112 SHAPE-CREATE: a symptom that says something is drawn the wrong size / place / pose gets the create step's rows (q fact kind create = q createscale)
# (S112 review: no word a timing / speed symptom uses: not `offset` ("the audio is offset"), `huge` ("huge lag"), `tenth` ("a tenth of a second"),
# `x10` / `10x` ("10x slower"), `too short`; "floating" (a place word: "floating off his waist") but not "floating point")
RE_SIZE = re.compile(r"(?i)\b(?:size[sd]?|sizing|smaller|bigger|larger|tiny|scaled?|scaling|shrunk|shrinks?|shrinking|stretch(?:ed|es|ing)?|squash(?:ed|es|ing)?|"
                     r"misplaced|misaligned|displaced|pose[sd]?|posing|hover(?:s|ing)?)\b|\bfloat(?:s|ing)\b(?!\s*-?\s*point)|"
                     r"\btoo\s+(?:small|big|large|tall|wide|thin|fat)\b|\bwrong\s+(?:place|position|spot|size|scale|pose|height)s?\b|\bout\s+of\s+place\b")   # CUTFLASHPOS: "wrong positions"
# S112 SHAPE-ONLYIN: a symptom tied to one match type / rule / arena / mode gets the game's branches on the match settings (q gates) in the pack
# (S112 review: at least one word before the noun, so "in the match" / "in the arena" / "during the in-match ..." stay quiet; no bare `rumble`
# (the controller's) or `cell`; no `attire`: G does not hold it, see the note's MARGIN 2)
RE_ONLYIN = re.compile(r"(?i)\bonly\s+(?:in|on|when|for|during|with)\b|\b(?:in|during)\s+(?:an?|the|this)\s+(?:[\w']+\s+){1,4}(?:match(?:es)?|mode|arena)\b|"
                       r"\barena\s+\d+\b|\b(?:cage|hell in a cell|hiac|tlc|30 years|universe|story mode|create[- ]an?[- ]\w+)\b")
# S112 SHAPE-TIMING (a) ORDER: a symptom that says one thing is drawn over / behind / through another gets the game's draw order against ours (q draworder --words)
RE_ORDER = re.compile(r"(?i)\b(?:draws?|drawn|drawing|shows?|showing|shown|appears?|renders?|rendered)\s+(?:over|on\s+top\s+of|in\s+front\s+of|behind|through|under(?:neath)?)\b|"
                      r"\b(?:on\s+top\s+of|in\s+front\s+of|see[- ]through|wrong\s+order|draw\s+order|order\s+of|blends?\s+over|covered\s+by|hidden\s+(?:by|behind))\b|"
                      r"\bbehind\s+(?:the|a|an|his|her|their|it|him)\b")
# S112 SHAPE-TIMING (b) CLOCK: a symptom that says something flickers / is a frame late / stale gets the period our record takes each value from (q clocks) and the game's (seams)
RE_TIMING = re.compile(r"(?i)\b(?:flicker\w*|stutter\w*|judder\w*|strob\w*|lag|lags|lagg\w*|stale|delay(?:s|ed)?|desync\w*|out\s+of\s+sync|(?:one|single)\s+(?:[\w-]+,?\s+){0,3}frames?|"
                       r"(?:at|on)\s+(?:every|each)\s+(?:camera\s+)?cut|an?\s+frame\s+(?:late|early|behind|ahead|off|old)|frames?\s+(?:late|early|behind|ahead|old)|"
                       r"(?:late|ahead|behind)\s+by\s+(?:one|a|an|\d+))\b")


def only_in(text):
    """S112 SHAPE-ONLYIN: an only-in phrase, or a match type family name the gate store's own words parse from docs\\systems\\match_types.md"""
    if RE_ONLYIN.search(text):
        return True
    try:
        import qgates
        fam, _rows = qgates.vocabulary()
    except Exception:   # noqa: BLE001 - no words page: the phrase rule alone
        return False
    low = text.lower()   # a one-word family name ("tables", "ladder", "singles") is an ordinary word: it counts only before "match"
    return any(re.search(r'\b%s\b' % re.escape(n) if ' ' in n else r'\b%s\s+match' % re.escape(n), low) for n, _ids in fam)


RE_INPUT = re.compile(r'\b(?:mouse|hover\w*|click\w*|touch\w*|tap|taps|tapped|input|pointer|cursor)\b', re.I)   # S111 BRIEFSCREEN: the input words
MAX_SCREEN, SCREEN_ALONE = 2, 6            # screens named at most / a screen word of this many letters needs no input word beside it
_SCREEN_WORDS = []


def screen_names():
    """S111 BRIEFSCREEN: the words a question uses for a screen `q screens` knows (read from qscreens_src, never listed here): a name's part after its
    `kind:` prefix (mode:threads -> threads, caw:HEAD -> head), a plain name whole; list:N / screen:N have no word. Never fails: no list = none."""
    if not _SCREEN_WORDS:
        try:
            import qscreens_src as S
            for s in S.real_screens():
                w = S.bare(s['name']).split(':', 1)[-1].strip().lower()
                if w and not w.isdigit() and w not in _SCREEN_WORDS:
                    _SCREEN_WORDS.append(w)
        except Exception:
            pass
        _SCREEN_WORDS.append('')                        # a marker: asked once, even when the list came out empty
    return [w for w in _SCREEN_WORDS if w]


def screen_leads(text):
    """the screen words the question names: a long one alone, a short or common one only with a mouse / hover / click / touch / tap / input word"""
    low = text.lower()
    has_input = bool(RE_INPUT.search(text))
    out = []
    for w in screen_names():
        if (len(w) >= SCREEN_ALONE or has_input) and re.search(r'(?<![\w])%s(?![\w])' % re.escape(w), low) and w not in out:
            out.append(w)
    return sorted(out, key=lambda w: -len(w))[:MAX_SCREEN]       # the longest words are the most specific ("moves" and "caw" are common words)


def tidy(p):
    return p.rstrip('.,;:)]\'"`')


def extract(text):
    """-> (leads: dict kind -> [str] in order of first appearance, unclassified: [str])"""
    L = {k: [] for k in KINDS}
    unc = []
    hits = {}

    def add(kind, v):
        hits[(kind, v)] = hits.get((kind, v), 0) + 1
        if v not in L[kind]:
            L[kind].append(v)
    refused = []
    for argv in QL.commands(text, refused):
        add('cmd', ' '.join(argv))
    for v in QL.vtables(text):
        add('vtable', v)
    for n in QL.text_ids(text):
        add('text', n)
    for m in RE_UNIT.finditer(text):
        for n in re.findall(r'\d{3,6}', m.group(1)):
            add('unit', n)
    for ln in text.splitlines():
        for clause in re.split(r'[,;]', ln):
            subs = [m.group(0).lower() for m in RE_SUB.finditer(clause)]
            for m in RE_ADDR.finditer(clause):
                subs.append(m.group(0).lower())
            for s in subs:
                add('addr', 'sub_' + s[4:].upper() if s.startswith('sub_') else s)
                if s.startswith('sub_'):
                    add('decomp', 'sub_' + s[4:].upper())
        for m in RE_MSG.finditer(ln):
            add('msg', m.group(1))
        for m in RE_PATH.finditer(ln):
            p = tidy(m.group(0))
            ext = p.lower().rsplit('.', 1)[-1] if '.' in os.path.basename(p) else ''
            if ext == 'zip':
                add('zip', p)
            elif ext == 'log':
                add('log', p)
            elif '\\' in p or '/' in p:
                if p not in unc:
                    unc.append(p)
    low = text.lower()
    counts = [(len(re.findall(r'\b%s' % w, low)), -i, w) for i, w in enumerate(WORDS)]
    for c, _, w in sorted(counts, reverse=True):
        if c and len(L['fact']) < MAX_FACT:
            L['fact'].append(w)
    for k, cap in (('addr', MAX_ADDR), ('decomp', MAX_DECOMP), ('cmd', MAX_CMD), ('vtable', MAX_VT), ('text', MAX_TEXT)):
        L[k] = top_by_mentions(L[k], cap, lambda v, k=k: hits.get((k, v), 0))
    import qroute                                       # S111 REFIND: the symptom's own plain words go to ONE `q fact`
    L['route'] = qroute.words(text)
    L['screen'] = screen_leads(text)                    # S111 BRIEFSCREEN: a screen `q screens` knows -> its input classes and its mouse state
    L['drops'] = list(L['route']) if RE_NOTDRAWN.search(text) else []   # S112: a "not drawn" symptom -> the drop sites sharing its words
    L['look'] = list(L['route']) if RE_LOOK.search(text) else []        # S112 SHAPE-LOOK: a "wrong look" symptom -> the look-difference rows sharing its words
    L['gates'] = list(L['route']) if only_in(text) else []               # S112 SHAPE-ONLYIN: an "only in <match type / arena / mode>" symptom -> the settings gates sharing its words
    L['size'] = list(L['route']) if RE_SIZE.search(text) else []        # S112 SHAPE-CREATE: a "wrong size / place / pose" symptom -> the create-scale rows sharing its words
    L['order'] = list(L['route']) if RE_ORDER.search(text) else []      # S112 SHAPE-TIMING (a): a "drawn over / behind" symptom -> the draw-order pairs of the families its words name
    L['timing'] = list(L['route']) if RE_TIMING.search(text) else []    # S112 SHAPE-TIMING (b): a "flicker / a frame late / stale" symptom -> the clock sites and the seams sharing its words
    unc.extend(r for r in refused if r not in unc)      # a quoted command with a write / rebuild option: named, never run
    return L, unc


def top_by_mentions(items, cap, count):
    """the cap keeps the most-mentioned leads (a long document names dozens), shown in order of first appearance"""
    if len(items) <= cap:
        return items
    keep = sorted(range(len(items)), key=lambda i: (-count(items[i]), i))[:cap]
    return [items[i] for i in sorted(keep)]


def qcall(*a):
    return ['py', '-I', os.path.join('tools', 'q', 'q.py')] + [str(x) for x in a]


def plan(L):
    """-> [(title, argv)] in priority order"""
    P = []
    named = [t for t in L['addr'] if re.fullmatch(r'(?:sub_|0x)[0-9A-Fa-f]{8}', t)]
    if named or L['unit']:                               # the pack OPENS with the live [C] claims already on them
        P.append(('settled', ['py', '-I', os.path.join('tools', 'q', 'qsettled.py'), '--units'] + L['unit'] + ['--leads'] + list(dict.fromkeys(named))))  # direct only: no loose-word guess (BRIEFLEAN)
    for c in L['cmd']:                                   # a command the text quotes is run as given, first
        P.append(('q ' + c, qcall(*c.split())))
    for s in L['screen']:                                # S111 BRIEFSCREEN: the screen's input mixin / rect source, and what the mouse does there today
        P.append(('screens input ' + s, qcall('screens', '--input', s)))
        P.append(('screens mouse ' + s, qcall('screens', '--mouse', '--screen', s)))
    if L['route']:                                       # S111 REFIND: the symptom's words to q fact at rank 0
        P.append(('symptom fact', qcall('fact', *L['route'])))
    if L.get('drops'):                                   # S112: where OUR renderer refuses / drops what the game draws, ranked by the symptom's words (existing index: no rebuild in the pack)
        P.append(('drop sites', qcall('drops', '--any', '--no-rebuild', '--limit', 6, *L['drops'])))
    if L.get('look'):                                    # S112 SHAPE-LOOK: where OUR draw departs from the game's (q gamediff rows in the library), ranked by the symptom's words; a library query, gamediff is never run
        P.append(('look diffs', qcall('fact', '--kind', 'diff', '--limit', 6, *L['look'])))
    if L.get('gates'):                                   # S112 SHAPE-ONLYIN: the game's branches on the match settings G, ranked by the symptom's words (the store only; never built in the pack)
        P.append(('settings gates', qcall('gates', '--any', '--no-rebuild', '--limit', 6, *L['gates'])))
    if L.get('size'):                                    # S112 SHAPE-CREATE: the create step's scale per family against ours (the store q createscale --build wrote; a library query, never built here)
        P.append(('create scales', qcall('fact', '--kind', 'create', '--limit', 6, *L['size'])))
    if L.get('order'):                                   # S112 SHAPE-TIMING (a): the game's colour-pass order against ours for the families the words name (computed in ~0.2 s from the doc and our code: no store)
        P.append(('draw order', qcall('draworder', '--flag', 'DIFF', 'UNSETTLED', '--words', *L['order'])))
        if any(w.startswith(('cutscene', 'entrance', 'scene')) for w in L['order']):   # S112 CUTFRONT: the re-keyed order (entrances, cutscenes) is its own scene; the default one showed no DIFF
            P.append(('draw order entrance', qcall('draworder', '--scene', 'entrance', '--flag', 'DIFF', 'UNSETTLED', '--words', *L['order'])))
    if L.get('timing'):                                  # S112 SHAPE-TIMING (b): which period our record takes each value from (the clock-site store as it stands), then the game's side (the seam rows)
        P.append(('clock sites', qcall('clocks', '--no-rebuild', '--limit', 6, *L['timing'])))
        P.append(('clock seams', qcall('fact', '--kind', 'seam', '--limit', 4, *L['timing'])))
    if named:                                            # S111 CLAIMSINMAP: every lodged claim on the function / address leads, one capped block
        P.append(('claims', ['py', '-I', os.path.join('tools', 'q', 'qclaimview.py'), 'leads'] + list(dict.fromkeys(named))))
    for t in L['decomp']:
        P.append(('decomp ' + t, qcall('decomp', t)))
    for t in L['vtable']:
        P.append(('vtable ' + t, qcall('vtable', '--dump', t, 32)))
    if L['text']:
        P.append(('text', qcall('text', *L['text'])))
    if L['msg']:
        P.append(('msgbox', qcall('msgbox', '--where', '|'.join(L['msg']))))
    for p in L['log']:
        P.append(('run_read ' + p, ['py', '-I', os.path.join('tools', 'bench', 'run_read.py'), p]))
    for p in L['zip']:
        P.append(('intake ' + p, ['py', '-I', os.path.join('tools', 'report', 'intake.py'), p]))
    for w in L['fact']:
        P.append(('fact ' + w, qcall('fact', w)))
    seen, out = set(), []                                # the same call twice (a quoted one and a lead of ours) runs once
    for t, a in P:
        if tuple(a) not in seen:
            seen.add(tuple(a))
            out.append((t, a))
    return out


def kill_tree(p):
    """the call and every process it started (q look runs its parts as child processes; killing only the child leaves them holding the pipe)"""
    try:
        subprocess.run(['taskkill', '/F', '/T', '/PID', str(p.pid)], capture_output=True, timeout=20)
    except Exception:
        pass
    try:
        p.kill()
    except Exception:
        pass


def real_runner(argv, timeout=CALL_TIMEOUT):
    """-> (exit, text); exit 124 = the call's own time cap hit (its tree killed). argv[0] == 'py' is this interpreter; cwd = the repo root."""
    av = [sys.executable if argv[0] == 'py' else argv[0]] + argv[1:]
    try:
        p = subprocess.Popen(av, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, encoding='utf-8', errors='replace')
    except OSError as e:
        return 3, 'cannot start: %s' % e
    try:
        out, _ = p.communicate(timeout=timeout)
    except subprocess.TimeoutExpired:
        kill_tree(p)
        try:
            p.communicate(timeout=10)
        except Exception:
            pass
        return 124, 'TIMEOUT after %d s' % timeout
    if argv[1:3] == ['-I', os.path.join('tools', 'report', 'intake.py')] and p.returncode == 0:
        m = re.search(r'intake: (.+?) \(\d+ leads\)', out)
        if m and os.path.isfile(m.group(1)):
            with open(m.group(1), encoding='utf-8', errors='replace') as f:
                out += '\n' + f.read()
    return p.returncode, out


def slug_of(src, is_file, text=None):
    """the default pack name: the first words + a short hash of the FULL text, so two similar questions never share a file"""
    base = os.path.splitext(os.path.basename(src))[0] if is_file else ' '.join(src.split()[:6])
    s = re.sub(r'[^A-Za-z0-9_-]+', '_', base).strip('_')[:40] or 'brief'
    return '%s_%s' % (s, hashlib.md5((text if text is not None else src).encode('utf-8', 'replace')).hexdigest()[:6])


def run_one(runner, argv, call_timeout=CALL_TIMEOUT, deadline=None):
    """-> (rc, text), the answer as it came. Each call is capped at its own time and at the pack's (deadline: q's watchdog less MARGIN), so the
    pack is whole before the watchdog kills the calls (QBRIEF2 review: that kill, psutil's TerminateProcess(h, 15), was the exit 15 with no output)."""
    if deadline is not None:
        left = deadline - time.time()
        if left < 1:
            return 124, "not started: the pack's time was up (%s)" % PACK_TIME
        if left < call_timeout:
            rc, txt = runner(argv, left)
            if rc == 124:
                txt = txt.rstrip() + " (the pack's time: %s)" % PACK_TIME
            return rc, txt
    return runner(argv, call_timeout)


def render(L, unc, P, res, budget, section_cap=SECTION_CAP):
    """the pack text from the results so far (res: index -> (rc, text)); calls not finished are listed with their command"""
    shown = ', '.join('%s: %s' % (k, ' '.join(v)) for k, v in L.items() if v) or 'none'
    head = 'leads found: %s; not classified: %s; %d calls' % (shown, ' '.join(unc) if unc else 'none', len(P))
    pend = [i for i in range(len(P)) if i not in res]
    if pend:
        head += '; %d not finished yet (listed below with their command)' % len(pend)
    skipped = [i for i, r in res.items() if r[0] == 124]
    if skipped:
        head += '; %d skipped on a time cap, the call\'s or the pack\'s (exact commands below)' % len(skipped)
    head += '; at most %d lines a section, %d the pack' % (section_cap, budget)
    out = [head, '']
    out.extend(QW.where_lines(P, res, ours_first=QW.is_bug(L)))   # S112 levers 3 + 5: one ranked list; a bug report puts our sites first, a feature the game's
    cuts = allot(P, res, budget, section_cap)
    for i, (title, argv) in enumerate(P):
        call = ' '.join(argv)
        if i not in res:
            out.append('## `%s`   (not finished; run: %s)' % (call, call))
            out.append('')
            continue
        rc, txt = res[i]
        if rc == 124:
            out.append('## `%s`   (skipped: %s; run it alone: %s)' % (call, txt.strip(), call))
            out.append('')
            continue
        lines = txt.rstrip('\n').splitlines()
        cap = cuts[i]
        if cap is None:
            out.append('## %s   (budget spent, not shown; run: %s)' % (title, call))
            out.append('')
            continue
        out.append('## `%s`   (exit %d, %d lines)' % (call, rc, len(lines)))
        body = lines[:cap]
        if len(lines) > cap:
            body.append('... cut %d of %d lines (%s); the rest: %s' % (len(lines) - cap, len(lines), ('section cap %d' % section_cap) if cap == section_cap
                                                                       else 'pack budget %d' % budget, call))
        out.extend(body)
        out.append('')
    return '\n'.join(out) + '\n'


# what the budget is spent on first: the calls the text quoted and the claims, then the screens and decomps, then the facts.
# The pack still shows its sections in plan order; only who gets the lines is by rank.
RANKS = (('settled', 0), ('q ', 0), ('claims', 0), ('symptom fact', 0), ('ours chain ', 0), ('ours covers ', 1), ('branches ', 1), ('screens', 1), ('decomp ', 1), ('fact', 4))


def rank(title):
    return next((r for p, r in RANKS if title.startswith(p)), 2)


def allot(P, res, budget, section_cap):
    """-> {index: lines shown, None = the budget is spent} for every finished call; lines are given in rank order (rank(), then plan order),
    each section at most section_cap, the pack at most budget (a section costs its lines + its cut line + its head and blank line)"""
    left = max(budget - 3, 0)
    out = {}
    for i in sorted((i for i in res if res[i][0] != 124), key=lambda i: (rank(P[i][0]), i)):
        n = len(res[i][1].rstrip('\n').splitlines())
        if left <= 0:
            out[i] = None
            continue
        cap = min(n, section_cap, left)
        out[i] = cap
        left -= cap + (1 if n > cap else 0) + 3
    return out


def build(text, runner=None, budget=BUDGET, workers=4, progress=None, call_timeout=CALL_TIMEOUT, deadline=None, section_cap=SECTION_CAP):
    """-> (pack text, leads, unclassified, plan). `progress(pack_text)` is called after every finished call (the caller writes the file: a pack
    exists even when the run is cut from outside). runner(argv, timeout) -> (rc, text). Each call has its own time cap and the pack's: `deadline`
    (time.time() value), by default q's watchdog (qtimeout.DEADLINE, set by q.py, which runs this verb in its own process) less MARGIN."""
    runner = runner or real_runner
    if deadline is None and qtimeout.DEADLINE:
        deadline = qtimeout.DEADLINE - MARGIN
    L, unc = extract(text)
    P = plan(L)
    res = {}

    def show():
        return render(L, unc, P, res, budget, section_cap)
    if progress:
        progress(show())
    with ThreadPoolExecutor(max_workers=workers) as ex:
        futs = {ex.submit(run_one, runner, a, call_timeout, deadline): i for i, (_, a) in enumerate(P)}
        for f in as_completed(futs):
            res[futs[f]] = f.result()
            if progress:
                progress(show())
        # S112 lever 1: the [C tool] q branches rows of the top game functions the finished sections name (the text's own sub_X have their decomp)
        more = [('branches ' + fn, qcall('branches', fn)) for fn in QW.top_functions(P, res, skip=L['decomp'])]
        top = QW.top_ours(P, res) if QW.is_bug(L) else None   # a feature request follows the game's code: no chain of ours
        if top:   # S112 levers 5 + 6: our top site's decision chain (where each name in it is set, the bodies it calls) and the tests that name its file
            path, fn, sites = top
            more.insert(0, ('ours chain ' + fn, ['py', '-I', os.path.join('tools', 'q', 'qbrief_ourschain.py'), '--fn', fn]
                            + [x for s in sites for x in ('--site', s)]))
            more.insert(1, ('ours covers ' + path, qcall('ours', 'covers', path)))
        base = len(P)
        P.extend(more)
        if more and progress:
            progress(show())
        futs = {ex.submit(run_one, runner, a, call_timeout, deadline): base + k for k, (_, a) in enumerate(more)}
        for f in as_completed(futs):
            res[futs[f]] = f.result()
            if progress:
                progress(show())
    return show(), L, unc, P


def main(argv):
    ap = argparse.ArgumentParser(prog='q brief', description='bug report / brief draft -> one pack of pre-run tool output')
    ap.add_argument('source', help='the text, or a file holding it')
    ap.add_argument('--out', help='pack file (default out\\briefs\\<slug>_<hash>.md)')
    ap.add_argument('--budget', type=int, default=BUDGET, help='lines in the whole pack (default %d)' % BUDGET)
    ap.add_argument('--section-cap', type=int, default=SECTION_CAP, help='lines of one section; the cut names the call for the rest (default %d)' % SECTION_CAP)
    ap.add_argument('--plan', action='store_true', help='print the calls, run nothing')
    ap.add_argument('--call-timeout', type=int, default=CALL_TIMEOUT, help='seconds per call (default %d); a call over it is listed as skipped' % CALL_TIMEOUT)
    a = ap.parse_args(argv)
    is_file = os.path.isfile(a.source)
    if is_file:
        with open(a.source, encoding='utf-8', errors='replace') as f:
            text = f.read()
    else:
        text = a.source
    if not text.strip():
        raise BriefError('empty text')
    if a.plan:
        L, unc = extract(text)
        for t, av in plan(L):
            print(' '.join(av))
        print('not classified: ' + (' '.join(unc) if unc else 'none'))
        print('then: our top site\'s decision chain + `q ours covers` of its file, q branches of the top %d game functions the finished sections '
              'name, and the "where to look" list (S112 levers 1, 3, 5, 6)' % QW.TOP_FUNCS)
        return 0
    out = a.out or os.path.join(ROOT, 'out', 'briefs', slug_of(a.source, is_file, text) + '.md')
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)

    def write(pack_text):
        tmp = out + '.tmp'
        with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
            f.write(pack_text)
        os.replace(tmp, out)
    pack, L, unc, P = build(text, budget=a.budget, progress=write, call_timeout=a.call_timeout, section_cap=a.section_cap)
    write(pack)
    print('brief: %s (%d calls, %d lines); %s' % (out, len(P), pack.count('\n'), pack.splitlines()[0]))
    return 0
