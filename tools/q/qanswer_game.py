r"""qanswer_game (S111 QANSWER2): the three judgements `q answer` (tools\q\qanswer.py) makes beside the score rule. Library only.

FUNCTIONS (review F3).  Two candidates AGREE only on a game FUNCTION: a `sub_82xxxxxx` / `0x82-0x83xxxxxx` the index lists as a function start (the `funcs` table of
  qnames.INDEX_DB, the table `q fn` answers from). Never on one of our files, a note name, or a data global (0x836F2D88, 0x8376AAF0: every row that names the
  same global is "agreeing"). `fkeys()` keeps the function keys of a candidate; the printed "game functions" are the same list.

NOT-A-CAUSE NOTES (review F5).  A note answer whose opening says the code is right is a NOT-A-BUG candidate, never a cause (qanswer.note_cands marks `nobug`):
  NOBUG_RE on the first NOBUG_CHARS of the answer: "no bug", "not a bug", "no departure of ours", "nothing of ours / in our code is wrong", "the code did the right
  thing", "did the right thing", "the (brief's) premise is wrong / false / refuted / does not hold", "our rule is the game's rule", "no fix lands", "nothing landed".
  A note SUPERSEDED by a later one is dropped for the later (`superseded()`): the note's own text (the first 260 lines read) either
    - starts (its first 3 lines) with the word WITHDRAWN (CROWDHYST: "WITHDRAWN 2026-11-24: see docs\systems\crowd.md Q8"): the note itself is dropped, or
    - has `corrects | supersedes | overturns | retracts | voids` followed within 90 characters by the STEM (an upper-case file name) of another research note
      (DESKROAD: "The desk asymmetry of CAALOGO_ALL is wrong" / "CAAPOSTS2 ... corrects CAAPOSTPAINT / CAAPOSTGRAD's ..."): the NAMED notes are dropped, or
    - has `<STEM>[']s ... is / are wrong` (STEM another note's stem, same line, within 70 characters): the named note is dropped.
  A held-out note (qholdout) is not read, so what it corrects is not dropped.

GAME RULE + UNREAD (the glare star case).  A "ours does not follow the game" symptom (it names the game: original / retail / game / console / xbox) is answered when
  (1) the agreeing [C] candidates name a game function F and a struct offset (`+200`, `S+200`) of the rule, and
  (2) out\harness\gamediff_leads.txt (`q gamediff`, class UNREAD, tools\q\qfieldjoin.py) holds a lead whose game side holds F (the pair's game function or a function
      "read by" it) and whose field offset is the rule's: our replacement never reads that field. That pair IS the cause. The verdict line says
      `LODGED (game rule + UNREAD)` and prints the rule row, the lead, our function and file (out\harness\gamediff.tsv). An UNREAD lead on another game function, or on
      an offset the rule does not name, never lodges. The leads are read as they stand (nothing is run); no table = no tie-in.

OTHER CLASSES (S111 ANSWERWORDS).  The same tie-in joins the DIFFERS (shader constant / formula), FORMAT (render target role) and shader (REG-*, SAMPLER, FETCH-COUNT, INTERP,
  KILL) leads: load_leads() parses every `Lead (not probed):` line but MISSING (qanswer_ties.parse), tie_in() asks qanswer_ties.tie after the UNREAD join, and the wider
  search asks lead_named() (the lead's key in the best's own text). The exact join per class is in the docstring of tools\q\qanswer_ties.py.

THE `ours for` CACHE: out\harness\index\qanswer_oursfor.s1.json (the text of `q ours for` per function list), keyed on this code (qcodestamp) and the stat of the
  stores `ours for` reads (the pairs, ours and ours_read databases, its own reads cache).
"""
import json
import os
import re
import sys

import qcodestamp
import qanswer_ties as T

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
NOBUG_CHARS = 700
NOBUG_RE = re.compile(r"\b(?:no bug|not a bug|no departure of ours|nothing (?:of ours|in our code|of our code) is wrong|(?:the )?code did the right thing|did the right thing|"
                      r"(?:the )?(?:brief's |report's )?premise (?:is (?:wrong|false|refuted)|does not hold|is not true)|our rule is the game's rule|"
                      r"no fix lands|nothing landed|nothing to fix|is not a (?:bug|fault) of ours)\b", re.I)
SUP_VERBS = re.compile(r"\b(?:corrects?|supersedes?|overturns?|retracts?|voids?)\b")
SUP_WRONG = re.compile(r"\b([A-Z][A-Z0-9_]{3,})(?:'s)?\b[^.\n]{0,70}\b(?:is|are) wrong\b")
STEM_RE = re.compile(r"\b[A-Z][A-Z0-9_]{3,}\b")
GAME_RE = re.compile(r"\b(?:original|retail|console|xbox|game)\b", re.I)
OFF_RE = re.compile(r"\+\s?(0x[0-9A-Fa-f]+|\d+)\b")
UNREAD_RE = re.compile(r'^Lead \(not probed\): UNREAD (\S+) vs (\S+)( \(.*?\))? \[(.*?)\]: g:([0-9A-Fa-f]{8})\+(\d+) is read by the game \((.*?)\), never by \S+ or its callees \((.*?); q gamediff\)\.$')
_FUNCS = {}


# ---- game functions -------------------------------------------------------------------------------------------------------------------------

def funcs():
    """-> set of function start addresses (ints) of the index, or None when the index cannot be opened (nothing then agrees: Rule 4)"""
    if 'f' not in _FUNCS:
        try:
            import qnames
            ix = qnames.ro(qnames.INDEX_DB)
            _FUNCS['f'] = {r[0] for r in ix.execute('SELECT addr FROM funcs')}
        except Exception:                      # noqa: BLE001  (no index: no function resolves)
            _FUNCS['f'] = None
    return _FUNCS['f']


def fkeys(keys, fset):
    """the `sub_XXXXXXXX` keys that are function starts (fset = funcs(); None / empty = none)"""
    if not fset:
        return set()
    out = set()
    for k in keys:
        if k.startswith('sub_'):
            try:
                if int(k[4:], 16) in fset:
                    out.add('sub_%08X' % int(k[4:], 16))
            except ValueError:
                pass
    return out


# ---- not-a-cause and superseded notes ---------------------------------------------------------------------------------------------------------

def is_nobug(answer):
    return NOBUG_RE.search(str(answer)[:NOBUG_CHARS]) is not None


def withdrawn(lines):
    return any(re.search(r'\bWITHDRAWN\b', ln) for ln in lines[:3])


def corrected_stems(text, own, known):
    """the stems (of `known`) this note's text corrects / supersedes / calls wrong"""
    out = set()
    for m in SUP_VERBS.finditer(text):
        win = re.split(r'[.!?;]\s|\n', text[m.end():m.end() + 90])[0]          # the same sentence: "this note supersedes it. ... [C, TRONSYNC]" does not correct TRONSYNC
        out |= {s for s in STEM_RE.findall(win) if s in known}
    for m in SUP_WRONG.finditer(text):
        if m.group(1) in known:
            out.add(m.group(1))
    out.discard(own)
    return out


def superseded(reads, known):
    """reads: {stem: (text, lines)} of the notes read (held-out ones absent) -> {stem: why} of the notes to drop"""
    drop = {}
    for st, (txt, lines) in reads.items():
        if withdrawn(lines):
            drop[st] = 'WITHDRAWN'
    for st, (txt, lines) in reads.items():
        if st in drop:
            continue                           # a withdrawn note corrects nothing
        for t in corrected_stems(txt, st, known):
            drop.setdefault(t, 'corrected by ' + st)
    return drop


# ---- the gamediff tie-in ----------------------------------------------------------------------------------------------------------------------

def leads_path():
    import qbrief_gamediff
    return qbrief_gamediff.leads_path()


def load_leads(path=None):
    """-> [dict] one per UNREAD lead line (ours, game, gname, page, root, off, readers: set of sub_X, line); [] when the table is missing"""
    out = []
    if path is None:
        # S111 2026-11-29: the leads are refreshed here, not left to whoever ran `q gamediff` last (a fresh checkout had no table, so no tie-in).
        # q gamediff is cached on the code stamp and the stores it reads: about 1 s warm, about 30 s after a change.
        import subprocess
        try:
            subprocess.run([sys.executable, '-I', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'q.py'), 'gamediff', '--where', '^$'],
                           capture_output=True, text=True, timeout=90)
        except Exception:
            pass                                     # a failed refresh reads whatever table is there (or none: no tie-in)
    try:
        with open(path or leads_path(), encoding='utf-8') as f:
            lines = [ln.rstrip('\n') for ln in f if ln.startswith('Lead (not probed): ') and not ln.startswith('Lead (not probed): MISSING ')]
    except OSError:
        return out
    for ln in lines:
        m = UNREAD_RE.match(ln)
        if not m:
            d = T.parse(ln)                              # ANSWERWORDS: DIFFERS / FORMAT / shader leads (qanswer_ties)
            if d:
                out.append(d)
            continue
        if m:
            out.append({'cls': 'UNREAD', 'ours': m.group(1), 'game': m.group(2), 'gname': (m.group(3) or '').strip(' ()'), 'page': m.group(4), 'root': m.group(5), 'off': int(m.group(6)),
                        'readers': {'sub_' + a.upper() for a in re.findall(r'sub_([0-9A-Fa-f]{8})', m.group(7))}, 'line': ln})
    return out


def offsets_of(text):
    out = set()
    for m in OFF_RE.finditer(text):
        v = m.group(1)
        out.add(int(v, 16) if v.lower().startswith('0x') else int(v))
    return out


def tie_in(group, leads, symptom):
    """-> (rule candidate, [lead dicts]) when a [C] candidate of `group` names the game function and the offset of an UNREAD lead of a "ours is not like the game" symptom"""
    if not leads or not GAME_RE.search(symptom):
        return None
    for c in group:
        fk, offs = c.get('fk') or set(), offsets_of(c['text'])
        if not fk or not offs:
            continue
        hit = [l for l in leads if l.get('cls') == 'UNREAD' and (({'sub_' + l['game'][4:].upper()} if l['game'].lower().startswith('sub_') else set()) | l['readers']) & fk and l['off'] in offs]
        if hit:
            return c, hit
    return T.tie(group, leads)                           # ANSWERWORDS: the other classes (the joins are in qanswer_ties' docstring)


def lead_named(l, text):
    """the wider search's own-text test: the lead's key (UNREAD: its offset; the other classes: the item and its field / role / register) is in `text`"""
    return l['off'] in offsets_of(text) if l.get('cls') == 'UNREAD' else T.named(l, text)


def our_file(ours):
    """the file of ours of a function, from out\\harness\\gamediff.tsv (next to the leads)"""
    try:
        p = os.path.join(os.path.dirname(leads_path()), 'gamediff.tsv')
        with open(p, encoding='utf-8') as f:
            hdr = f.readline().rstrip('\n').split('\t')
            io, ifl = hdr.index('ours'), hdr.index('file')
            for ln in f:
                c = ln.rstrip('\n').split('\t')
                if len(c) > max(io, ifl) and c[io] == ours:
                    return c[ifl]
    except (OSError, ValueError):
        pass
    return ''


# ---- the `ours for` cache ---------------------------------------------------------------------------------------------------------------------

def _stores():
    d = os.path.join(ROOT, 'out', 'harness', 'index')
    return [os.path.join(d, n) for n in ('pairs.s3.db', 'ours.s1.db', 'ours_read.s1.db', 'oursfor_reads.json')]


def _key():
    h = [qcodestamp.stamp('qanswer.py', 'qanswer_game.py', 'qoursfor.py')]
    for p in _stores():
        try:
            st = os.stat(p)
            h.append('%d:%d' % (st.st_size, st.st_mtime_ns))
        except OSError:
            h.append('-')
    return '|'.join(h)


def _cache_path():
    return os.path.join(ROOT, 'out', 'harness', 'index', 'qanswer_oursfor.s1.json')


def ours_for_cached(addrs, run_one):
    """-> (text, cached?): the text of `q ours for ADDRS`; run_one() -> (rc, text) is called on a miss and its text stored when rc == 0"""
    k = ' '.join(addrs)
    try:
        with open(_cache_path(), encoding='utf-8') as f:
            d = json.load(f)
    except (OSError, ValueError):
        d = {}
    if d.get('key') == _key() and k in d.get('texts', {}):
        return 0, d['texts'][k], True
    rc, txt = run_one()
    if rc == 0:
        texts = d.get('texts', {}) if d.get('key') == _key() else {}
        texts[k] = txt
        os.makedirs(os.path.dirname(_cache_path()), exist_ok=True)
        tmp = _cache_path() + '.tmp'
        with open(tmp, 'w', encoding='utf-8') as f:
            json.dump({'key': _key(), 'texts': texts}, f)
        os.replace(tmp, _cache_path())
    return rc, txt, False
