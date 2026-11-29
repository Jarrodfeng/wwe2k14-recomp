r"""S111 ROADTAG: the ROAD pass of tools\lint\claim_clash_lint.py (a helper module: the lint calls road_clashes, nothing runs from here).

Why: the docs said "live paint" for two roads, the match's sub_822A5380 and the editor's edit machine sub_822A5E08 (tools\q\roads.toml). CARBIND lodged the
editor road's behaviour on a function of the editor road under the match road's words; no pair of claims differed on a key, so the keyed passes saw nothing.

A pair is a possible ROAD MIX-UP (WARN only; it finds a reader's candidate, it does not decide) when
  - the two claims are of different notes and about DIFFERENT functions whose roads are both known and DISJOINT (no road name in common; a function on both
    roads is never disjoint from either: tools\q\qroads.py gives it both),
  - they share a SUBJECT PHRASE: two adjacent content words (stems, stop words dropped inside a clause; "live paint") that are in <= ROAD_DF claims,
  - NOT both name their own road (a claim that says "the match's ..." / "the editor's ..." on a function of that road has said which road it means; the family
    word is the road name's first part: match, editor, front_end -> "front"),
  - neither claim is struck by the readers (a row another note's `supersedes` strikes on the same function does not take part: it is not shown any more),
  - the pair is not one the lint's own structural passes clear (same note, supersedes, two arms of one condition).
The fix the line names: write the road into the claim, or lodge the correction with `supersedes`. Stdlib only."""
import re

ROAD_DF = 8


def family_stem(road):
    """'editor:create_arena' -> 'edit', 'match' -> 'matc', 'front_end' -> 'fron': the first four letters of the road name's first part"""
    return re.sub(r"[^a-z]", "", road.split(":")[0].lower())[:4]


BLOCK = 0x10000      # the span of one unit of the maps (qclaimview.unit_index: a unit reaches 0x10000 past its last function)


def same_block(fa, fb):
    """True when two function addresses lie in one 0x10000 block: a claim pair about one piece of code, the only place a reader mixes two roads up (two
    unrelated systems that share the words 'take character' are not a road mix-up)"""
    try:
        return int(str(fa), 16) // BLOCK == int(str(fb), 16) // BLOCK
    except ValueError:
        return False


def names_its_road(text, roads):
    """True when the claim text carries the family word of one of its function's roads"""
    return any(re.search(r"\b" + re.escape(family_stem(r)), text, re.I) for r in roads if family_stem(r))


def struck_rows(claims, note_stem):
    """indexes of the claims the readers strike: another note's row carries `supersedes` = this row's note and is about the same function"""
    out = set()
    for i, c in enumerate(claims):
        for s in claims:
            if s["sup"] and s["sup"] == note_stem(c["note"]) and s["fn"] == c["fn"] and note_stem(s["note"]) != note_stem(c["note"]):
                out.add(i)
                break
    return out


def road_clashes(claims, roads_of, skip, phrases, note_stem):
    """-> [(a, b, [shared phrases], roads of a, roads of b)]. roads_of(fn text) -> frozenset of road names (empty = unknown); skip(a, b) = the lint's own
    structural pass; phrases(text) -> [[content word stems of one clause]]"""
    struck = struck_rows(claims, note_stem)
    bg, df = [], {}
    for i, c in enumerate(claims):
        s = set()
        for ph in phrases(c["claim"]):
            s |= {ph[k] + " " + ph[k + 1] for k in range(len(ph) - 1)}
        bg.append(s)
        for x in s:
            df[x] = df.get(x, 0) + 1
    rn = [roads_of(c["fn"]) if c["fn"] else frozenset() for c in claims]
    inv = {}
    for i, s in enumerate(bg):
        if i in struck or not rn[i]:
            continue
        for x in s:
            if df[x] <= ROAD_DF:
                inv.setdefault(x, []).append(i)
    pairs = {}
    for x, ids in inv.items():
        for k, i in enumerate(ids):
            for j in ids[k + 1:]:
                pairs.setdefault((i, j), []).append(x)
    out = []
    for (i, j), shared in pairs.items():
        a, b = claims[i], claims[j]
        if a["fn"] == b["fn"] or (rn[i] & rn[j]) or not same_block(a["fn"], b["fn"]) or skip(a, b):
            continue
        if names_its_road(a["claim"], rn[i]) and names_its_road(b["claim"], rn[j]):
            continue
        out.append((a, b, sorted(shared), sorted(rn[i]), sorted(rn[j])))
    return out


def describe(a, b, shared, ra, rb, mk):
    line = "claim clash (possible road mix-up) %s {%s} vs %s {%s}: both say %s on functions of disjoint roads" % (
        mk(a), "|".join(ra), mk(b), "|".join(rb), ", ".join('"%s"' % s for s in shared[:4]))
    return line, ["a: \"%s\"" % a["claim"][:170], "b: \"%s\"" % b["claim"][:170],
                  "fix: say which road in the claim (the match's / the editor's ...), or lodge the correction with `supersedes` (roads of a function: py tools\\q\\q.py roads sub_X)"]
