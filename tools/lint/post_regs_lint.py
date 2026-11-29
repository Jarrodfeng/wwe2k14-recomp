#!/usr/bin/env python3
r"""S111 POSTLINT (the tool POSTDEFAULTS named): every PostParams field that PostPass::Record sends to the GPU as a constant register, and that the GAME takes from its settings
block S = [0x8392DD88], must be assigned in post_from_record::Build from S (through post_settings::CombineFrom or a direct Float / Word read of the row), from the S offset the game
uses. A field that Build leaves at DefaultPostParams' constant, or only ever assigns a literal, FAILS with the field, the register and the S offset the game writes into it.

  py -I tools\lint\post_regs_lint.py [--root DIR | --rev GITREV] [--selftest] [--expect FIELD,FIELD] [-v]

The register -> S-offset table is tools\lint\post_regs.json, DERIVED by tools\lint\post_regs_derive.py from the game's constant writers (sub_82C1C768 and its callees: q decomp
+ q slice --struct), never typed: each row names the game function, the call offset and the S offset of each of the register's 4 components. This lint reads the table and our text only
(no q, no game).
How a field is found: in Record, `VAR.Set(REG, p.FIELD)`; VAR's pass (combine / dof_down / bright / film) is the effect named by the `need(...)` before `Regs VAR;` (PASS_HINTS below). Pairs
whose (pass, register) the table does not hold (the tap tables: SetN, a code table proved by post_proof --defaults; the film's rows in a stream build ...) are listed as unjudged, not passed.
How a field is judged: fieldsrc.fields() traces every `p.FIELD... = rhs` of Build through its locals and `c.NAME` (CombineFrom) to `Float(r, kName)` reads; the S offsets reached must
lie inside what the game writes into that register (its components' S offsets, plus the offsets inside the formula arguments of the call: c20.x = 1 / (S24 - S12)).
Gate: tools\handback\gate_post_regs.py (src\post*, src\renderer_scene\post*, src\scene_live\post_settings.h, this lint and its table).
--rev GITREV reads our files from that commit (the pre-fix tree); --expect F1,F2 exits 0 only if the run FAILS with exactly those fields (the proof of "the tree before the fix fails").
--selftest feeds planted twins (the real text with one field made literal / dropped / read from the wrong offset) and requires each to fire, and the real tree to pass.
Exit 0 pass, 1 finding, 2 input missing. 0 game runs."""
import argparse
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fieldsrc  # noqa: E402

TABLE = os.path.join(HERE, 'post_regs.json')
RECORD = ('src/renderer_scene/post_pass.cpp', r'\bPostPass::Record\s*\(')
BUILD = ('src/renderer_scene/post_from_record.cpp', r'\bbool\s+Build\s*\(')
COMBINE = ('src/scene_live/post_settings.h', r'\bCombine\s+CombineFrom\s*\(')
CONSTS = 'src/scene_live/post_settings.h'
# our naming of the effects: the shader named by the `need(` before a `Regs VAR;` -> the table's pass
PASS_HINTS = [('dof_down', 'yDownScale_dof'), ('bright', 'yDownScale_box4_down'), ('film', 'yMonotone'), ('combine', 'combine')]
SET = re.compile(r'\b(\w+)\.Set\(\s*(\d+)\s*,\s*p\.(\w+)\s*\)')
REGS = re.compile(r'\bRegs\s+(\w+)\s*;')


class Source:
    """Our files from a tree (root) or from a git revision, with planted replacements {path: text}."""

    def __init__(self, root=None, rev=None, plant=None):
        self.root, self.rev, self.plant = root, rev, plant or {}

    def read(self, path):
        if path in self.plant:
            return self.plant[path]
        if self.rev:
            r = subprocess.run(['git', 'show', '%s:%s' % (self.rev, path)], capture_output=True, text=True, encoding='utf-8', errors='replace', cwd=self.root or HERE)
            return r.stdout if r.returncode == 0 else None
        try:
            with open(os.path.join(self.root, path), encoding='utf-8', errors='replace') as f:
                return f.read()
        except OSError:
            return None


def record_pairs(text):
    """[(pass or None, register, field)] of every `VAR.Set(REG, p.FIELD)` of Record."""
    body = fieldsrc.body_of(strip_comments(text), RECORD[1])
    if body is None:
        return None
    lines = body.split('\n')
    var_pass = {}
    out = []
    for i, ln in enumerate(lines):
        m = REGS.search(ln)
        if m:
            near = None
            for j in range(i - 1, max(i - 10, -1), -1):
                if 'need(' in lines[j]:
                    near = j
                    break
            window = ' '.join(lines[max(near - 2, 0):near + 1]) if near is not None else ''
            var_pass[m.group(1)] = next((p for p, h in PASS_HINTS if h in window), None)
        for m in SET.finditer(ln):
            out.append((var_pass.get(m.group(1)), int(m.group(2)), m.group(3)))
    return out


def strip_comments(text):
    return re.sub(r'//[^\n]*|/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)


def row_for(table, pas, reg):
    for r in table['passes'].get(pas, []):
        if r['reg'] == reg:
            return r
    return None


def game_s(row):
    """(the S offsets the game writes into the register, the offsets named inside its formulas): comps that are plain copies, then the call's argument offsets."""
    comps = [c['s'] for c in row['comps'] if c and 's' in c]
    return comps, [o for o in row.get('arg_s', []) if o not in comps]


def judge(src, table):
    """(findings, unjudged, judged names, notes): findings are strings, one per field that fails."""
    rec = src.read(RECORD[0])
    bld = src.read(BUILD[0])
    cmb = src.read(COMBINE[0])
    consts_txt = src.read(CONSTS)
    if rec is None or bld is None or cmb is None or consts_txt is None:
        return None
    consts = {k: int(v) for k, v in fieldsrc.ENUM_K.findall(fieldsrc.clean(consts_txt))}
    pairs = record_pairs(rec)
    if pairs is None:
        return None
    fl = fieldsrc.fields(bld, BUILD[1], 'p', comb_text=cmb, comb_pat=COMBINE[1], consts=consts)
    if fl is None:
        return None
    finds, unj, judged, notes = [], [], [], []
    seen = set()
    for pas, reg, field in pairs:
        if (pas, reg, field) in seen:
            continue
        seen.add((pas, reg, field))
        row = row_for(table, pas, reg) if pas else None
        if row is None:
            unj.append('%s c%d <- p.%s: no game row (pass %s)' % (pas, reg, field, pas))
            continue
        comps, formula = game_s(row)
        if not comps and not formula:
            unj.append('%s c%d <- p.%s: the game writes no S value there (%s)' % (pas, reg, field, 'a game constant' if any(c and 'const' in c for c in row['comps']) else 'a code table'))
            continue
        judged.append(field)
        where = '%s c%d <- p.%s (game: %s %s writes S+%s%s)' % (pas, reg, field, row['fn'], row['call'], '/'.join(str(o) for o in comps) or '-',
                                                              (' and reads S+' + '/'.join(str(o) for o in formula)) if formula else '')
        sts = fl.get(field)
        if not sts:
            finds.append('%s: never assigned in post_from_record::Build: it keeps the DefaultPostParams constant (a capture\'s number)' % where)
            continue
        lit_comp = [(int(s['idx']), s) for s in sts if not s['s'] and s['idx'] and s['idx'].isdigit() and 0 <= int(s['idx']) < 4]
        wrong = [(j, s['rhs']) for j, s in lit_comp if row['comps'][j] and 's' in row['comps'][j]]
        if wrong:
            finds.append('%s: component %d is assigned a literal (%s) in Build, the game writes S+%d there' % (where, wrong[0][0], wrong[0][1], row['comps'][wrong[0][0]]['s']))
            continue
        live = [s for s in sts if s['s']]
        if not live:
            finds.append('%s: only ever assigned a literal / a non-S value in Build (%s)' % (where, '; '.join(sorted({s['rhs'] for s in sts}))[:120]))
            continue
        bad_text = [b for s in live for b in s['bad']]
        if bad_text:
            finds.append('%s: Build reads S at an offset the lint cannot resolve: %s' % (where, ', '.join(bad_text)))
            continue
        e = set().union(*[s['offs'] for s in live])
        allowed = set(comps) | set(formula)
        if e and not e <= allowed:
            finds.append('%s: Build reads S+%s, the game writes S+%s into this register' % (where, '/'.join(str(o) for o in sorted(e - allowed)), '/'.join(str(o) for o in sorted(allowed))))
            continue
        miss = sorted(set(comps) - e)
        if e and miss:
            notes.append('%s: S+%s of the game\'s row not read (a component the shader may not use)' % (where, '/'.join(str(o) for o in miss)))
    return finds, unj, judged, notes


def plants(src):
    """Twins: (name, {path: text}, the field that must fire). Built from the real text; a twin whose anchor is absent is itself a finding (the lint cannot be trusted)."""
    bld, cmb = src.read(BUILD[0]), src.read(COMBINE[0])
    out, bad = [], []

    def twin(name, path, text, old, new, field):
        if text is None or old not in text:
            bad.append('twin %s: anchor not in %s: %s' % (name, path, old))
        else:
            out.append((name, {path: text.replace(old, new, 1)}, field))
    twin('bright_literal', BUILD[0], bld, 'p.bright_down_color[0] = c.c16;', 'p.bright_down_color[0] = 0.96f;', 'bright_down_color')
    twin('bright_dropped', BUILD[0], bld, 'if (hdr) p.bright_down_color[0] = c.c16;', '', 'bright_down_color')
    twin('alpha_dropped', BUILD[0], bld, ', p.Alpha[i] = c.c29[i]', '', 'Alpha')
    twin('zadj_literal', BUILD[0], bld, 'p.ZAdj[i] = c.c30[i]', 'p.ZAdj[i] = 0.993f', 'ZAdj')
    twin('zadj_wrong_offset', COMBINE[0], cmb, 'c.c30[i] = Float(r, kFogC30 + 4 * i)', 'c.c30[i] = Float(r, kFogC29 + 4 * i)', 'ZAdj')
    twin('bloom_wrong_offset', COMBINE[0], cmb, 'c.c31 = Float(r, kBloomC31);', 'c.c31 = Float(r, kBloomC32);', 'BloomScale')
    twin('downw_literal', BUILD[0], bld, 'p.dof_param2_down[3] = c.down_w;', 'p.dof_param2_down[3] = 0.0003f;', 'dof_param2_down')
    return out, bad


def run(src, table, quiet=False):
    r = judge(src, table)
    if r is None:
        print('post_regs_lint: Record / Build / CombineFrom not found in the tree (the lint cannot judge)')
        return 2, []
    finds, unj, judged, notes = r
    names = sorted({f.split(' <- p.')[1].split(' ')[0] for f in finds})
    if not quiet:
        for f in finds:
            print('post_regs_lint: FAIL %s' % f)
        if '-v' in sys.argv:
            for u in unj:
                print('  unjudged: %s' % u)
            for n in notes:
                print('  note: %s' % n)
        print('post_regs_lint: %s (%d fields Record sends from the game\'s settings block judged: %s; %d unjudged (code tables / no game row); %d notes)' %
              ('FAIL (%d)' % len(finds) if finds else 'pass', len(judged), ', '.join(sorted(set(judged))), len(unj), len(notes)))
    return (1 if finds else 0), names


def selftest(root, table):
    real = Source(root=root)
    code, _ = run(real, table, quiet=True)
    bad = []
    if code != 0:
        bad.append('the real tree does not pass (run without --selftest to see the findings)')
    tw, anchors = plants(real)
    bad += anchors
    for name, plant, field in tw:
        c, names = run(Source(root=root, plant=plant), table, quiet=True)
        if c != 1 or field not in names:
            bad.append('twin %s did not fire on %s (exit %d, fields %s)' % (name, field, c, names))
    for b in bad:
        print('post_regs_lint selftest: FAIL %s' % b)
    print('post_regs_lint selftest: %s' % ('FAIL (%d)' % len(bad) if bad else 'the real tree passes and all %d twins fire' % len(tw)))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(HERE)))
    ap.add_argument('--rev')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--expect')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    if not os.path.isdir(os.path.join(a.root, 'src')):
        print('post_regs_lint: no src folder under %s' % a.root)
        return 2
    try:
        with open(TABLE, encoding='utf-8') as f:
            table = json.load(f)
    except (OSError, ValueError) as e:
        print('post_regs_lint: the table %s is unreadable: %s (derive it: py -I tools\\lint\\post_regs_derive.py --write)' % (TABLE, e))
        return 2
    if a.selftest:
        return selftest(a.root, table)
    code, names = run(Source(root=a.root, rev=a.rev), table)
    if code == 0 and not a.rev and a.expect is None:
        return selftest(a.root, table)   # every run also feeds the planted twins and requires each to fire
    if a.expect is not None:
        want = sorted(x for x in a.expect.split(',') if x)
        ok = code == 1 and names == want
        print('post_regs_lint --expect: %s (failed fields %s, expected %s)' % ('ok' if ok else 'WRONG', names, want))
        return 0 if ok else 1
    return code


if __name__ == '__main__':
    sys.exit(main())
