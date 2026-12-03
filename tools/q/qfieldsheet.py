"""qfieldsheet (S112 step 2): a GENERAL mechanical field sheet of one class family, blind (no label of ours), from q's own indexes.

    py -I tools\\q\\qfieldsheet.py (--screen RX | --vt VT[:SHIFT] ... | --unit ID) --out DIR [--max-bytes N] [--name N] [--check]
    py -I tools\\q\\qfieldsheet.py --selftest            # the planted twin: threads sheet without the fetched-object step must report missing blocks

Writes DIR\\<name>.txt (the sheet for a reader; numbered parts <name>_1.txt .. when over --max-bytes, each with the header) and
DIR\\<name>.json (the same facts for a rule labeller).

Family (inputs only, nothing hard-coded):
  --screen RX  the classes `q screens --input RX` lists (object vt, mixin vt, mixin offset = the shift, ctor), then EXPANDED once:
               every vtable that a function of the same units (units.s1.db) stores on its a0 (fields.s2.db vstores), at most 16,
               each listed in the header with why it was added.
  --vt VT[:SHIFT]  explicit vtables (SHIFT = where this-in-slot-functions sits inside the object, 0 for an object vt).
  --unit ID    the functions of one call cluster; the object of each is its a0, typed by fields.s2.db objtype when it can be.
  Functions = the family's vtable slots (slot index kept) + ctors / vtable-storing functions + direct callees that receive this
  (or this+shift), two rounds.  Everything is OBJECT-relative: a function whose this is a mixin is shifted by the mixin offset.
Sections of the sheet:
  1 FIELDS of the object: every use sorted by kind (written with a constant / from an argument / from a call result, copied,
    passed as an argument, dereferenced, tested before a branch, switched on, stored into another object, returned ...).
  2 OBJECT RETURNED BY sub_X: a call result used as a base in a family function, grouped by CALLEE, with the call's arguments at each
    site and that object's fields in the same categories (one step, no recursion); cross-checked with the field index roots r:SITE.
  3 VIRTUAL CALLS ON THIS: slot called -> function, resolved through the family's vtables (by the object / mixin offset).
  4 TABLES: every absolute address (0x82/0x83) a family function mentions that holds >= 2 code pointers (`q words`, blind), as rows:
    index, the non-pointer words before the pointer (mask / id / state), the function, and the vcall slots that function makes on
    its argument objects resolved through every vtable of the family.  A table ends where a known vtable begins or after 3
    pointer-only rows that follow rows with words (a vtable tail).
  5 SWITCHES on a family field: the jump-table index -> target block (first effects of the target).
JSON: {"family","functions":[{fn,size,roles,base}],"objects":[{obj,fields:[{off,uses:[{cat,text,fn,at}]}]}],"tables":[{addr,read_by,
rows:[{i,words,fn,slots:[{slot,resolved:[{vt,fn}]}]}]}],"switches":[{fn,at,field,cases}]} plus the additive key "vcalls".
Every q call is `--blind`, wrapped by tools\\harness\\capped.py (4 GB cap, one chunk dies alone), 6 chunks in parallel.
"""
import argparse
import json
import os
import re
import sqlite3
import subprocess
import sys
import time
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
# S112 BRANCHES: the listing helpers (qmulti, line shapes, condition paths) live in qlisting.py, shared with qbranches.py
from qlisting import (ENV, CAPPED, qmulti, HDR, PFX, CMT, CONST, STORE, IFRX, PHIVAL, split_args, tr,  # noqa: E402,F401
                      _ind, enclosing, phi_values, when_text, edge_cond, targets)
EXPAND_MAX = 16
FUNC_MAX = 600
TABLE_ADDR_MAX = 100


def idx_dir():
    p = os.path.join(ROOT, "out", "harness", "index")
    if os.path.exists(os.path.join(p, "fields.s2.db")):
        return p
    r = subprocess.run(["git", "-C", ROOT, "rev-parse", "--git-common-dir"], capture_output=True, text=True)
    common = os.path.abspath(os.path.join(ROOT, r.stdout.strip()))
    return os.path.join(os.path.dirname(common), "out", "harness", "index")


IDX = idx_dir()


def ro(name):
    return sqlite3.connect("file:%s?mode=ro" % os.path.join(IDX, name).replace("\\", "/"), uri=True)


def nm(a):
    return "sub_%08X" % a


# ---------------------------------------------------------------- vtable slots: read from the image (q vtable --dump), the index only as a fallback
SLOTS, SLOT_SRC = {}, {}
SLOT_RX = re.compile(r"slot\s+(\d+)\s+\(\+(\d+)\s*\)\s+(sub_[0-9A-F]+)")
STATS = {"when": 0, "phi_const": 0, "phi_expr": 0, "secondary": 0}
PHI_ON = True
SEC_ON = True


def vt_slots(db, vts):
    need = [v for v in vts if v not in SLOTS]
    for v, t in zip(need, qmulti(["vtable 0x%08X --dump --slots 200" % v for v in need])):
        d = {int(m.group(1)): int(m.group(3)[4:], 16) for m in SLOT_RX.finditer(t)}
        src = "image dump (q vtable --dump)"
        if not d:
            d = {i: f for i, f in db.execute("select idx, func from slots where vt=?", (v,))}
            src = "fields.s2.db slots (the image dump gave nothing)" if d else "none (image dump and fields.s2.db gave nothing)"
        SLOTS[v], SLOT_SRC[v] = d, src
    return {v: SLOTS[v] for v in vts}




_BODIES = {}


def load_bodies(names):
    need = [n for n in dict.fromkeys(names) if n not in _BODIES]
    for n, t in zip(need, qmulti(["decomp %s" % n for n in need])):
        _BODIES[n] = t
    return {n: _BODIES.get(n, "") for n in names}


# ---------------------------------------------------------------- family
def parse_screen(rx):
    txt = subprocess.run([sys.executable, "-I", CAPPED, "4", "150", ROOT, "--", "py", "tools/q/q.py", "screens", "--input", rx],
                         cwd=ROOT, env=dict(os.environ), capture_output=True, text=True, encoding="utf-8", errors="replace").stdout
    lines = txt.splitlines()
    start = next((i for i, l in enumerate(lines) if l.startswith("mode:%s" % rx)), None)
    if start is None:
        raise SystemExit("qfieldsheet: screen %r not found by q screens --input" % rx)
    blk = [lines[start]]
    for l in lines[start + 1:]:
        if l and not l[0].isspace():
            break
        blk.append(l)
    summary, ctors, extra = [], {}, []
    pend = None
    for l in blk:
        m = re.match(r"^\s+mixin vt (0x[0-9A-Fa-f]+)\s+object vt (0x[0-9A-Fa-f]+)\s+at this\+(\d+)", l)
        if m:
            summary.append((int(m.group(2), 16), int(m.group(1), 16), int(m.group(3))))
            continue
        m = re.match(r"^\s+mixin vt (0x[0-9A-Fa-f]+)\s+\[[^\]]*\]\s+ctor (sub_[0-9A-F]+)(?: unit (\d+))?(.*)$", l)
        if m:
            pend = (int(m.group(1), 16), m.group(2), " via " in m.group(4))
            continue
        m = re.match(r"^\s+mixin at this\+(\d+); object vt (0x[0-9A-Fa-f]+)", l)
        if m and pend:
            mv, ct, via = pend
            ctors[mv] = (ct, int(m.group(1)), int(m.group(2), 16), via)
            pend = None
            continue
        m = re.search(r"\+ \d+ more classes .*?: (0x[0-9A-Fa-f]+(?:, 0x[0-9A-Fa-f]+)*)", l)
        if m:
            extra += [int(x, 16) for x in m.group(1).split(", ")]
    classes = []
    if summary:
        for ov, mv, sh in summary:
            classes.append({"object_vt": ov, "mixin_vt": mv, "shift": sh, "ctor": ctors.get(mv, ("", 0, 0, 0))[0]})
    else:
        for mv, (ct, sh, ov, via) in ctors.items():
            classes.append({"object_vt": ov, "mixin_vt": mv, "shift": sh, "ctor": ct})
    return classes, extra


def build_family(args):
    """-> fam dict: vts{vt:{shift,why}}, seeds[(fn,role,shift)], unit_mode, allowed shifts"""
    fam = {"input": {}, "vts": {}, "seeds": [], "classes": [], "expanded": [], "unit": None}
    db = ro("fields.s2.db")
    if args.screen:
        classes, extra = parse_screen(args.screen)
        fam["input"] = {"screen": args.screen}
        fam["classes"] = classes
        for c in classes:
            fam["vts"].setdefault(c["object_vt"], {"shift": 0, "why": "object vt of a class `q screens --input %s` lists" % args.screen})
            fam["vts"].setdefault(c["mixin_vt"], {"shift": c["shift"], "why": "mixin vt at this+%d of that class" % c["shift"]})
            if c["ctor"]:
                fam["seeds"].append((c["ctor"], "ctor (screens)", 0))
        for v in extra:
            fam["vts"].setdefault(v, {"shift": 0, "why": "listed by q screens as a class with the same shape"})
        units = set()
        un = ro("units.s1.db")
        for c in classes:
            if c["ctor"]:
                r = un.execute("select unit_id from units where func=?", (int(c["ctor"][4:], 16),)).fetchone()
                if r:
                    units.add(r[0])
        a0 = db.execute("select id from roots where text='a0'").fetchone()[0]
        cnt, who = defaultdict(int), {}
        for u in units:
            fns = [r[0] for r in un.execute("select func from units where unit_id=?", (u,))]
            for i in range(0, len(fns), 500):
                part = fns[i:i + 500]
                for f, vt in db.execute("select func, vt from vstores where root=? and func in (%s)" % ",".join("?" * len(part)), [a0] + part):
                    if vt not in fam["vts"]:
                        cnt[vt] += 1
                        who.setdefault(vt, (f, u))
        extras = sorted(cnt, key=lambda v: (-cnt[v], v))[:EXPAND_MAX]
        bodies = load_bodies([nm(who[v][0]) for v in extras])
        for v in extras:
            f, u = who[v]
            m = re.search(r"\[in_r3(?:\+(\d+))?\] = 0x%08X" % v, bodies[nm(f)], re.I)
            sh = int(m.group(1) or 0) if m else 0
            fam["vts"][v] = {"shift": sh, "why": "stored by %s (unit %d, a function of the same units as a screen ctor)" % (nm(f), u)}
            fam["seeds"].append((nm(f), "stores vt %08X" % v, 0))
            fam["expanded"].append({"vt": "0x%08X" % v, "why": fam["vts"][v]["why"]})
    elif args.vt:
        fam["input"] = {"vt": args.vt}
        for s in args.vt:
            v, _, sh = s.partition(":")
            fam["vts"][int(v, 16)] = {"shift": int(sh or 0), "why": "explicit --vt"}
    else:
        fam["input"] = {"unit": args.unit}
        un = ro("units.s1.db")
        a0 = db.execute("select id from roots where text='a0'").fetchone()[0]
        fam["unit"] = args.unit
        for (f,) in un.execute("select func from units where unit_id=? order by func", (args.unit,)):
            fam["seeds"].append((nm(f), "unit %d" % args.unit, 0))
        typed = {}
        for f, vt in db.execute("select func, vt from objtype where root=?", (a0,)):
            typed.setdefault(f, set()).add(vt)
        fam["typed"] = {nm(f): sorted(vts) for f, vts in typed.items()}
        for s in fam["seeds"]:
            for v in typed.get(int(s[0][4:], 16), ()):
                fam["vts"].setdefault(v, {"shift": 0, "why": "objtype of a0 of a unit function"})
    return fam


def collect_functions(fam):
    db = ro("fields.s2.db")
    funcs = {}

    def add(fn, role, shift):
        d = funcs.setdefault(fn, {"roles": [], "shift": shift})
        d["roles"].append(role)
        if shift == 0:
            d["shift"] = 0
    vt_slots(db, list(fam["vts"]))
    for vt, info in sorted(fam["vts"].items()):
        for idx, f in sorted(SLOTS[vt].items()):
            add(nm(f), "%08X s%d" % (vt, idx), info["shift"])
    a0 = db.execute("select id from roots where text='a0'").fetchone()[0]
    for vt in fam["vts"]:
        for (f,) in db.execute("select func from ctors where vt=?", (vt,)):
            add(nm(f), "ctor", 0)
        for (f,) in db.execute("select func from vstores where vt=? and root=?", (vt, a0)):
            add(nm(f), "stores vt %08X" % vt, 0)
    for fn, role, sh in fam["seeds"]:
        add(fn, role, sh)
    return funcs


def stored_vts(fam, funcs, bodies, db, cap=8):
    """vtables a family function stores into this (a base class's vtable installed by a ctor chain): their slots join the family"""
    # the index records no vtable / slots for secondary vtables, so a candidate (a 0x82/0x83 constant stored at this+N) is a vtable when
    # the image dump gives slots that are all function entries
    cnt, who, cls = defaultdict(int), {}, {}
    for fn, txt in bodies.items():
        base = funcs[fn]["shift"]
        for ln in txt.splitlines():
            m = re.match(r"^\s*\+([0-9A-F]+)\s+\[in_r3(?:\+(\d+))?\] = 0x(8[23][0-9A-F]{6})  \(u32\)", ln)
            if not m:
                continue
            vt, off = int(m.group(3), 16), int(m.group(2) or 0)
            if off == 0:
                cls.setdefault(fn, vt)
            if vt not in fam["vts"]:
                cnt[(vt, base + off)] += 1
                who.setdefault((vt, base + off), (fn, m.group(1)))
    known_vts = {r[0] for r in db.execute("select vt from vtables")}
    cands = sorted({vt for vt, _ in cnt})[:60]
    units_funcs = {r[0] for r in ro("units.s1.db").execute("select func from units")}
    vt_slots(db, cands)
    out = {}
    for (vt, sh) in sorted(cnt, key=lambda k: (-cnt[k], k)):
        sl = [f for _, f in sorted(SLOTS.get(vt, {}).items())]
        if len(out) >= cap or vt in out or not sl or not all(f in units_funcs for f in sl[:2]):
            continue
        # a table that runs into (or ends just before) a real vtable is the table in front of it, not a vtable
        real = known_vts | set(fam["vts"])
        if any(vt < v2 <= vt + 32 for v2 in real | set(cands)):
            continue
        fn, hh = who[(vt, sh)]
        c = cls.get(fn)
        if sh == funcs[fn]["shift"]:
            out[vt] = (sh, "class vt at this+%d (stored by %s +%s)" % (sh, fn, hh))
        else:
            out[vt] = (sh, "secondary vt %08X at this+%d of class %s (stored by %s +%s)" % (vt, sh, "%08X" % c if c else "?", fn, hh))
    return out


CALLEE = re.compile(r"(?:call#\w+|tail)\s+(sub_[0-9A-F]+)\(r3=in_r3(?:([+-])(\d+))?[,)]")


def callee_rounds(funcs, shifts):
    for rnd in (1, 2):
        bodies = load_bodies(list(funcs))
        new = {}
        for fn, txt in bodies.items():
            base = funcs[fn]["shift"]
            for m in CALLEE.finditer(txt):
                d = int(m.group(3) or 0) * (-1 if m.group(2) == "-" else 1)
                o = base + d
                c = m.group(1)
                if c not in funcs and c not in new and o in shifts:
                    new[c] = (o, fn)
        for c, (o, caller) in new.items():
            if len(funcs) >= FUNC_MAX:
                break
            funcs[c] = {"roles": ["callee of %s (round %d)" % (caller[4:], rnd)], "shift": o}
    return load_bodies(list(funcs))


# ---------------------------------------------------------------- the per-field analysis
RX3 = re.compile(r"\bin_r3(?:([+-])(\d+))?(?![0-9\w])")
VCALLS = re.compile(r"(?:vcall#\w+|tail)\s+\*\(\[\[in_r3\+(\d+)\]\+(\d+)\]\)")




def norm_body(txt, shift):
    """the listing's body lines (after the header), in_r3 rewritten OBJECT-relative: in_r3+N"""
    lines = txt.splitlines()
    i0 = next((i for i, l in enumerate(lines) if l.startswith("@")), len(lines))

    def f(m):
        d = int(m.group(2) or 0) * (-1 if m.group(1) == "-" else 1)
        o = shift + d
        return "in_r3+%d" % o if o >= 0 else "in_r3%d" % o
    return [RX3.sub(f, l) for l in lines[i0:]]




def callee_of(line):
    m = re.search(r"\b(sub_[0-9A-F]+)\(", line)
    if m:
        return m.group(1)
    m = re.search(r"\*\(\[\[(?:in_r3|ret#[0-9A-F]+)\+(\d+)\]\+(\d+)\]\)", line)
    if m:
        return "vcall[%s:+%s]" % (m.group(1), m.group(2))
    return "?"


def skips(lines, i, target):
    items = []
    for ln in lines[i + 1:i + 16]:
        s = ln.strip()
        if target and s.startswith(target):
            break
        m = re.search(r"(?:call#\w+|tail)\s+(sub_[0-9A-F]+)", s)
        if m:
            items.append(m.group(1)[4:])
        elif "vcall" in s:
            items.append(callee_of(s))
        else:
            m = STORE.match(re.sub(r"^\+[0-9A-F]+\s+", "", s))
            if m:
                items.append("st[%s]" % m.group(1).replace("in_r3", "t"))
        if len(items) >= 4:
            break
    return ",".join(items) if items else "(nothing named)"




def analyse(lines, fn, B, add, vptrs):
    """uses of the object whose base token is B ('in_r3' normalised, or 'ret#HH') in one function; add(off,cat,text,fn,hh)"""
    TOK = re.compile(r"\[%s\+(\d+)\]" % re.escape(B))
    DEREF = re.compile(r"\[\[%s\+(\d+)\]\+(\d+)\]" % re.escape(B))
    if B != "in_r3":
        lines = [l.replace("[%s]" % B, "[%s+0]" % B) for l in lines]
    for i, raw in enumerate(lines):
        if B + "+" not in raw:
            continue
        m = PFX.match(raw)
        hh = m.group(1) if m else None
        body = m.group(2) if m else raw.strip()
        cm = CMT.search(raw)
        if hh is None and cm:
            hh = cm.group(1)
        hh = hh or "?"
        for d in DEREF.finditer(body):
            o, k = int(d.group(1)), d.group(2)
            if o in vptrs:
                if B != "in_r3":
                    add(o, "vcall", "vtable slot %d (+%s)" % (int(k) // 4, k), fn, hh)
                continue
            store = body.startswith("[[%s+%d]+%s] =" % (B, o, k))
            add(o, "deref", "%s [ptr+%s]" % ("write through" if store else "read through", k), fn, hh)
        stripped = DEREF.sub("<D>", body)
        refs = [int(x.group(1)) for x in TOK.finditer(stripped)]
        if not refs:
            continue
        st = STORE.match(body)
        if st:
            tgt, rhs = st.group(1), st.group(2)
            tm = re.fullmatch(re.escape(B) + r"\+(\d+)", tgt)
            if tm:
                o = int(tm.group(1))
                rrefs = [int(x) for x in TOK.findall(rhs)]
                g = enclosing(lines, i)
                wg = when_text([], g)
                wg = ("only if " + wg) if wg else None
                ph = phi_values(lines, rhs) if (PHI_ON and re.fullmatch(r"[rf]\d+@[0-9A-F]+", rhs)) else None
                if ph:
                    tgd = targets(lines)
                    for val, blk in ph:
                        bj = next((j for j, b in enumerate(lines) if b.strip().startswith(blk + " ")), None)
                        ec = edge_cond(lines, bj, rhs.split("@")[1], tgd)     # S112 BRANCHES review: the value's own edge into the join
                        w = when_text((enclosing(lines, bj) if bj is not None else []) + ([ec] if ec else []), g)
                        if ec is False:     # before, the source block's path alone (a skip edge's value read as unconditional)
                            w = "%s(the edge from %s into the join is not read)" % (w + " " if w else "", blk)
                        isc = bool(CONST.match(val))
                        STATS["phi_const" if isc else "phi_expr"] += 1
                        STATS["when"] += 1 if w else 0
                        add(o, "wconst" if isc else "wexpr", val[:60], fn, hh, w)
                    continue
                STATS["when"] += 1 if wg else 0
                if CONST.match(rhs):
                    add(o, "wconst", rhs, fn, hh, wg)
                elif TOK.fullmatch(rhs):
                    s2 = int(TOK.fullmatch(rhs).group(1))
                    add(o, "copyfrom", "from +%d" % s2, fn, hh, wg)
                    add(s2, "copyto", "to +%d" % o, fn, hh)
                elif re.fullmatch(r"in_r\d+", rhs):
                    add(o, "warg", "from arg %s" % rhs[3:], fn, hh, wg)
                elif "ret#" in rhs and not rrefs:
                    add(o, "wret", "from call result", fn, hh, wg)
                else:
                    add(o, "wexpr", rhs[:60], fn, hh, wg)
                    for r in rrefs:
                        if r != o:
                            add(r, "inexpr", "stored via expr into +%d" % o, fn, hh)
            else:
                for r in set(refs):
                    kind = "direct" if TOK.fullmatch(rhs) else "in expr"
                    add(r, "storeother", "into [%s] (%s)" % (tr(tgt)[:34], kind), fn, hh)
            continue
        if re.match(r"\s*(\+[0-9A-F]+\s+)?(if|\} while|while|switch)\b", raw) or "switch" in raw or "jump" in raw:
            mm = re.search(r"(if|while|switch)\s*\((.*?)\)\s*(\{|return|goto|//|$)", body)
            cond = mm.group(2) if mm else body[:60]
            kind = "state" if ("switch" in raw or "jump" in raw) else "gate"
            # S112 BRANCHES review (polarity, read against the asm): the body of `if (C) {` RUNS when C (the branch past it is on !C);
            # before, the row said "C -> skips: <body>", the opposite. An inline `if (C) goto @T` jumps when C.
            tg = re.search(r"(skips to|else) (@[0-9A-F]+)", raw)
            gm = re.search(r"\)\s*goto (@[0-9A-F]{8})( \(loop back\))?", body)
            eff = ""
            if tg and kind == "gate":
                eff = " -> runs: %s" % skips(lines, i, tg.group(2))
                if tg.group(1) == "else":       # the else part: from its `} else {` line to the join
                    n = _ind(raw)
                    k = next((j for j in range(i + 1, len(lines)) if _ind(lines[j]) == n and lines[j].strip() == "} else {"), None)
                    end = next((lines[j] for j in range(k + 1, len(lines)) if _ind(lines[j]) == n and lines[j].strip().startswith("}")), "") if k is not None else ""
                    jm = re.search(r"join (@[0-9A-F]{8})", end)
                    if k is not None and jm:
                        eff += "; else runs: %s" % skips(lines, k, jm.group(1))
            elif gm and kind == "gate":
                eff = " -> goto %s%s" % (gm.group(1), " (loop back)" if gm.group(2) else "")
            elif kind == "gate" and re.search(r"\)\s*(return|tail)\b", body):
                eff = " -> returns"
            for r in set(refs):
                add(r, kind, tr(cond)[:56] + eff, fn, hh)
            continue
        if re.search(r"(call#|vcall#|tail)", body):
            callee = callee_of(body)
            am = re.search(r"\((r3=.*)\)\s*$", body)
            seen = set()
            for a in (split_args(am.group(1)) if am else []):
                mm = re.match(r"([rf]\d+)=(.*)$", a)
                if not mm:
                    continue
                reg, ex = mm.groups()
                for r in TOK.findall(ex):
                    direct = TOK.fullmatch(ex) is not None
                    add(int(r), "arg", "%s of %s%s" % (reg, callee, "" if direct else " (in expr)"), fn, hh)
                    seen.add(int(r))
            for r in set(refs) - seen:
                add(r, "other", "in call line %s" % callee, fn, hh)
            continue
        if re.search(r"\breturn\b", body):
            for r in set(refs):
                add(r, "ret", "returned", fn, hh)
            continue
        lm = re.match(r"^[rf]\d+(@\w+)? = (\w+) \[%s\+(\d+)\]$" % re.escape(B), body)
        if lm:
            if int(lm.group(3)) not in vptrs:
                add(int(lm.group(3)), "load", lm.group(2), fn, hh)
            continue
        for r in set(refs):
            add(r, "other", tr(body)[:64], fn, hh)


ORDER = [("wconst", "written with constants"), ("warg", "written from an argument"), ("wret", "written from a call result"),
         ("wexpr", "written from an expression"), ("copyfrom", "copied from"), ("copyto", "copied to"),
         ("arg", "passed as an argument"), ("deref", "dereferenced"), ("vcall", "virtual call through it"),
         ("gate", "tested before a branch"), ("state", "switched on / jump table"), ("storeother", "stored into another object's field"),
         ("inexpr", "used in an expression stored elsewhere"), ("ret", "returned"), ("other", "other"), ("index", "field index only")]
CAP = 5


def field_lines(fields, title):
    """fields: {off: [(cat,text,fn,hh)]} -> sheet lines + json fields"""
    out, copyonly, jf = [], [], []
    nreal = 0
    body = []
    for off in sorted(fields):
        us = fields[off]
        cats = defaultdict(list)
        for c, t, fn, hh, w in us:
            cats[c].append((t + ((" " + (w if w.startswith("only if") else "when " + w)) if w else ""), fn, hh))
        jf.append({"off": off, "uses": [{"cat": c, "text": tr(t), "fn": fn, "at": hh, "when": w} for c, t, fn, hh, w in us]})
        nfn = len({u[2] for u in us})
        if not [c for c in cats if c not in ("copyfrom", "copyto", "load")]:
            copyonly.append("+%d: loads/copies only (%s) in %d fn" % (off, "; ".join(t for c in ("copyfrom", "copyto") for t, _, _ in cats.get(c, [])[:3]) or "loads", nfn))
            continue
        nreal += 1
        nw = sum(len(cats[c]) for c in cats if c.startswith("w") or c == "copyfrom")
        body.append("+%d (0x%X)  loads %d, writes %d, fns %d" % (off, off, len(cats.get("load", [])), nw, nfn))
        for c, label in ORDER:
            if c in cats:
                g = defaultdict(list)
                for t, fn, hh in cats[c]:
                    g[tr(t)[:62]].append("%s+%s" % (fn[4:], hh))
                ent = []
                for t, locs in g.items():
                    u = list(dict.fromkeys(locs))
                    ent.append("%s @ %s%s" % (t, ", ".join(u[:2]), " (+%d)" % (len(u) - 2) if len(u) > 2 else ""))
                body.append("  %s: %s%s" % (label, " | ".join(ent[:CAP]), " | (+%d more patterns)" % (len(ent) - CAP) if len(ent) > CAP else ""))
    out.append("== %s: FIELDS WITH USES (%d) ==" % (title, nreal))
    out += body
    if copyonly:
        out.append("-- fields with no use beyond loads / copies (%d) --" % len(copyonly))
        out += copyonly
    return out, jf


# ---------------------------------------------------------------- the model
def build(args, fetched=True, phi=True, secondary=True):
    global PHI_ON, SEC_ON
    PHI_ON, SEC_ON = phi, secondary
    for k in STATS:
        STATS[k] = 0
    t0 = time.time()
    fam = build_family(args)
    shifts = {0} | {i["shift"] for i in fam["vts"].values()}
    funcs = collect_functions(fam)
    bodies = callee_rounds(funcs, shifts)
    db = ro("fields.s2.db")
    for rnd in ((1, 2) if SEC_ON else ()):          # a secondary's own ctor may store further ones: once more
        extra = stored_vts(fam, funcs, bodies, db, 16 if rnd == 1 else 8)
        if not extra:
            break
        STATS["secondary"] += len(extra)
        for vt, (sh, why) in extra.items():
            fam["vts"][vt] = {"shift": sh, "why": why}
            fam["expanded"].append({"vt": "0x%08X" % vt, "why": why})
            for idx, f in sorted(SLOTS[vt].items()):
                d = funcs.setdefault(nm(f), {"roles": [], "shift": sh})
                d["roles"].append("%08X s%d" % (vt, idx))
        shifts = {0} | {i["shift"] for i in fam["vts"].values()}
        bodies = callee_rounds(funcs, shifts)
    vptrs = shifts
    units_funcs = {r[0] for r in ro("units.s1.db").execute("select func from units")}
    typed = fam.get("typed", {})
    self_objs = defaultdict(lambda: defaultdict(list))   # objkey -> off -> uses
    fet = {}                                             # callee -> {"sites": [], "fields": {}}
    vcalls = defaultdict(list)
    fn_info, switches = [], []
    site_key = {}
    for fn in sorted(funcs):
        txt = bodies.get(fn, "")
        shift = funcs[fn]["shift"]
        h = HDR.match(txt.splitlines()[0]) if txt else None
        fn_info.append({"fn": fn, "size": int(h.group(1)) if h else 0, "roles": funcs[fn]["roles"], "base": shift})
        lines = norm_body(txt, shift)
        tv = typed.get(fn)
        okey = "vt:0x%08X" % tv[0] if tv and len(tv) == 1 else "self"
        analyse(lines, fn, "in_r3", lambda o, c, t, f, hh, w=None, k=okey: self_objs[k][o].append((c, t, f, hh, w)), vptrs)
        for i, l in enumerate(lines):
            m = VCALLS.search(l)
            if m:
                pm = PFX.match(l)
                vcalls[(int(m.group(1)), int(m.group(2)))].append("%s+%s" % (fn[4:], pm.group(1) if pm else "?"))
            sm = re.match(r"^\s*\+([0-9A-F]+)\s+switch \((.*?)\) -> (.*)$", l)
            if sm:
                fld = None
                for b in reversed(lines[max(0, i - 20):i]):
                    fm = re.search(r"= \w+ \[in_r3\+(\d+)\]", b)
                    if fm:
                        fld = int(fm.group(1))
                        break
                if fld is None:
                    continue
                cases = {}
                for k, tg in enumerate(sm.group(3).split()):
                    eff = []
                    for j, b in enumerate(lines):
                        if b.strip().startswith(tg + " ") or b.strip() == tg:
                            for b2 in lines[j + 1:j + 14]:
                                if b2.lstrip().startswith("@"):
                                    break
                                mm = re.search(r"(?:call#\w+|tail)\s+(sub_[0-9A-F]+)", b2)
                                if mm:
                                    eff.append(mm.group(1)[4:])
                                elif STORE.match(re.sub(r"^\s*\+[0-9A-F]+\s+", "", b2)):
                                    eff.append("st[%s]" % tr(STORE.match(re.sub(r"^\s*\+[0-9A-F]+\s+", "", b2)).group(1))[:24])
                                if len(eff) >= 3:
                                    break
                            break
                    cases[str(k)] = tg + (" (%s)" % ",".join(eff) if eff else "")
                switches.append({"fn": fn, "at": sm.group(1), "field": fld, "cases": cases})
        if not fetched:
            continue
        rets = {}
        for l in lines:
            for mm in re.finditer(r"\[(?:\[)?ret#([0-9A-F]+)[+\]]", l):
                rets.setdefault(mm.group(1), None)
        for hh in rets:
            key, argtxt = "?", ""
            for l in lines:
                cm = re.match(r"^\s*\+[0-9A-F]+\s+(?:call|vcall)#%s\s+(.*)$" % hh, l)
                if cm:
                    rest = cm.group(1)
                    mm = re.match(r"(sub_[0-9A-F]+)\(", rest)
                    if mm:
                        key = mm.group(1)
                    else:
                        vm = re.match(r"\*\(\[\[in_r3\+(\d+)\]\+(\d+)\]\)", rest)
                        key = "vcall on p+%s slot %d" % (vm.group(1), int(vm.group(2)) // 4) if vm else "indirect call"
                    am = re.search(r"\((r3=.*)\)\s*$", rest)
                    args_ = [a for a in (split_args(am.group(1)) if am else []) if not re.match(r"r10=\[\[", a)]
                    argtxt = ", ".join(tr(a) for a in args_)[:150]
                    break
            g = fet.setdefault(key, {"sites": [], "fields": defaultdict(list)})
            g["sites"].append((fn, hh, argtxt))
            site_key[(fn, hh)] = key
            analyse(lines, fn, "ret#" + hh, lambda o, c, t, f, h2, w=None, g=g: g["fields"][o].append((c, t, f, h2, w)), {0})
    if fetched:
        # cross-check with the field index: roots r:SITE inside a family function
        fset = {int(f[4:], 16): f for f in funcs}
        qs = ",".join(str(a) for a in fset)
        seen = defaultdict(set)
        for f, rw, w, off, rt in db.execute("select r.func, r.rw, r.width, r.off, o.text from rows r join roots o on o.id=r.root where o.text like 'r:%%' and r.func in (%s)" % qs):
            try:
                hh = "%X" % (int(rt[2:], 16) - f)
            except ValueError:
                continue
            k = site_key.get((fset[f], hh))
            if k is None:
                continue
            g = fet[k]
            if off not in g["fields"] and (k, off) not in seen:
                seen[(k, off)].add(1)
                g["fields"][off].append(("index", "index %s of %d bytes (not in the listing parse)" % ("write" if rw == "W" else "read", w), fset[f], hh, None))
    # tables
    vtset = set(fam["vts"]) | {r[0] for r in db.execute("select vt from vtables")}
    consts = defaultdict(set)
    for fn, txt in bodies.items():
        # an address shows as hex (0x82..) or as a decimal base in an indexed read: [(idx << 2) + 2181100928]
        for m in re.finditer(r"\b0x(8[23][0-9A-F]{6})\b|(?<![\w.])(2[12]\d{8})\b", txt):
            a = int(m.group(1), 16) if m.group(1) else int(m.group(2))
            if 0x82000000 <= a <= 0x83FFFFFF and a not in units_funcs and a not in vtset:
                consts[a].add(fn)
    addrs = sorted(consts, key=lambda a: (-len(consts[a]), a))[:TABLE_ADDR_MAX]
    addrs.sort()
    words = qmulti(["words 0x%08X 64" % a for a in addrs])
    tables = []
    allvts = sorted(fam["vts"])
    slotmap = defaultdict(list)
    vt_slots(db, allvts)
    for vt in allvts:
        for idx, f in SLOTS[vt].items():
            slotmap[idx].append((vt, f))
    pending = []
    for a, txt in zip(addrs, words):
        ws = [(int(m.group(1), 16), int(m.group(2), 16)) for m in re.finditer(r"^0x([0-9A-F]{8}): 0x([0-9A-F]{8})", txt, re.M)]
        if sum(1 for _, w in ws if w in units_funcs) < 2:
            continue
        rows, cur, curad = [], [], []
        tail, end, start = 0, a, a
        for ad, w in ws:
            if rows and ad in vtset:
                break
            if w in units_funcs:
                if not cur and any(r["words"] for r in rows):
                    tail += 1
                    if tail >= 3:
                        rows = rows[:-2]
                        break
                else:
                    tail = 0
                if not rows and len(cur) > 3:      # data before the first pointer is another block: keep only the 2 words next to it
                    cur, curad = cur[-2:], curad[-2:]
                if not rows:
                    ptr0 = ad
                    start = curad[0] if curad else ad      # the table's real start: row 0's first word
                rows.append({"i": len(rows), "words": cur, "fn": nm(w), "slots": []})
                end = ad
                cur, curad = [], []
            else:
                cur.append("0x%X" % w)
                curad.append(ad)
        if len(rows) >= 3:       # row 0 carries only as many leading words as the later rows do (the usual width)
            wl = [len(r["words"]) for r in rows[1:]]
            wd = max(set(wl), key=wl.count)
            if len(rows[0]["words"]) > wd:
                rows[0]["words"] = rows[0]["words"][len(rows[0]["words"]) - wd:] if wd else []
            start = ptr0 - 4 * len(rows[0]["words"])
        if len(rows) >= 2:
            if pending and a <= pending[-1][2]:    # a read base inside the table above is the same table
                pending[-1][4].append(a)
            else:
                pending.append([start, rows, end, a, [a]])
    handler = load_bodies(sorted({r["fn"] for _, rows, _e, _a, _b in pending for r in rows}))
    for a, rows, _e, a0_, bases in pending:
        for r in rows:
            sl = {}
            for m in re.finditer(r"(?:vcall#\w+|tail)\s+\*\(\[\[(in_r\d+)(?:[+-]\d+)?\]\+(\d+)\]\)", handler.get(r["fn"], "")):
                k = int(m.group(2))
                if k % 4 == 0:
                    sl.setdefault(k // 4, [m.group(1)])
            for k in sorted(sl):
                r["slots"].append({"slot": k, "resolved": [{"vt": "0x%08X" % vt, "fn": nm(f)} for vt, f in slotmap.get(k, [])]})
        tables.append({"addr": "0x%08X" % a, "read_at": ["0x%08X" % b for b in bases], "read_by": sorted(set().union(*[consts[b] for b in bases])), "rows": rows})
    fam_out = {"input": fam["input"], "classes": fam["classes"], "vts": [{"vt": "0x%08X" % v, "shift": i["shift"], "why": i["why"], "slots_src": SLOT_SRC.get(v, "")} for v, i in sorted(fam["vts"].items())],
               "expanded": fam["expanded"], "counts": {"functions": len(funcs), "tables": len(tables)}}
    objects = []
    sheet_objs = []
    for k in sorted(self_objs, key=lambda x: (x != "self", x)):
        ls, jf = field_lines(self_objs[k], "OBJECT %s (offsets relative to the object; a mixin function is shifted)" % k)
        objects.append({"obj": k, "fields": jf})
        sheet_objs.append(ls)
    fblocks = []
    for key in sorted(fet, key=lambda k: -len(fet[k]["sites"])):
        g = fet[key]
        if not g["fields"]:
            continue
        ls, jf = field_lines(g["fields"], "OBJECT RETURNED BY %s" % key)
        sites = defaultdict(list)
        for fn, hh, at in g["sites"]:
            sites[at].append("%s+%s" % (fn[4:], hh))
        top = sorted(sites.items(), key=lambda kv: -len(kv[1]))
        ls.insert(1, "called at %d site(s); arguments (r4.. = what selects the object) and where:" % len(g["sites"]))
        for k, (at, where) in enumerate(top[:14]):
            ls.insert(2 + k, "  site args [%s] @ %s%s" % (at, ", ".join(where[:3]), " (+%d)" % (len(where) - 3) if len(where) > 3 else ""))
        if len(top) > 14:
            ls.insert(16, "  (+%d more argument patterns)" % (len(top) - 14))
        objects.append({"obj": "ret:%s" % key, "fields": jf})
        fblocks.append(ls)
    return {"fam": fam_out, "functions": fn_info, "objects": objects, "tables": tables, "switches": switches,
            "vcalls": {"%d:+%d" % k: v for k, v in sorted(vcalls.items())}, "sheet_objs": sheet_objs, "fetched": fblocks,
            "slotmap": slotmap, "vts": fam["vts"], "stats": dict(STATS), "secs": time.time() - t0, "nfetched_sites": sum(len(g["sites"]) for g in fet.values())}


def problems(m):
    p = []
    if not m["fetched"]:
        p.append("no OBJECT RETURNED BY block")
    if not any(s["resolved"] for t in m["tables"] for r in t["rows"] for s in r["slots"]):
        p.append("no table block whose rows resolve slots through the family's vtables")
    return p


# ---------------------------------------------------------------- the sheet text
def render(m, title):
    fam = m["fam"]
    head = ["FIELD SHEET: %s" % title,
            "Generated mechanically from blind `q decomp` / `q words` listings and the field index. No meaning is given to any field.",
            "Offsets are OBJECT-relative: a function whose this is a mixin is shifted by the mixin offset. Use locations read FUNCTION+HH (the listing's own hex offset).",
            "Family vtables (%d):" % len(fam["vts"])]
    for v in fam["vts"]:
        head.append("  %s shift %d: %s [slots from %s]" % (v["vt"], v["shift"], v["why"], v["slots_src"]))
    blocks = []
    fl = ["== FUNCTIONS (%d) ==  addr [size] shift roles" % len(m["functions"])]
    for f in m["functions"]:
        rs = "; ".join(f["roles"][:2]) + (" (+%d)" % (len(f["roles"]) - 2) if len(f["roles"]) > 2 else "")
        fl.append("%s [%d] +%d %s" % (f["fn"][4:], f["size"], f["base"], rs))
    blocks.append(fl)
    blocks += m["sheet_objs"]
    blocks += m["fetched"]
    if m["vcalls"]:
        vl = ["== VIRTUAL CALLS ON THIS (object+offset : vtable slot -> function, resolved through the family's vtables) =="]
        for k, who in m["vcalls"].items():
            o, s = k.split(":+")
            res = defaultdict(list)
            for vt, f in m["slotmap"].get(int(s) // 4, []):
                if m["vts"][vt]["shift"] == int(o):
                    res[nm(f)[4:]].append("%08X" % vt)
            rs = "; ".join("%s [%s%s]" % (f, ",".join(v[:3]), " +%d" % (len(v) - 3) if len(v) > 3 else "") for f, v in list(res.items())[:6]) or "(no vtable of the family at this offset)"
            vl.append("p+%s slot %d (+%s) <- %s: %s" % (o, int(s) // 4, s, ", ".join(who[:3]) + (" (+%d)" % (len(who) - 3) if len(who) > 3 else ""), rs))
        blocks.append(vl)
    for t in m["tables"]:
        tl = ["== TABLE %s  (read at %s) read by %s%s ==" % (t["addr"], " ".join(x[2:] for x in t["read_at"]), ", ".join(f[4:] for f in t["read_by"][:4]), " (+%d)" % (len(t["read_by"]) - 4) if len(t["read_by"]) > 4 else "")]
        for r in t["rows"][:40]:
            sl = []
            for s in r["slots"]:
                g = defaultdict(list)
                for x in s["resolved"]:
                    g[x["fn"][4:]].append(x["vt"][2:])
                sl.append("slot %d -> %s" % (s["slot"], "/".join("%s[%s%s]" % (f, ",".join(v[:2]), "+%d" % (len(v) - 2) if len(v) > 2 else "") for f, v in list(g.items())[:16]) or "(unresolved)"))
            tl.append("  row %d: words %s -> %s%s" % (r["i"], "[%s]" % " ".join(r["words"]) if r["words"] else "[]", r["fn"][4:], ("  vcalls: " + "; ".join(sl)) if sl else ""))
        blocks.append(tl)
    if m["switches"]:
        sw = ["== SWITCHES on a field (jump-table index -> target (first effects)) =="]
        for s in m["switches"]:
            sw.append("%s+%s on p+%d: %s" % (s["fn"][4:], s["at"], s["field"], "; ".join("%s=%s" % (k, v) for k, v in list(s["cases"].items())[:12])))
        blocks.append(sw)
    return head, blocks


def split_parts(head, blocks, limit):
    hb = len("\n".join(head)) + 40
    parts, cur, size = [], [], hb
    for b in blocks:
        bs = len("\n".join(b)) + 2
        if cur and size + bs > limit:
            parts.append(cur)
            cur, size = [], hb
        cur.append(b)
        size += bs
    if cur:
        parts.append(cur)
    return parts


def write_out(m, title, outdir, name, limit):
    os.makedirs(outdir, exist_ok=True)
    head, blocks = render(m, title)
    parts = split_parts(head, blocks, limit)
    paths, total = [], 0
    for i, p in enumerate(parts):
        txt = "\n".join(head + ([] if len(parts) == 1 else ["(part %d of %d)" % (i + 1, len(parts))]) + [""] + [l for b in p for l in b + [""]]) + "\n"
        path = os.path.join(outdir, "%s.txt" % name if len(parts) == 1 else "%s_%d.txt" % (name, i + 1))
        open(path, "w", encoding="utf-8").write(txt)
        paths.append(path)
        total += len(txt.encode())
    js = {"family": m["fam"], "functions": m["functions"], "objects": m["objects"], "tables": m["tables"], "switches": m["switches"], "vcalls": m["vcalls"]}
    jp = os.path.join(outdir, "%s.json" % name)
    json.dump(js, open(jp, "w", encoding="utf-8"), indent=1)
    return paths, jp, total


# S112 BRANCHES review (polarity): one row per branch-line shape, read against the asm. `if (C) {   // skips to` = the branch PAST the
# body is on !C (sub_8276E7B0 +34 `beq cr6` past the body of `if (ret#28 != 0)`; sub_833D37B0 +E4 `beq` past the body of
# `if ([p+1520] != 0)`), so the body RUNS when C; an inline `if (C) goto @T` jumps when C (sub_8296FF10 +44 `beq`, listing `ret#3C == 0`).
GATE_FIX = """@82000000  [listing :1]
  +4  r11 = u32 [in_r3+8]
if ([in_r3+8] != 0) {   // +8, skips to @82000020
  @82000010  [listing :2]
    +10  call#10 sub_82000100(r3=in_r3)
}
@82000020  [listing :3]
if ([in_r3+12] == 5) {   // +24, else @82000040
  @82000030  [listing :4]
    +30  call#30 sub_82000200(r3=in_r3)
} else {
  @82000040  [listing :5]
    +40  call#40 sub_82000300(r3=in_r3)
}   // join @82000050
@82000050  [listing :6]
  +50  if ([in_r3+16] == 0) goto @82000070
@82000060  [listing :7]
  +60  call#60 sub_82000400(r3=in_r3)
@82000070  [listing :8]
  +70  call#70 sub_82000500(r3=in_r3)
  +74  if ([in_r3+20] != 0) goto @82000070 (loop back)
  +78  if ([in_r3+24] != 0) return r3=1
  +7C  call#7C sub_82000600(r3=in_r3)
if ([ret#7C] != 0) {   // +80, skips to @82000090
  @82000088  [listing :9]
    +88  [ret#7C+4] = 1  (u32)
}
@82000090  [listing :10]
  +8C  r11 = u32 [in_r3+28]
if ([in_r3+28] <=u 5) {   // +90, skips to @820000B0
  @820000A0  [listing :11]
    +A0  call#A0 sub_82000700(r3=in_r3)
}
@820000B0  [listing :12]
  r10@820000B0 = one of: @820000A0 7, @82000090 9
  +B0  [in_r3+40] = r10@820000B0  (u32)
  +B4  r11 = u32 [in_r3+44]
if ([in_r3+44] <=u 9) {   // +B8, skips to @820000D0
  @820000C0  [listing :13]
    +C0  if ([in_r3+52] == 0) goto @820000D4
}
@820000D0  [listing :14]
@820000D4  [listing :15]
  r9@820000D4 = one of: @820000C0 3, @820000B0 4
  +D4  [in_r3+48] = r9@820000D4  (u32)
  +D8  return r3=0
"""


def gate_selftest():
    """the branch-line shapes against their asm polarity (no index): -> list of failures"""
    lines = GATE_FIX.splitlines()
    got = []

    def add(o, c, t, f, hh, w=None):
        got.append((o, c, tr(t), hh, w))
    analyse(lines, "sub_82000000", "in_r3", add, {0})
    analyse(lines, "sub_82000000", "ret#7C", add, set())
    gates = {(o, hh): t for o, c, t, hh, w in got if c == "gate"}
    want = {(8, "8"): "[p+8] != 0 -> runs: 82000100",
            (12, "24"): "[p+12] == 5 -> runs: 82000200; else runs: 82000300",
            (16, "50"): "[p+16] == 0 -> goto @82000070",
            (20, "74"): "[p+20] != 0 -> goto @82000070 (loop back)",
            (24, "78"): "[p+24] != 0 -> returns",
            (0, "80"): "[obj+0] != 0 -> runs: st[obj+4]",
            (28, "90"): "[p+28] <=u 5 -> runs: 82000700"}
    fails = ["gate +%d at +%s: %r, want %r" % (k[0], k[1], gates.get(k), v) for k, v in want.items() if gates.get(k) != v]
    vals = {(o, t): w for o, c, t, hh, w in got if c == "wconst"}
    for k, v in {(40, "7"): "([p+28] <=u 5)", (40, "9"): "!([p+28] <=u 5)"}.items():
        if vals.get(k) != v:
            fails.append("phi store +%d = %s: when %r, want %r (the value's own edge into the join)" % (k[0], k[1], vals.get(k), v))
    for v in ("3", "4"):    # the shape of sub_82BBAA50 +B4: each value may cross the empty join @820000D0, which other lines branch to
        if "not read" not in (vals.get((48, v)) or ""):
            fails.append("phi store +48 = %s: when %r, want its edge into the join marked not read" % (v, vals.get((48, v))))
    return fails


def main():
    ap = argparse.ArgumentParser(description="mechanical field sheet of one class family")
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--screen")
    g.add_argument("--vt", nargs="+")
    g.add_argument("--unit", type=int)
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "s112", "fieldsheet"))
    ap.add_argument("--max-bytes", type=int, default=85000)
    ap.add_argument("--name")
    ap.add_argument("--no-fetched", action="store_true", help="switch the fetched-object step off (the selftest's planted twin)")
    ap.add_argument("--check", action="store_true", help="exit 1 when the sheet lacks a fetched-object block or a table that resolves slots")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--selftest-gates", action="store_true", help="only the branch-line polarity rows (no index, < 1 s)")
    a = ap.parse_args()
    t0 = time.time()
    if a.selftest or a.selftest_gates:
        gf = gate_selftest()
        for f in gf:
            print("FAIL " + f)
        print("selftest branch-line polarity: %s" % ("FAILED %d" % len(gf) if gf else "ok (7 gate shapes, 4 phi edges)"))
        if gf or a.selftest_gates:
            return 1 if gf else 0
        a.screen = "threads"
        off = build(a, fetched=False)
        po = problems(off)
        on = build(a, fetched=True)
        pn = problems(on)
        print("selftest fetched-object step OFF: exit %d, missing: %s" % (1 if po else 0, "; ".join(po) or "(nothing)"))
        print("selftest fetched-object step ON : exit %d, missing: %s" % (1 if pn else 0, "; ".join(pn) or "(nothing)"))
        nophi = build(a, fetched=True, phi=False)
        pp = [] if nophi["stats"]["phi_const"] + nophi["stats"]["phi_expr"] else ["no `when` on any phi store"]
        pp_on = [] if on["stats"]["phi_const"] else ["no `when` on any phi store"]
        print("selftest phi resolution OFF: exit %d, missing: %s" % (1 if pp else 0, "; ".join(pp) or "(nothing)"))
        print("selftest phi resolution ON : exit %d, missing: %s (stats %s)" % (1 if pp_on else 0, "; ".join(pp_on) or "(nothing)", on["stats"]))
        nosec = build(a, secondary=False)
        ps = [] if nosec["stats"]["secondary"] else ["no secondary vtable"]
        ps_on = [] if on["stats"]["secondary"] else ["no secondary vtable"]
        print("selftest secondary-vtable step OFF: exit %d, missing: %s" % (1 if ps else 0, "; ".join(ps) or "(nothing)"))
        print("selftest secondary-vtable step ON : exit %d, missing: %s (%d found)" % (1 if ps_on else 0, "; ".join(ps_on) or "(nothing)", on["stats"]["secondary"]))
        ok = bool(po) and any("OBJECT RETURNED" in x for x in po) and not pn and bool(pp) and not pp_on and bool(ps) and not ps_on
        print("selftest %s (%.1f s)" % ("PASS: both twins are detected off and clean on" if ok else "FAIL", time.time() - t0))
        return 0 if ok else 1
    if not (a.screen or a.vt or a.unit is not None):
        ap.error("one of --screen / --vt / --unit")
    m = build(a, fetched=not a.no_fetched)
    title = ("screen %s" % a.screen) if a.screen else ("vtables %s" % " ".join(a.vt)) if a.vt else "unit %d" % a.unit
    name = a.name or ("fieldsheet_%s" % (a.screen if a.screen else "unit%d" % a.unit if a.unit is not None else "vt_" + a.vt[0].replace("0x", "").replace(":", "_")))
    paths, jp, total = write_out(m, title, a.out, name, a.max_bytes)
    p = problems(m)
    print("wrote %s (+%d more part(s)) and %s: %d bytes, %d functions, %d objects (%d fetched blocks over %d call sites), %d tables, %d switches, stores with `when` %d (phi values: %d const, %d expr), %.1f s%s" % (
        paths[0], len(paths) - 1, jp, total, len(m["functions"]), len(m["objects"]), len(m["fetched"]), m["nfetched_sites"], len(m["tables"]), len(m["switches"]), m["stats"]["when"], m["stats"]["phi_const"], m["stats"]["phi_expr"],
        time.time() - t0, ("; MISSING: " + "; ".join(p)) if p else ""))
    return 1 if (a.check and p) else 0


if __name__ == "__main__":
    sys.exit(main())
