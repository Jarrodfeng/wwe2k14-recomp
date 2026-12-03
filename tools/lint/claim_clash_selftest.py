#!/usr/bin/env python3
r"""S111 CLAIMCLASH selftest: the planted twins of tools\lint\claim_clash_lint.py in a scratch db\claims, and on a copy of the real one.

    py -I tools\lint\claim_clash_selftest.py

Cases: (1) two claims of two notes on one function and one field, the second an overwrite of the first = FAIL; (2) the newer row carrying
`supersedes` = the old note (the one form the readers strike) = pass; (2b) the same `supersedes` on a row of ANOTHER function = still FAIL (the
readers strike only on one function); (3) the old form, "superseded: " written into the old claim, and (3b) "supersedes" written into the new
claim's text = still FAIL (one form); (4) an older claim the newer does not replace = pass; (5) a claim of the SAME note = pass; (6) a
`supersedes` naming no lodged note, (6b) one naming a note with no claim on that function = FAIL; (7) a same-function denial on a shared key =
FAIL, (7b) when the asserting claim negates too = WARN; (8) two arms of one condition = pass, (8b) "only when" (a guard) against "when" = no line;
(8c) S114 CLASHLINT, the MODES2 / CELLAUDIT pair on sub_8288FAF8: "Y when c is not X, else Z" against "Z when c is X, Y otherwise" = pass, (8d) the
same conditional negation with no else / otherwise arm = FAIL, (8e) a plain denial of the same claim = FAIL, (8f) pinned gap: the else form with
its two arms SWAPPED is not caught (the text cannot compare arms; update this case when the lint learns it);
(9) pinned gap: a denial with no key ("never called") is not caught (update this case when the lint learns it); (10) on a COPY of the real
db\claims, a new note that denies / overwrites a lodged [C] claim is caught (the thresholds tuned on the real claims are not blind); (11) the real
db\claims: DESKROAD's `supersedes` clears its pair with CAALOGO_ALL; (12*) the ROAD pass on planted roads; (13) the real roads on a copy of the
three notes the case is about (CARBIND, CLASH_LIVEPAINT, CAALOGO_ALL), never the whole live db\claims: a FAIL any other note lodges does not
reach it (S114 CLASHLINT: 13b failed on the whole copy when MODES2 / CELLAUDIT clashed). Exit 0 PASS. 0 game runs."""
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
LINT = os.path.join(HERE, "claim_clash_lint.py")
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))

OLD = "for categories 13 and 14 the paint entry's A texture is the stage list's copy of ji_top / ji_bl"
NEW = ("the category table's walk overwrites category 13's entry +628 / +632 with the live ji_top key of the desk object, "
       "replacing the stage-list copy it wrote first")
FN = "0x822B2E98"


def row(note, claim, mark="C", fn=FN, **kw):
    r = {"address": fn, "function": fn, "offset": "0x0", "mark": mark, "claim": claim, "evidence": "decomp", "note": note}
    r.update(kw)
    return r


def run_root(d, road_args=("--no-roads",)):
    """road_args: the planted cases run with the ROAD pass off (--no-roads) so a road WARN never lands in their `claim clash not in out` checks; the road
    cases pass --roads FILE (planted) or () (the real roads)"""
    r = subprocess.run([sys.executable, "-I", LINT, "--root", d, "--all", "--no-flow", *road_args], capture_output=True, text=True)
    return r.returncode, r.stdout


def run(rows_by_file, roads=None):
    with tempfile.TemporaryDirectory() as d:
        os.makedirs(os.path.join(d, "db", "claims"))
        for name, rows in rows_by_file.items():
            with open(os.path.join(d, "db", "claims", name), "w", encoding="utf-8") as f:
                json.dump(rows, f)
        if roads is None:
            return run_root(d)
        rp = os.path.join(d, "roads.json")
        with open(rp, "w", encoding="utf-8") as f:
            json.dump(roads, f)
        return run_root(d, ("--roads", rp))


def main():
    bad = []

    def ck(name, ok, out=""):
        print(("PASS " if ok else "FAIL ") + name)
        if not ok:
            bad.append(name)
            print(out)
    A, B = "docs/research/s1/A.md", "docs/research/s1/B.md"
    rc, out = run({"s1_A.json": [row(A, OLD)], "s1_B.json": [row(B, NEW)]})
    ck("1 planted twin: the overwrite clashes with the first store's claim", rc == 1 and "FAIL claim clash" in out, out)
    rc, out = run({"s1_A.json": [row(A, OLD)], "s1_B.json": [row(B, NEW, supersedes=A)]})
    ck("2 the newer row's supersedes names the old note: passes", rc == 0 and "claim clash" not in out, out)
    rc, out = run({"s1_A.json": [row(A, OLD), row(A, "the logo driver walks 15 slots", fn="0x822B7AD8")],
                   "s1_B.json": [row(B, NEW), row(B, "the walk of the weapon table runs after the placement", fn="0x822B7AD8", supersedes=A)]})
    ck("2b a supersedes on a row about another function does not clear the pair (the readers strike nothing there)", rc == 1 and "FAIL claim clash" in out, out)
    rc, out = run({"s1_A.json": [row(A, "superseded: " + OLD)], "s1_B.json": [row(B, NEW)]})
    ck("3 the old form (\"superseded: \" in the old claim's text) no longer passes", rc == 1 and "FAIL claim clash" in out, out)
    rc, out = run({"s1_A.json": [row(A, OLD)], "s1_B.json": [row(B, NEW + "; this supersedes the claim of note A")]})
    ck("3b \"supersedes\" in the new claim's text no longer passes", rc == 1 and "FAIL claim clash" in out, out)
    rc, out = run({"s1_A.json": [row(A, "the paint manager ticks once per frame for ji_top, categories 13 and 14 included")], "s1_B.json": [row(B, NEW)]})
    ck("4 an older claim the newer does not replace passes", rc == 0 and "claim clash" not in out, out)
    rc, out = run({"s1_A.json": [row(A, OLD), row(A, NEW)]})
    ck("5 two claims of one note pass", rc == 0, out)
    rc, out = run({"s1_B.json": [row(B, NEW, supersedes="docs/research/s1/AA.md")]})
    ck("6 a supersedes naming no lodged note FAILS", rc == 1 and "no lodged claim of a note AA" in out, out)
    rc, out = run({"s1_A.json": [row(A, OLD, fn="0x822B7AD8")], "s1_B.json": [row(B, NEW, supersedes=A)]})
    ck("6b a supersedes naming a note with no claim on that function FAILS", rc == 1 and "the readers strike nothing" in out, out)
    case13 = "case 13 returns the model [+48] of the weapon-table object whose [+44] is 7, 107 or 104"
    rc, out = run({"s1_A.json": [row(A, case13, fn="0x822A4100")],
                   "s1_B.json": [row(B, "case 13 does not return the model +48 of a weapon-table object of id 7, 107 or 104; it returns the stage list's ji_top", fn="0x822A4100")]})
    ck("7 a same-function denial on a shared key FAILS", rc == 1 and "FAIL claim clash" in out and "denies" in out, out)
    rc, out = run({"s1_A.json": [row(A, "the char+1148 write needs manager+24 bit 0x4, which none of the 4 call sites of sub_82815398 passes", fn="0x82814A08", mark="L")],
                   "s1_B.json": [row(B, "the slot walk writes char+1148 only inside its manager+24 bit 0x4 branch, and no caller sets that bit, so on retail the walk "
                                        "does not write char+1148", fn="0x82814A08")]})
    ck("7b a denial where the asserting claim negates too is a WARN (a reader decides)", rc == 0 and "WARN claim clash" in out and "may deny" in out, out)
    rc, out = run({"s1_A.json": [row(A, "a material with no spec-power record draws the no-cube rows, so the game neither bakes nor reads a cube for it", fn="0x82BD4F88")],
                   "s1_B.json": [row(B, "at model load each material with a spec power record gets a baked cube of its four specular powers, shared by equal sets", fn="0x825AB5E0")]})
    ck("8 two arms of one condition (with no X / with X) pass", rc == 0 and "claim clash" not in out, out)
    rc, out = run({"s1_A.json": [row(A, "the part entry flags come from the effect name; entry +16 points at the spec-power record word only when that word is non-zero", fn="0x82BDACC4")],
                   "s1_B.json": [row(B, "the part entry's +16 is the address of the g_mSpecPowPrm record's word +20 when that record exists and the word is non-zero, so both "
                                        "the skin and the gear read it", fn="0x82BDACC4")]})
    ck("8b \"only when\" is a guard, not \"only\": no line against \"when ... also / both\"", rc == 0 and "claim clash" not in out, out)
    # S114 CLASHLINT: the two lodged claims on sub_8288FAF8 (MODES2, CELLAUDIT), word for word
    ca = "the Streak opening page shows, for item c, its selected key when c is the cursor page + 80 and its idle key otherwise, from stack key tables"
    m2 = ("the Streak opening page draws its 4 items by layout keys: the idle key {0x10009,0x1001B,0x10073,0x1007C}[c] when c is not the cursor page+80, "
          "else the selected keys {0x10013,0x10055,0x1001C,0x10069}[c] and {0x10022,0x10024,0x10025,0x1002E}[c]")
    rc, out = run({"s1_A.json": [row(A, ca, fn="0x8288FAF8")], "s1_B.json": [row(B, m2, fn="0x8288FAF8")]})
    ck("8c \"Y when c is not X, else Z\" against \"Z when c is X, Y otherwise\" (MODES2 / CELLAUDIT) passes", rc == 0 and "claim clash" not in out, out)
    rc, out = run({"s1_A.json": [row(A, ca, fn="0x8288FAF8")],
                   "s1_B.json": [row(B, "the Streak opening page shows item c's selected key when c is not the cursor page + 80", fn="0x8288FAF8")]})
    ck("8d the same conditional negation with no else / otherwise arm still FAILS", rc == 1 and "FAIL claim clash" in out and "denies" in out, out)
    rc, out = run({"s1_A.json": [row(A, ca, fn="0x8288FAF8")],
                   "s1_B.json": [row(B, "the selected key is not drawn for the cursor page + 80: every item shows its idle key", fn="0x8288FAF8")]})
    ck("8e a plain denial of the same claim still FAILS", rc == 1 and "FAIL claim clash" in out and "denies" in out, out)
    rc, out = run({"s1_A.json": [row(A, ca, fn="0x8288FAF8")],
                   "s1_B.json": [row(B, "the Streak opening page shows the selected key when c is not the cursor page + 80, else the idle key", fn="0x8288FAF8")]})
    ck("8f pinned gap: the else form with its arms SWAPPED is NOT caught (update this case when the lint learns it)", rc == 0 and "claim clash" not in out, out)
    rc, out = run({"s1_A.json": [row(A, "the paint's key lookup returns the wrapper of a model's key for paint categories 13 / 14 and is called from two functions", fn="0x822B3868")],
                   "s1_B.json": [row(B, "the paint's key lookup is never called: it has no caller, the two call sites are dead data", fn="0x822B3868")]})
    ck("9 pinned gap: a denial that names no key is NOT caught (update this case when the lint learns it)", rc == 0 and "claim clash" not in out, out)
    with tempfile.TemporaryDirectory() as d:
        shutil.copytree(os.path.join(REPO, "db", "claims"), os.path.join(d, "db", "claims"))
        rc0, out0 = run_root(d)
        newp = os.path.join(d, "db", "claims", "s999_NEWNOTE.json")
        for what, r in (("denial", row("docs/research/s999/NEWNOTE.md", "case 13 does not return the model +48 of a weapon-table object of id 7, 107 or 104; "
                                       "it returns the stage list's ji_top", fn="0x822A4100")),
                        ("overwrite", row("docs/research/s999/NEWNOTE.md", "case 13 overwrites the model +48 with the stage list's ji_top, replacing the weapon-table "
                                          "object's key of id 7 / 107 / 104", fn="0x822A4100"))):
            with open(newp, "w", encoding="utf-8") as f:
                json.dump([r], f)
            rc, out = run_root(d)
            hit = [ln for ln in out.splitlines() if ln.startswith("FAIL claim clash") and "NEWNOTE" in ln and "CAATABLE" in ln]
            ck("10 a copy of the real db\\claims: a new note's %s of CAATABLE's lodged [C] case-13 claim FAILS" % what, rc == 1 and len(hit) == 1, out[-3000:])
        os.remove(newp)
    ck("11 the real db\\claims: DESKROAD's supersedes clears its pair with CAALOGO_ALL", not any(ln.startswith("FAIL") and "CAALOGO_ALL" in ln and "DESKROAD" in ln
                                                                                                  for ln in out0.splitlines()), out0[-3000:])
    # ---- ROADTAG: the ROAD pass (a planted road table, then the real db\claims + the real roads)
    EDIT, MATCH = "0x822A3ED8", "0x822A5380"
    LP_A = "the live paint encodes into temporary textures and copies them into the stage textures"
    LP_B = "a queued job whose callback runs the encoder, or an inline encode, paints each category: this is the live paint of the arena"
    roads = {EDIT: ["editor:create_arena"], MATCH: ["match"], "0x822A3DA0": ["editor:create_arena", "match"]}
    rc, out = run({"s1_A.json": [row(A, LP_A, fn=EDIT)], "s1_B.json": [row(B, LP_B, fn=MATCH)]}, roads)
    ck("12 planted roads: the same subject phrase (live paint) on functions of disjoint roads = WARN, never FAIL",
       rc == 0 and "WARN claim clash (possible road mix-up)" in out and '"live paint"' in out and "{editor:create_arena}" in out and "{match}" in out, out)
    rc, out = run({"s1_A.json": [row(A, LP_A, fn="0x822A3DA0")], "s1_B.json": [row(B, LP_B, fn=MATCH)]}, roads)
    ck("12b a function on BOTH roads is not disjoint from either: no line", "road mix-up" not in out, out)
    rc, out = run({"s1_A.json": [row(A, "the editor's live paint encodes into temporary textures and copies them into the stage textures", fn=EDIT)],
                   "s1_B.json": [row(B, "the match's live paint paints each category through a queued job or an inline encode", fn=MATCH)]}, roads)
    ck("12c both claims name their own road (editor / match): the fix is applied, no line", "road mix-up" not in out, out)
    C = "docs/research/s1/C.md"
    rc, out = run({"s1_A.json": [row(A, LP_A, fn=EDIT)], "s1_B.json": [row(B, "the copy-back runs the unlock flush per level", fn=EDIT, supersedes=A)],
                   "s1_C.json": [row(C, LP_B, fn=MATCH)]}, roads)
    ck("12d a row the readers strike (a newer row's supersedes, same function) takes no part: no line", "road mix-up" not in out and rc == 0, out)
    rc, out = run({"s1_A.json": [row(A, LP_A, fn=EDIT)], "s1_B.json": [row(B, "the copy-back runs the unlock flush per level", fn=EDIT)],
                   "s1_C.json": [row(C, LP_B, fn=MATCH)]}, roads)
    ck("12d' the same rows WITHOUT the supersedes: the line is there (the struck-row skip is what clears 12d)", "road mix-up" in out, out)
    rc, out = run({"s1_A.json": [row(A, LP_A, fn=EDIT), row(A, "the table walk is a different thing", fn="0x822A9999")],
                   "s1_B.json": [row(B, LP_B, fn=MATCH)]}, {EDIT: ["editor:create_arena"], MATCH: ["match"], "0x822A9999": []})
    ck("12e a function with no known road never makes a line", out.count("road mix-up") == 1, out)
    rc, out = run({"s1_A.json": [row(A, LP_A, fn=EDIT)], "s1_B.json": [row(B, LP_B, fn="0x84A05380")]}, {EDIT: ["editor:create_arena"], "0x84A05380": ["match"]})
    ck("12f two functions far apart (not one 0x10000 block) are not one piece of code: no line", "road mix-up" not in out, out)
    # the real claims: CARBIND took the editor's "live paint" for the match's; CLASH_LIVEPAINT superseded it. Without that supersede the WARN fires.
    # A copy of the three notes the case is about (CLASH_LIVEPAINT's other supersedes names CAALOGO_ALL): a FAIL another note lodges never reaches it.
    with tempfile.TemporaryDirectory() as d:
        os.makedirs(os.path.join(d, "db", "claims"))
        for name in ("s111_CARBIND.json", "s111_CLASH_LIVEPAINT.json", "s111_CAALOGO_ALL.json"):
            shutil.copy(os.path.join(REPO, "db", "claims", name), os.path.join(d, "db", "claims", name))
        rc1, out1 = run_root(d, ())
        if "ROAD pass skipped" in out1:
            print("SKIP 13 the real roads are not readable here (no index): %s" % out1.splitlines()[0])
        else:
            ck("13 the real claims of CARBIND / CLASH_LIVEPAINT / CAALOGO_ALL: CARBIND's live-paint row is struck by CLASH_LIVEPAINT's supersedes: "
               "no road line names CARBIND, no FAIL", rc1 == 0 and not any("road mix-up" in ln and "CARBIND" in ln for ln in out1.splitlines()), out1[-3000:])
            p = os.path.join(d, "db", "claims", "s111_CLASH_LIVEPAINT.json")
            with open(p, encoding="utf-8") as f:
                rows = json.load(f)
            n = sum(1 for r in rows if r.pop("supersedes", None))
            for r in rows:
                r.pop("supersedes", None)
            with open(p, "w", encoding="utf-8") as f:
                json.dump(rows, f)
            rc2, out2 = run_root(d, ())
            hit = [ln for ln in out2.splitlines() if "road mix-up" in ln and "CARBIND" in ln and "CLASH_LIVEPAINT" in ln and '"live paint"' in ln]
            ck("13b the same copy WITHOUT the supersede (%d removed): the WARN fires on CARBIND's row vs CLASH_LIVEPAINT's match-road row" % n,
               rc2 == 0 and len(hit) >= 1, out2[-3000:])
            ck("13c the real match road (sub_822A5380) and the editor's edit machine (sub_822A5E08) are different roads",
               "{match}" in "".join(hit) and "{editor:create_arena}" in "".join(hit), "\n".join(hit))
    print("claim_clash_selftest: %s" % ("PASS" if not bad else "FAIL (%d)" % len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
