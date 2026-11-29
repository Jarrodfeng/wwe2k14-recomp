#!/usr/bin/env python3
"""intake.py - turn a player's "Report a problem" zip into a first-pass page (S111 REPORTIN, tooling plan item 3). Read only, 0 game runs.

  py -I tools\\report\\intake.py ZIP_OR_FOLDER [--out DIR]

What the zip holds (from the code that writes it):
  PC    src\\launcher\\app\\report.inc MakeReport: about.txt (version, PC basics, last exit, games), wwe2k14_NNN.log (condensed), flight_NNN.txt,
        findings.txt, perf_report_*.txt, benchmark_results.*, launcher_settings.json (json(Settings), src\\launcher\\launcher_core.h to_json),
        launcher_messages.txt (the launcher's last messages), update_log.txt, note.txt, captures\\*.
  phone src\\launcher_mobile\\mobile_main.cpp ShareZip: report.txt (src\\launcher_mobile\\share_report.h), the game log (+ oldest part), frames_NNN.csv,
        startup.txt, last_game_exit.txt, launcher.log, launcher_settings.json, phone.txt, findings.txt (+ precompile_progress.json if a person adds it).
The zip is untrusted data: it is unpacked (names checked, sizes capped) into <out>\\unpacked and only READ (text, json); nothing in it is run.
Output: <out>\\intake.md (default out\\reports\\<name>\\intake.md): facts, then "First leads", each naming the log line / setting it rests on.
Every number is read from the files; nothing is judged beyond the lead rules in leads().
"""
# entry: main
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LOGRE = re.compile(r"^wwe2k14_(\d+)\.log$")
MAX_FILE = 600 << 20      # one unpacked file
MAX_TOTAL = 2 << 30       # the whole zip
NOISE_KEYS = {"page", "mods_tab", "titles_view", "trons_view", "trons_sort", "trons_sort_desc", "window_w", "window_h", "first_run_done",
              "game_exe", "mods_dir", "game_data_dir", "user_data_dir", "dlss_dir", "dlc_dir", "settings_version", "low_start_done",
              "scenario", "quick_ids", "participants", "replay_name", "harness_route"}
# a short vocabulary of symptom words: the term -> the regex looked for in KNOWN_ISSUES rows (and in the player's note)
SYMPTOMS = {
    "black screen": r"black screen|black frame|\bblack\b",
    "freeze": r"freez|froze|frozen|hang|stuck",
    "crash": r"crash",
    "flicker": r"flicker",
    "blank": r"blank|coloured blocks|garbled",
    "stutter": r"stutter|hitch|choppy|\bpause",
    "shader": r"shader|preparing|pipeline",
    "missing": r"missing|not drawn|invisible",
    "silent": r"silent|no sound|music",
    "loading": r"loading screen|stays up",
}
PRECOMPILE_MEANING = {
    "done": "ended normally: the pipelines were made",
    "timeout": "the game's own clock ran out before it finished (the launcher stamps it failed and does not retry until the key changes)",
    "failed": "the game stopped without an end marker (it died): see its log for a crash / device lost",
    "cancelled": "the player left the app during it: no stamp is written, so the next PLAY starts it again",
    "deadline": "the activity's 15 minute wall clock ended it",
}


# ------------------------------------------------------------------------------------------------ unpack
def unpack(zpath, dest):
    """-> (root folder, notes). Refuses nothing silently: a skipped entry is a note."""
    notes = []
    if os.path.isdir(dest):
        shutil.rmtree(dest)
    os.makedirs(dest)
    total = 0
    with zipfile.ZipFile(zpath) as z:
        for zi in z.infolist():
            name = zi.filename.replace("\\", "/")
            if zi.is_dir():
                continue
            parts = [p for p in name.split("/") if p not in ("", ".")]
            if not parts or ".." in parts or re.match(r"^[A-Za-z]:", parts[0]) or name.startswith("/"):
                notes.append("skipped entry with an unsafe name: %r" % zi.filename)
                continue
            if zi.file_size > MAX_FILE or total + zi.file_size > MAX_TOTAL:
                notes.append("skipped %s: too big (%d bytes)" % (name, zi.file_size))
                continue
            target = os.path.join(dest, *parts)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with z.open(zi) as src, open(target, "wb") as out:
                shutil.copyfileobj(src, out)
            total += zi.file_size
    return dest, notes


def walk(root):
    out = []
    for d, _dirs, files in os.walk(root):
        for f in files:
            out.append(os.path.join(d, f))
    return sorted(out)


def rel(root, p):
    return os.path.relpath(p, root).replace("\\", "/")


def read_text(p, cap=8 << 20):
    try:
        with open(p, "rb") as f:
            return f.read(cap).decode("utf-8", "replace")
    except OSError:
        return ""


def find(files, name):
    for p in files:
        if os.path.basename(p).lower() == name.lower():
            return p
    return None


# ------------------------------------------------------------------------------------------------ settings vs defaults
def split_top(s):
    out, cur, q = [], "", False
    for ch in s:
        if ch == '"':
            q = not q
        if ch == "," and not q:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    out.append(cur)
    return out


def literal(v):
    v = v.strip()
    if v in ("true", "false"):
        return v == "true"
    if re.fullmatch(r"-?\d+", v):
        return int(v)
    if re.fullmatch(r"-?\d*\.\d+f?", v):
        return float(v.rstrip("f"))
    m = re.fullmatch(r'"(.*)"', v)
    if m:
        return m.group(1)
    return None  # an expression: not comparable


def parse_defaults(path):
    """The member defaults of `struct Settings {` in a launcher header: name -> value (only literal ones; a bare std::string is "")."""
    text = read_text(path, 4 << 20)
    m = re.search(r"^struct Settings \{", text, re.M)
    if not m:
        return {}
    body = text[m.end():]
    end = re.search(r"^\};", body, re.M)
    body = body[:end.start()] if end else body
    out = {}
    for line in body.splitlines():
        line = re.sub(r"//.*$", "", line).strip()
        mm = re.match(r"^(?:std::string|bool|int|float|double|uint\d+_t|int\d+_t|size_t)\s+(.+);$", line)
        if not mm:
            continue
        is_str = line.startswith("std::string")
        for part in split_top(mm.group(1)):
            part = part.strip()
            nm = re.match(r"^(\w+)\s*(?:=\s*(.+))?$", part)
            if not nm:
                continue
            if nm.group(2) is None:
                out[nm.group(1)] = "" if is_str else 0
            else:
                lit = literal(nm.group(2))
                if lit is not None:
                    out[nm.group(1)] = lit
    return out


def settings_diff(settings, defaults):
    """-> (rows [(key, default, player's)], noise count)."""
    rows, noise = [], 0
    for k in sorted(settings):
        if k not in defaults:
            continue
        a, b = defaults[k], settings[k]
        if isinstance(a, bool) != isinstance(b, bool) and not isinstance(b, (int, float)):
            pass
        same = (a == b) and (isinstance(a, bool) == isinstance(b, bool))
        if same:
            continue
        if k in NOISE_KEYS:
            noise += 1
        else:
            rows.append((k, a, b))
    return rows, noise


# ------------------------------------------------------------------------------------------------ logs
def run_read_box_text(be, line_no=None):
    """S111 EVENTID: one printable row of a msgbox bus event, formatted by tools\\bench\\run_read.py (the one formatter)."""
    import importlib.util
    spec = importlib.util.spec_from_file_location("run_read_fmt", os.path.join(ROOT, "tools", "bench", "run_read.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.box_text(be, line_no)


def run_read(log):
    """tools\\bench\\run_read.py LOG --json: its facts (whatever its exit: 1 = a PROBLEM is normal here). None when it could not read."""
    exe = os.path.join(ROOT, "tools", "bench", "run_read.py")
    try:
        r = subprocess.run([sys.executable, "-I", exe, log, "--json", "--allow-unfinished"], capture_output=True, text=True, timeout=600)
    except (OSError, subprocess.TimeoutExpired) as e:
        return None, str(e)
    if r.returncode == 2:
        return None, (r.stderr or "").strip()[:200]
    try:
        return json.loads(r.stdout), ""
    except ValueError:
        return None, "run_read printed no json"


def grep_first(text, pat):
    m = re.search(pat, text, re.M)
    return m.group(1).strip() if m else ""


# ------------------------------------------------------------------------------------------------ the facts
def gather(root, files):
    F = {"platform": "unknown", "notes": [], "about": [], "report": [], "logs": [], "settings": None, "settings_rows": [], "settings_noise": 0,
         "settings_src": "", "replays": [], "precompile": {}, "saves": [], "save_text": "", "flights": [], "note_text": "", "device": "",
         "exit_reason": "", "crash": "", "last_exit": ""}
    about, report = find(files, "about.txt"), find(files, "report.txt")
    F["platform"] = "phone" if report and not about else "PC" if about else ("phone" if find(files, "phone.txt") else "unknown")
    if about:
        t = read_text(about)
        head = t.split("Games in this report")[0]
        F["about"] = [l.rstrip() for l in head.splitlines() if l.strip()][:40]
        F["last_exit"] = grep_first(t, r"^Last game exit:\s*(.+)$")
        F["version"] = grep_first(t, r"^Version:\s*(.+)$")
        F["device_lost_about"] = "device lost" in t
    if report:
        t = read_text(report)
        keys = ("Launcher:", "Game log:", "Phone:", "Kernel:", "GPU driver loaded:", "Quality tier:", "Safe mode:", "Last failure:",
                "Android's exit reason:", "CRASH:")
        F["report"] = [l.rstrip() for l in t.splitlines() if l.startswith(keys) or l.startswith(("SoC", "CPU", "RAM", "Cores"))][:30]
        F["version"] = grep_first(t, r"^Launcher:\s*(.+)$")
        F["exit_reason"] = grep_first(t, r"^Android's exit reason:\s*(.+)$")
        F["crash"] = grep_first(t, r"^(CRASH: .+)$")
    note = find(files, "note.txt")
    if note:
        F["note_text"] = read_text(note, 1 << 16).strip()
    # logs
    for p in files:
        if LOGRE.match(os.path.basename(p)):
            facts, err = run_read(p)
            F["logs"].append({"name": os.path.basename(p), "path": p, "facts": facts, "err": err})
            if facts and not F["device"]:
                F["device"] = grep_first(read_text(p, 64 << 20), r"\[rdr\] device: (.+)$")
    F["logs"].sort(key=lambda L: int(LOGRE.match(L["name"]).group(1)))
    F["flights"] = [os.path.basename(p) for p in files if re.match(r"^flight_\d+\.txt$", os.path.basename(p))]
    # settings
    sp = find(files, "launcher_settings.json")
    if sp:
        try:
            s = json.loads(read_text(sp, 1 << 20))
            F["settings"] = s if isinstance(s, dict) else None
        except ValueError:
            F["settings"] = None
        hdr = "src/launcher_mobile/mobile_settings.h" if F["platform"] == "phone" else "src/launcher/launcher_core.h"
        F["settings_src"] = hdr
        defaults = parse_defaults(os.path.join(ROOT, *hdr.split("/")))
        if F["settings"] is not None and defaults:
            F["settings_rows"], F["settings_noise"] = settings_diff(F["settings"], defaults)
        F["settings_defaults_found"] = len(defaults)
    # replays (the text header only)
    for p in files:
        if p.lower().endswith(".rec"):
            seed, name, flags, n = "", "", [], 0
            with open(p, "rb") as f:
                for raw in f:
                    n += 1
                    if n > 400:
                        break
                    line = raw.decode("utf-8", "replace").strip()
                    if line.startswith("seed "):
                        seed = line[5:].strip()
                    elif line.startswith("name "):
                        name = line[5:].strip()
                    elif line.startswith("flag "):
                        flags.append(line[5:].strip())
            F["replays"].append({"file": rel(root, p), "name": name, "seed": seed, "flags": flags})
    # precompile
    pc = {"progress": None, "lines": [], "state": "", "state_src": ""}
    pp = find(files, "precompile_progress.json")
    if pp:
        try:
            j = json.loads(read_text(pp, 1 << 16))
            pc["progress"] = j if isinstance(j, dict) else None
        except ValueError:
            pass
    for nm in ("launcher.log", "launcher_messages.txt"):
        lp = find(files, nm)
        if lp:
            for l in read_text(lp).splitlines():
                if "precompile" in l.lower() or "shader" in l.lower() and "compil" in l.lower():
                    pc["lines"].append((nm, l.strip()[:220]))
    for nm in [L["name"] for L in F["logs"]]:
        t = read_text(next(L["path"] for L in F["logs"] if L["name"] == nm), 64 << 20)
        for l in t.splitlines():
            if "[wwe2k14][precompile]" in l or "stored pipelines of the new renderer" in l:
                pc["lines"].append((nm, l[l.find("["):][:220]))
    for nm, l in pc["lines"]:
        m = re.search(r'precompile: ended with "(\w+)"', l)
        if m:
            pc["state"], pc["state_src"] = m.group(1), "%s: %s" % (nm, l)
    if not pc["state"] and pc["progress"] and pc["progress"].get("state"):
        pc["state"], pc["state_src"] = str(pc["progress"]["state"]), "precompile_progress.json"
    if not pc["state"]:
        for nm, l in pc["lines"]:
            if "no end after" in l:
                pc["state"], pc["state_src"] = "deadline", "%s: %s" % (nm, l)
            elif "[wwe2k14][precompile] done" in l:
                pc["state"], pc["state_src"] = "done", "%s: %s" % (nm, l)
            elif "TIMEOUT" in l and "[precompile]" in l:
                pc["state"], pc["state_src"] = "timeout", "%s: %s" % (nm, l)
    F["precompile"] = pc
    # saves
    F["saves"] = [rel(root, p) for p in files if re.search(r"(?i)savedata|\.sav$|userdata|save_?game", os.path.basename(p))]
    sd = [p for p in files if os.path.basename(p).lower() == "savedata.dat"]
    verb = os.path.exists(os.path.join(ROOT, "tools", "q", "verbs", "save.toml"))
    if sd and verb:
        try:
            r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "q", "q.py"), "save", "all", "--data", os.path.dirname(sd[0])],
                               capture_output=True, text=True, timeout=120, cwd=ROOT)
            F["save_text"] = (r.stdout or r.stderr).strip()
        except (OSError, subprocess.TimeoutExpired) as e:
            F["save_text"] = "q save failed: %s" % e
    elif sd or F["saves"]:
        F["save_text"] = "save decoder not on this tip" if not verb else "(no SaveData.Dat among the save files)"
    return F


# ------------------------------------------------------------------------------------------------ known issues
def known_issue_rows():
    p = os.path.join(ROOT, "docs", "release", "KNOWN_ISSUES.md")
    rows, cur = [], None
    for i, l in enumerate(read_text(p).splitlines(), 1):
        if l.startswith("- "):
            cur = [i, l[2:]]
            rows.append(cur)
        elif cur and l.startswith("  "):
            cur[1] += " " + l.strip()
    return rows


def symptoms_of(F):
    """-> {term: reason}: symptom words the evidence (never the player's grammar alone) raises."""
    s = {}
    for L in F["logs"]:
        f = L["facts"] or {}
        for pr in f.get("problems", []):
            why = "%s line %s: %s" % (L["name"], pr["line_no"], pr["text"][:60])
            if "DEVICE" in pr["text"].upper():
                s.setdefault("black screen", why)
            elif re.search(r"pipeline|shader", pr["text"], re.I):
                s.setdefault("shader", why)   # (any other PROBLEM is a lead of its own, not a KNOWN_ISSUES search word)
            if re.search(r"crash|FATAL", pr["text"], re.I):
                s["crash"] = "%s line %s" % (L["name"], pr["line_no"])
        if f.get("black_total"):
            s.setdefault("black screen", "%s: black frames recorded" % L["name"])
    if F.get("device_lost_about"):
        s["black screen"] = "about.txt: the graphics driver stopped (device lost)"
    if F["crash"]:
        s["crash"] = F["crash"]
    pc = F["precompile"]
    if pc.get("state") and pc["state"] != "done":
        s["shader"] = pc["state_src"]
    for term, rx in SYMPTOMS.items():
        if F["note_text"] and re.search(rx, F["note_text"], re.I):
            s.setdefault(term, "the player's note")
    return s


def issue_matches(F):
    sy = symptoms_of(F)
    plat = [r"phone|android|oppo|adreno|mobile"] if F["platform"] == "phone" else [r"\bpc\b|windows|nvidia|intel|amd|laptop"]
    other = r"\bpc\b|windows" if F["platform"] == "phone" else r"phone|android|adreno"
    hits = []
    for ln, text in known_issue_rows():
        for term in sy:
            if re.search(SYMPTOMS[term], text, re.I):
                has_other = re.search(other, text, re.I) and not re.search(plat[0], text, re.I)
                if has_other:
                    continue
                hits.append((ln, term, text))
                break
    return hits, sy


# ------------------------------------------------------------------------------------------------ leads
def leads(F, hits):
    out = []
    for L in F["logs"]:
        f = L["facts"]
        if not f:
            out.append("%s could not be read by run_read (%s): read it by hand" % (L["name"], L["err"] or "?"))
            continue
        for pr in f.get("problems", []):
            out.append("PROBLEM in %s line %s (x%s): `%s`" % (L["name"], pr["line_no"], pr["count"], pr["text"][:140]))
        for sf in f.get("shortfalls", []):
            out.append("shortfall counter in %s: %s %s (max %s): %s" % (L["name"], sf["tag"], sf["counter"], sf["max"], sf["meaning"]))
        if f.get("black_total"):
            out.append("black frames recorded in %s (`[host] black frames` lines): %s" % (L["name"], json.dumps(f["black_total"])[:160]))
    for fl in F["flights"]:
        out.append("%s: the game wrote a stack dump (loader stall / hang / crash)" % fl)
    if F.get("device_lost_about"):
        out.append("about.txt: the graphics driver stopped (device lost) in a listed game")
    if F["crash"]:
        out.append("report.txt: %s" % F["crash"])
    if F["exit_reason"] and not re.search(r"none|user|normal", F["exit_reason"], re.I):
        out.append("report.txt `Android's exit reason`: %s" % F["exit_reason"])
    if F["last_exit"] and re.search(r"crash|fail|abnormal|0x[cC]0|exception", F["last_exit"]):
        out.append("about.txt `Last game exit`: %s" % F["last_exit"])
    pc = F["precompile"]
    if pc.get("state") and pc["state"] != "done":
        out.append("precompile ended `%s` (%s), from %s" % (pc["state"], PRECOMPILE_MEANING.get(pc["state"], "state not in the table"), pc["state_src"][:160]))
    elif not pc.get("state") and pc["lines"]:
        out.append("precompile started but no end line found (%s)" % pc["lines"][-1][1][:120])
    if F["settings_rows"]:
        out.append("settings that differ from the defaults: %s (launcher_settings.json): try the report's case with the defaults" %
                   ", ".join("%s=%s" % (k, json.dumps(b)) for k, _a, b in F["settings_rows"]))
    for ln, term, text in hits[:5]:
        out.append("KNOWN_ISSUES row %d matches the symptom `%s`: %s" % (ln, term, text[:110]))
    return out


# ------------------------------------------------------------------------------------------------ the page
def render(name, src, F, notes, hits, sy, lead_list):
    o = []
    P = o.append
    P("# Intake: %s" % name)
    P("")
    P("Source: `%s`. Platform: **%s**. Build: %s." % (src, F["platform"], F.get("version") or "(not stated)"))
    P("Device / GPU (the game log's `[rdr] device:` line): %s" % (F["device"] or "not in the logs"))
    for n in notes:
        P("- unpack note: " + n)
    P("")
    P("## First leads")
    P("")
    if lead_list:
        for l in lead_list:
            P("- " + l)
    else:
        P("- none: no PROBLEM, shortfall, black frame, bad exit, unfinished precompile or non-default setting was found")
    P("")
    P("## Player's note")
    P("")
    P(F["note_text"] and ("> " + F["note_text"].replace("\n", "\n> ")) or "(none)")
    P("")
    P("## Platform facts")
    P("")
    P("```")
    for l in (F["about"] if F["platform"] == "PC" else F["report"]) or ["(no about.txt / report.txt in the zip)"]:
        P(l)
    P("```")
    P("")
    P("## Game logs (tools\\bench\\run_read.py)")
    P("")
    if not F["logs"]:
        P("No wwe2k14_NNN.log in the zip.")
    for L in F["logs"]:
        f = L["facts"]
        P("### %s" % L["name"])
        if not f:
            P("run_read could not read it: %s" % L["err"])
            continue
        P("- lines %s, %s .. %s; build: %s" % (f.get("lines"), f.get("ts_first"), f.get("ts_last"), "; ".join(v[:100] for v in f.get("version", [])[:3]) or "no version line"))
        flags = f.get("flags", [])
        by = {}
        for fl in flags:
            by[fl["source"]] = by.get(fl["source"], 0) + 1
        P("- flags: %d (by source: %s)" % (len(flags), ", ".join("%s %d" % kv for kv in sorted(by.items())) or "none"))
        odd = [fl for fl in flags if fl["source"] not in ("default", "runtime")][:15]
        if odd:
            P("- flags not at default: " + ", ".join("%s=%s" % (fl["name"], fl["value"]) for fl in odd))
        r = f.get("renderer") or {}
        P("- renderer: %s" % ("; ".join("%s" % (v[1] if isinstance(v, list) and len(v) > 1 else v)[:100] for k, v in list(r.items())[:3] if k != "census") or "no renderer line"))
        pr = f.get("problems", [])
        P("- PROBLEMS: %s" % ("none" if not pr else ""))
        for p in pr:
            P("  - line %s x%s: `%s`" % (p["line_no"], p["count"], p["text"][:160]))
        P("- error-level groups: %d (every real run has some; not judged)" % len(f.get("error_groups", [])))
        P("- shortfall counters non-zero: %d" % len(f.get("shortfalls", [])))
        boxes = f.get("msgboxes") or []   # S111 EVENTID: which message box (the bus's msgbox line)
        if boxes:
            P("- message boxes (bus lines, %d): " % f.get("msgboxes_total", len(boxes)))
            for be in boxes[:10]:
                P("  - `%s`" % run_read_box_text(be, be.get("line_no")))
        P("- black frames: %s" % (json.dumps(f["black_total"])[:200] if f.get("black_total") else "none"))
    P("")
    P("## Settings against the defaults")
    P("")
    if F["settings"] is None:
        P("No readable launcher_settings.json.")
    else:
        P("Defaults read from `%s` (%d literal members); only keys that differ:" % (F["settings_src"], F.get("settings_defaults_found", 0)))
        P("")
        if F["settings_rows"]:
            P("| key | default | player |")
            P("|---|---|---|")
            for k, a, b in F["settings_rows"]:
                P("| %s | %s | %s |" % (k, json.dumps(a), json.dumps(b)))
        else:
            P("(none)")
        if F["settings_noise"]:
            P("")
            P("(+%d path / window / UI-state keys differ and are not listed.)" % F["settings_noise"])
    P("")
    P("## Replay")
    P("")
    if F["replays"]:
        for r in F["replays"]:
            P("- `%s`: name %s, seed %s, %d flag lines%s" % (r["file"], r["name"] or "?", r["seed"] or "?", len(r["flags"]),
                                                          (": " + ", ".join(r["flags"][:12])) if r["flags"] else ""))
    else:
        P("No .rec file in the zip.")
    P("")
    P("## Precompile")
    P("")
    pc = F["precompile"]
    if pc["state"]:
        P("End state: **%s**: %s (from `%s`). Meanings: docs\\research\\s111\\ANDBLACK.md." % (pc["state"], PRECOMPILE_MEANING.get(pc["state"], "not in the table"), pc["state_src"][:160]))
    else:
        P("No end state found.")
    if pc["progress"]:
        P("precompile_progress.json: " + json.dumps(pc["progress"])[:200])
    for nm, l in pc["lines"][-10:]:
        P("- %s: `%s`" % (nm, l))
    P("")
    P("## Created-content save")
    P("")
    if F["save_text"]:
        P("```")
        P("\n".join(F["save_text"].splitlines()[:60]))
        P("```")
    if F["saves"]:
        P("Save-like files found: " + ", ".join("`%s`" % s for s in F["saves"][:12]))
    if not F["save_text"] and not F["saves"]:
        P("No save file in the zip (the launchers do not pack one).")
    P("")
    P("## KNOWN_ISSUES rows matching the platform and symptom")
    P("")
    P("Symptoms raised by the evidence: %s" % (", ".join("%s (%s)" % (t, r[:60]) for t, r in sy.items()) or "none"))
    if hits:
        for ln, term, text in hits[:8]:
            P("- row %d (%s): %s" % (ln, term, text[:200]))
    else:
        P("- none")
    P("")
    return "\n".join(o)


def main(argv=None):
    ap = argparse.ArgumentParser(description="a player's report zip -> a first-pass intake page")
    ap.add_argument("report", help="the report .zip, or a folder it was unpacked into")
    ap.add_argument("--out", help="output folder (default out\\reports\\<name>)")
    a = ap.parse_args(argv)
    src = os.path.abspath(a.report)
    name = re.sub(r"[^A-Za-z0-9_.-]", "_", os.path.splitext(os.path.basename(src.rstrip("\\/")))[0]) or "report"
    out = os.path.abspath(a.out) if a.out else os.path.join(ROOT, "out", "reports", name)
    os.makedirs(out, exist_ok=True)
    notes = []
    if os.path.isdir(src):
        root = src
    elif zipfile.is_zipfile(src):
        root, notes = unpack(src, os.path.join(out, "unpacked"))
    else:
        print("intake: %s is neither a zip nor a folder" % src, file=sys.stderr)
        return 2
    files = walk(root)
    F = gather(root, files)
    hits, sy = issue_matches(F)
    lead_list = leads(F, hits)
    page = render(name, os.path.basename(src), F, notes, hits, sy, lead_list)
    with open(os.path.join(out, "intake.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write(page)
    print("intake: %s (%d leads)" % (os.path.join(out, "intake.md"), len(lead_list)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
