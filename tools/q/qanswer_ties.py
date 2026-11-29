r"""qanswer_ties (S111 ANSWERWORDS): the gamediff tie-in of `q answer` for every class of lead `q gamediff` writes beyond UNREAD. Library only
(tools\q\qanswer_game.py loads the leads and calls tie() / named(); the UNREAD join stays there).

A "ours does not look like the game" symptom (it names the game: qanswer_game.GAME_RE) LODGES with basis `game rule + <CLASS>` when a [C] candidate of the
agreeing group (the same group UNREAD uses; the wider search only as qanswer.analyse says: the best names no game function AND the lead's key is in the best's own
text) NAMES THE SAME ITEM as a lead of that class AND the lead's own detail. The exact joins (a lead line is `Lead (not probed): OURS vs GAME [page, rank N]: HEAD
differs, game G, ours O (q gamediff).`, out\harness\gamediff_leads.txt):

  DIFFERS   HEAD `constant|formula|branch LABEL` (a shader constant lane, qexprdiff): the candidate's game FUNCTIONS (fk) hold GAME (a sub_X) AND the candidate's text
            names the field LABEL (`SkyDir.x` -> `SkyDir`, whole word, case-sensitive; only an identifier-like name: two capitals, a lower-then-capital, an underscore
            or a digit, so `Level` / `Mask` never join through prose).
  FORMAT    HEAD `FORMAT FIELD ROLE` (a render target, qtargetdiff): the candidate's text names the ROLE (`sweat_map`, also `sweat map`) AND (the candidate's functions
            hold GAME, or its text names the FIELD (`target_format` / `blend_space` / `precision`)). Only DIFFERS rows have a lead: a role that is SAME writes none.
  SHADER    HEAD `WHAT CLASS` with CLASS one of REG-UNREAD / REG-EXTRA / SAMPLER / FETCH-COUNT / INTERP / KILL ... (qshaderdiff; GAME is `-`, OURS is the shader's name):
            the candidate's text names the shader (OURS, whole, or without its `_fragment` / `_vertex` stage) AND the lead's detail: a REG-* register of the lead's
            game / ours text (`c11`); SAMPLER / FETCH-COUNT the fetch constant / slot number; INTERP a differing interpolant number; KILL the word kill / discard;
            any other class its own CLASS word.
A lead of another item, or of the same item with another field / register / role, never joins; a symptom that does not name the game never ties.
"""
import re

GEN_RE = re.compile(r'^Lead \(not probed\): (\S+) vs (\S+)(?: \((.*?)\))? \[(.*?), rank (\d+)\]: (.+?)\s+differs, game (.*?), ours (.*?)(?: \[x\d+\])? \(q gamediff\)\.$')
SHADER_CLASS = re.compile(r'\b(REG-[A-Z]+|SAMPLER|FETCH-COUNT|INTERP|KILL|[A-Z][A-Z-]{3,})\b')
STAGE_RE = re.compile(r'_(?:fragment|vertex)$')


def parse(ln):
    """one non-UNREAD, non-MISSING lead line -> dict (cls DIFFERS / FORMAT / SHADER; ours, game, gset, label, field, gv, ov, line) or None"""
    m = GEN_RE.match(ln)
    if not m:
        return None
    ours, game, _gname, page, rank, head, gv, ov = m.groups()
    d = {'ours': ours, 'game': game, 'page': page, 'head': head, 'gv': gv, 'ov': ov, 'line': ln, 'field': '', 'label': '',
         'gset': {'sub_' + game[4:].upper()} if game.lower().startswith('sub_') else set()}
    w = head.split()
    if w and w[0] == 'FORMAT' and len(w) >= 3:
        d.update(cls='FORMAT', field=w[1], label=w[2])
    elif game == '-' and SHADER_CLASS.search(head):
        if SHADER_CLASS.search(head).group(1) == 'REG-UNREAD':
            return None          # SHADERSHEETS review: every REG-UNREAD row was a read by a filler instruction that writes nothing: never a cause, never a tie
        d.update(cls='SHADER', label=SHADER_CLASS.search(head).group(1))
    elif w and w[0] in ('constant', 'formula', 'branch') and len(w) >= 2:
        d.update(cls='DIFFERS', label=w[-1])
    else:
        return None
    return d


def _ident(name):
    return len(name) >= 5 and re.search(r'[A-Z].*[A-Z]|[a-z][A-Z]|_|\d', name) is not None


def _base(label):
    return re.split(r'[.\[]', label)[0]


def _phrase(words):
    return re.compile(r'(?<![A-Za-z0-9])' + r'[ _-]'.join(re.escape(x) for x in words.split('_') if x) + r'(?![A-Za-z0-9])', re.I)


def _detail(d, text):
    cls, gv, ov = d['label'], d['gv'], d['ov']
    if cls.startswith('REG-'):
        regs = set(re.findall(r'\b[a-z]\d+\b', gv + ' ' + ov))
        return any(re.search(r'(?<![A-Za-z0-9])' + r + r'(?![A-Za-z0-9])', text, re.I) for r in regs)
    if cls in ('SAMPLER', 'FETCH-COUNT'):
        nums = set(re.findall(r'(?:constant|slot)\s+(\d+)', gv + ' ' + ov))
        return any(re.search(r'(?:fetch const(?:ant)?|slot|sampler|tex(?:ture)?)\s*#?' + n + r'(?!\d)', text, re.I) for n in nums)
    if cls == 'INTERP':
        a, b = [set(re.findall(r'\d+', x)) for x in (gv, ov)]
        return any(re.search(r'(?:interpolants?|varyings?|texcoords?|\bo|\boT)\s*' + n + r'(?!\d)', text, re.I) for n in (a ^ b))
    if cls == 'KILL':
        return re.search(r'\b(?:kill|texkill|discard)', text, re.I) is not None
    return cls in text


def named(d, text):
    """True when `text` names the lead's own key: the item AND its field / role / register (the join minus the game-function test)"""
    cls = d.get('cls')
    if cls == 'DIFFERS':
        b = _base(d['label'])
        return _ident(b) and re.search(r'(?<![A-Za-z0-9_])' + re.escape(b) + r'(?![A-Za-z0-9_])', text) is not None
    if cls == 'FORMAT':
        return _phrase(d['label']).search(text) is not None
    if cls == 'SHADER':
        names = {d['ours'], STAGE_RE.sub('', d['ours'])}
        return any(n and re.search(r'(?<![A-Za-z0-9_])' + re.escape(n) + r'(?![A-Za-z0-9])', text, re.I) for n in names) and _detail(d, text)
    return False


def tie(group, leads):
    """-> (candidate, [leads]) for the first candidate of `group` that joins a non-UNREAD lead (see the module docstring), else None"""
    for c in group:
        fk, text = c.get('fk') or set(), c['text']
        hit = []
        for d in leads:
            cls = d.get('cls')
            if cls == 'DIFFERS' and d['gset'] & fk and named(d, text):
                hit.append(d)
            elif cls == 'FORMAT' and named(d, text) and ((d['gset'] & fk) or _phrase(d['field']).search(text)):
                hit.append(d)
            elif cls == 'SHADER' and named(d, text):
                hit.append(d)
        if hit:
            return c, hit
    return None
