r"""run_read's ROUTE VALUES section (S111 TOOLBATCH1): the values a route printed with `log_state NAME` and the guest memory watch's lines (`watch ADDR ...`), so a route lane
never greps the log for them (S111 MC_RUNS did).

The lines (src\input_script.h Op::kLogState; src\guest_watch.h):
  [wwe2k14][input] line N: state NAME = 0xHEX (DEC) (frame F)              one per `log_state` step (an `assert_state` prints `assert_state ... ok`, not this)
  [wwe2k14][watch] slot S: watching guest 0xADDR (LEN bytes, MODE) ...      the arm line of each watch
  [wwe2k14][watch] hit #K 0xADDR/LEN OLD -> NEW frame F by sub_X+0xOFF ...   each logged hit
  [wwe2k14][watch] periodic summary ...                                     the rate-limited summary
  [wwe2k14][watch] armed ...                                                 (any other watch line is kept as it is; the three boilerplate lines are not: output folder,
                                                                             map symbols, note: / `is physical memory`)
Nothing here decides the exit code. Used by run_read.py (feed / render / json); `--selftest` runs the planted twins."""
import re
import sys

STATE = re.compile(r"\[wwe2k14\]\[input\] line (\d+): state (\S+) = (0x[0-9A-Fa-f]+)(?: \(([^)]*)\))? \(frame (\d+)\)")
WATCH = re.compile(r"\[wwe2k14\]\[watch\] (.*)$")
WATCH_BOILER = re.compile(r"^(?:output folder|\d+ map symbols|note:|0x[0-9A-Fa-f]+ is physical memory)")
KEEP_STATES = 4000
KEEP_WATCH = 2000
SHOW_STATES = 60
SHOW_WATCH = 24


def new():
    return {"states": [], "states_n": 0, "watch": [], "watch_n": 0}


def feed(R, line, ln):
    """One log line into the section's facts R (new())."""
    if "[wwe2k14][input] line " in line and ": state " in line:
        m = STATE.search(line)
        if m:
            R["states_n"] += 1
            if len(R["states"]) < KEEP_STATES:
                R["states"].append({"line_no": ln, "script_line": int(m.group(1)), "name": m.group(2), "hex": m.group(3), "value": m.group(4), "frame": int(m.group(5))})
        return
    if "[wwe2k14][watch] " in line:
        m = WATCH.search(line)
        if m and not WATCH_BOILER.match(m.group(1)):
            R["watch_n"] += 1
            if len(R["watch"]) < KEEP_WATCH:
                R["watch"].append({"line_no": ln, "text": m.group(1).strip()})


def render(R, full):
    """-> [lines] of the section."""
    o = ["ROUTE VALUES (the route's `log_state` values and the memory watch's lines: no grep of the log needed; never the exit code)"]
    n = R["states_n"]
    if n:
        rows = R["states"] if full else R["states"][:SHOW_STATES]
        o.append("  log_state: %d value(s)" % n)
        for s in rows:
            o.append("    frame %d, script line %d: %s = %s%s [log line %d]" % (s["frame"], s["script_line"], s["name"], s["hex"], " (%s)" % s["value"] if s["value"] else "", s["line_no"]))
        if n > len(rows):
            o.append("    ... %d more (--full lists up to %d; --json carries them)" % (n - len(rows), KEEP_STATES))
    else:
        o.append("  log_state: none (the route had no `log_state` step)")
    n = R["watch_n"]
    if n:
        rows = R["watch"] if full else R["watch"][:SHOW_WATCH]
        o.append("  watch: %d line(s)" % n)
        for w in rows:
            o.append("    %s [log line %d]" % (w["text"] if full else w["text"][:230], w["line_no"]))
        if n > len(rows):
            o.append("    ... %d more (--full lists up to %d; --json carries them)" % (n - len(rows), KEEP_WATCH))
    else:
        o.append("  watch: none (no `[wwe2k14][watch]` hit / slot / summary line: no `watch` step ran)")
    return o


def selftest():
    bad = []
    R = new()
    L = "[2026-11-28 18:02:38.632] [info] [core] [t4104] "
    feed(R, L + "[wwe2k14][input] line 97: state match_clock = 0x00000081 (129) (frame 3876)", 5)
    feed(R, L + "[wwe2k14][input] line 98: state 0x83924744>4 = 0x00000000 (0) (frame 3267)", 6)
    feed(R, L + "[wwe2k14][input] line 99: assert_state menu 1 ok (0x00000001 (1), frame 1)", 7)
    feed(R, L + "[wwe2k14][input]   state seq = 0x839400F8>0>48 (size 4): current sequence id", 8)
    feed(R, L + "[wwe2k14][watch] hit #2 0xAEA00794/4 0xAB96BA20 -> 0x00000000 frame 3035 by sub_827E67C0+0x641 (thread 1)", 9)
    feed(R, L + "[wwe2k14][watch] slot 0: watching guest 0xAEA00744 (4 bytes, any write) host 0x1aea00744", 10)
    feed(R, L + "[wwe2k14][watch] output folder X", 11)
    feed(R, L + "[wwe2k14][watch] 0xAEA00744 is physical memory: GPU writes", 12)
    if R["states_n"] != 2 or [s["name"] for s in R["states"]] != ["match_clock", "0x83924744>4"] or R["states"][0]["frame"] != 3876 or R["states"][0]["value"] != "129":
        bad.append("log_state rows: %s" % R["states"])
    if R["watch_n"] != 2 or not R["watch"][0]["text"].startswith("hit #2"):
        bad.append("watch rows (the boilerplate lines must not count): %s" % R["watch"])
    txt = "\n".join(render(R, False))
    if "match_clock = 0x00000081 (129)" not in txt or "hit #2 0xAEA00794/4" not in txt:
        bad.append("render: %s" % txt)
    if "none" not in "\n".join(render(new(), False)):
        bad.append("an empty section must say none")
    for b in bad:
        print("FAIL selftest: " + b)
    print("run_read_route selftest: %s" % ("FAIL" if bad else "ok"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(selftest() if "--selftest" in sys.argv else 2)
