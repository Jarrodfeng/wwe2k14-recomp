// S105 A10 offline test of src/thread_cpu.h (the [perf][threads] line, the launcher's "threads:" line and the report's Threads section).
// entry: wwe2k14::thread_cpu::Meter::Step / Format / ParseLine / Section (the path perf_mem.h Emit and share_report.h Build run, in that order:
//        two readings -> Compute -> Format -> the log line -> ParseLine of that line -> Summarize -> Section)
// Pure cases on synthetic /proc text (no game, no load: nothing here spins), the planted twins, and one live reading of this process whose own
// sleeping thread must read under 1 %. Build + run: tools\tests\thread_cpu_test.ps1.
#include "thread_cpu.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <tuple>

#if defined(_WIN32)
#include "thread_cpu_win.h"
#endif

using namespace wwe2k14::thread_cpu;
static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FAIL %s: ", #c); std::printf(__VA_ARGS__); std::printf("\n"); } else { std::printf("ok   %s\n", #c); } } while (0)

static std::string StatText(int tid, const char* comm, unsigned long long utime, unsigned long long stime) {
  char b[512];
  std::snprintf(b, sizeof(b), "%d (%s) S 1 1 0 0 -1 4194560 100 0 5 0 %llu %llu 0 0 20 0 60 0 1234 100000 200 18446744073709551615 0 0\n", tid, comm,
                utime, stime);
  return b;
}

static Snapshot Snap(double hz, std::initializer_list<std::tuple<int, const char*, unsigned long long, long long>> ts) {
  Snapshot s;
  s.hz = hz;
  for (const auto& [tid, name, ticks, ctx] : ts) {
    Raw r;
    r.name = name, r.ticks = ticks, r.ctx = ctx;
    s.t[tid] = r;
  }
  return s;
}

int main() {
  // 1. ParseStat: a comm with spaces and a ')' (the parse starts after the LAST ')').
  {
    std::string name;
    uint64_t ticks = 0;
    CHECK(ParseStat(StatText(29210, "SDLThread", 700, 300).c_str(), name, ticks) && name == "SDLThread" && ticks == 1000, "ticks=%llu", (unsigned long long)ticks);
    CHECK(ParseStat(StatText(7, "Owner timing (F) x", 40, 2).c_str(), name, ticks) && name == "Owner timing (F) x" && ticks == 42, "name=%s", name.c_str());
    // Planted twin: a parser that stops at the FIRST ')' reads the wrong fields from this text; ours must still give utime + stime.
    CHECK(ParseStat(StatText(8, "a) S 9 (b", 5, 5).c_str(), name, ticks) && ticks == 10, "name=%s ticks=%llu", name.c_str(), (unsigned long long)ticks);
    CHECK(!ParseStat("garbage", name, ticks), "garbage must not parse");
    CHECK(!ParseStat("12 (x)", name, ticks), "a cut line must not parse");
  }
  // 2. ParseStatus: voluntary + nonvoluntary (the one is a suffix of the other).
  {
    int64_t ctx = -1;
    const char* status = "Name:\tSDLThread\nvoluntary_ctxt_switches:\t1000\nnonvoluntary_ctxt_switches:\t24\n";
    CHECK(ParseStatus(status, ctx) && ctx == 1024, "ctx=%lld", (long long)ctx);
    CHECK(!ParseStatus("Name:\tx\n", ctx), "no switch lines");
  }
  // 2b. S105 A10 review F1: a real /proc status file is ~1.3 KB and the switch counters are its LAST lines. One short read (the first build:
  // fread into 1024 bytes) never saw them. ReadProcFile reads to EOF.
  {
    std::string status = "Name:\tSDLThread\nUmask:\t0077\nState:\tS (sleeping)\nTgid:\t29000\nPid:\t29210\n";
    while (status.size() < 1200) status += "Groups:\t1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30\n";
    status += "voluntary_ctxt_switches:\t1000\nnonvoluntary_ctxt_switches:\t24\n";
    CHECK(status.size() > 1100, "status is %zu bytes", status.size());
    char shortbuf[1024];
    std::snprintf(shortbuf, sizeof(shortbuf), "%s", status.c_str());
    int64_t cx = -1;
    CHECK(!ParseStatus(shortbuf, cx), "planted fault: a 1 KB cut loses the counters (the old read)");
    const char* path = "thread_cpu_test_status.tmp";
    if (FILE* f = std::fopen(path, "wb")) { std::fwrite(status.data(), 1, status.size(), f); std::fclose(f); }
    char buf[4096];
    const size_t n = ReadProcFile(path, buf, sizeof(buf));
    CHECK(n == status.size() && ParseStatus(buf, cx) && cx == 1024, "ReadProcFile n=%zu ctx=%lld", n, (long long)cx);
    std::remove(path);
    CHECK(ReadProcFile("no_such_file.tmp", buf, sizeof(buf)) == 0, "missing file");
  }
  // 2c. review F5: a reused tid (same name, new start time) has no baseline.
  {
    std::string name;
    uint64_t ticks = 0, start = 0;
    CHECK(ParseStat(StatText(1, "x", 1, 2).c_str(), name, ticks, &start) && start == 1234, "start=%llu", (unsigned long long)start);
    Snapshot p = Snap(100.0, {{1, "SDLThread", 1000, 0}}), c = Snap(100.0, {{1, "SDLThread", 9000, 0}});
    p.t[1].start = 10, c.t[1].start = 10;
    CHECK(Compute(p, c, 10.0, 1.0).top.size() == 1, "same thread");
    c.t[1].start = 99;
    CHECK(Compute(p, c, 10.0, 1.0).top.empty(), "a reused tid is a new thread: no baseline this window");
  }
  // 3. Compute + Format: the planted twin is a thread with +10 s x hz of CPU in a 10 s window: it must print 100 % and be flagged SATURATED.
  const double hz = 100.0;
  const Snapshot a = Snap(hz, {{1, "SDLThread", 1000, 100}, {2, "idle", 50, 10}, {3, "poller", 10, 100}, {4, "leaves", 5, 5}, {6, "XThreadE67A8480", 0, 0}});
  const Snapshot b = Snap(hz, {{1, "SDLThread", 2000, 2100}, {2, "idle", 52, 14}, {3, "poller", 20, 10100}, {5, "newcomer", 900, 3}, {6, "XThreadE67A8480", 520, 12}});
  const Window w = Compute(a, b, 10.0, 22.2);
  CHECK(w.top.size() == 3, "top=%zu", w.top.size());
  CHECK(w.top.size() == 3 && w.top[0].name == "SDLThread" && w.top[0].tid == 1 && std::abs(w.top[0].pct - 100.0) < 1e-9, "planted spinner pct=%.2f", w.top.empty() ? -1.0 : w.top[0].pct);
  CHECK(w.top.size() == 3 && std::abs(w.top[0].wakes - 200.0) < 1e-9, "wakes=%.1f", w.top.empty() ? -1.0 : w.top[0].wakes);
  CHECK(w.top.size() == 3 && w.top[1].name == "XThreadE67A8480" && std::abs(w.top[1].pct - 52.0) < 1e-9, "second");
  // the 1 ms poller: 1 % CPU but 1000 wakes/s stays listed; "idle" (0.2 %, 0.4 wakes/s) is summed into the rest; a new thread has no baseline.
  CHECK(w.top.size() == 3 && w.top[2].name == "poller" && std::abs(w.top[2].wakes - 1000.0) < 1e-9, "poller kept for its wakes");
  CHECK(w.rest_n == 1 && std::abs(w.rest_pct - 0.2) < 1e-9, "rest_n=%d rest=%.3f", w.rest_n, w.rest_pct);
  CHECK(std::abs(w.proc - 153.2) < 1e-6 && w.threads == 5, "proc=%.3f threads=%d", w.proc, w.threads);
  const std::string text = Format(w);
  std::printf("%s\n", text.c_str());
  CHECK(text.find("SDLThread#1 100.0% w=200/s") != std::string::npos, "format");
  // The idle twin must NOT be called a spinner, and Meter's first call is only the baseline.
  {
    Meter m;
    Window mw;
    CHECK(!m.Step(a, 100.0, 12.2, mw), "first call = baseline only");
    CHECK(m.Step(b, 110.0, 22.2, mw) && mw.top.size() == 3, "second call gives the window");
  }
  // 4. The report side: ParseLine reads Format's own text back (both markers), Summarize flags 2 windows in a row at >= 90 %, Section prints it.
  {
    Window back;
    CHECK(ParseLine(std::string("12:00:01.123 [wwe2k14][perf][threads] ") + text, "[wwe2k14][perf][threads] ", back), "parse back");
    CHECK(back.top.size() == 3 && back.top[0].name == "SDLThread" && back.top[0].tid == 1 && std::abs(back.top[0].pct - 100.0) < 0.05 &&
              std::abs(back.top[0].wakes - 200.0) < 0.5 && back.rest_n == 1 && back.threads == 5,
          "parsed fields");
    CHECK(!ParseLine("[wwe2k14][perf][mem] t=1 s", "[wwe2k14][perf][threads] ", back), "another line is not a threads line");
    Window with_comma;  // a comm with spaces and parentheses must survive the round trip
    const Snapshot c = Snap(hz, {{9, "Owner timing (F", 0, 0}});
    const Snapshot d = Snap(hz, {{9, "Owner timing (F", 400, 50}});
    with_comma = Compute(c, d, 10.0, 1.0);
    Window rt;
    CHECK(ParseLine("  48.260 threads: " + Format(with_comma), "threads: ", rt) && rt.top.size() == 1 && rt.top[0].name == "Owner timing (F" && rt.top[0].tid == 9,
          "launcher line round trip");

    std::vector<Window> spin2 = {back, back}, spin1 = {back}, once_then_idle;
    spin2[1].t = 32.2;
    CHECK(Summarize(spin2)[0].saturated && Summarize(spin2)[0].key == "SDLThread#1", "planted twin: 100 %% twice in a row is SATURATED");
    CHECK(!Summarize(spin1)[0].saturated, "one hot window is not");
    Window idle_w = back;
    idle_w.top[0].pct = 3.0;
    once_then_idle = {back, idle_w, back};  // hot, cool, hot: never two in a row
    CHECK(!Summarize(once_then_idle)[0].saturated, "hot / cool / hot is not SATURATED");
    Window idle_only = back;
    for (Row& r : idle_only.top) r.pct = 2.0;
    CHECK(!Summarize({idle_only, idle_only})[0].saturated, "an idle twin (2 %%) is not flagged");
    const std::string sec = Section(spin2, {});
    std::printf("%s", sec.c_str());
    CHECK(sec.find("SATURATED (game): SDLThread#1") != std::string::npos, "section names the saturated thread");
    CHECK(sec.find("launcher: no thread lines in this log") != std::string::npos, "an empty log says so");
    CHECK(Section({idle_only, idle_only}, {}).find("SATURATED") == std::string::npos, "no SATURATED for the idle twin");
    // S115 SPINLABEL: a CPU share is never called a spin; with no work census the line says it cannot tell; with one (rdr_host's [host][cpu]) the census stands beside it.
    CHECK(sec.find("SPINNING") == std::string::npos, "nothing is called a spin from its CPU share alone");
    CHECK(sec.find("real work or a busy wait") != std::string::npos, "without a work census the line says it cannot tell");
    const std::string sec_w = Section(spin2, {}, {{"SDLThread", "build 3.47 + record 8.05 + render+present 6.37 ms a presented frame, 96 % of the wall time in that work"}});
    std::printf("%s", sec_w.c_str());
    CHECK(sec_w.find("SATURATED (game): SDLThread#1 at up to 100% of a core, 2 windows in a row by t=32 s, wakes up to 200/s; its own work census: build 3.47") != std::string::npos,
          "a saturated thread with a work census shows it");
    std::string hc;
    double hb = -2;
    CHECK(ParseHostCpu("12:00:01.1 [host][cpu] last 600 presented frames, per presented frame: build 3.47 ms record 8.05 ms render+present 6.37 ms; work 96 % of the window's wall time; memo calls 1.0", hc, hb) &&
              std::abs(hb - 96.0) < 1e-9 && hc == "build 3.47 + record 8.05 + render+present 6.37 ms a presented frame, 96 % of the wall time in that work",
          "the [host][cpu] line with its work share");
    CHECK(ParseHostCpu("[host][cpu] last 600 presented frames, per presented frame: build 3.47 ms record 8.05 ms render+present 6.37 ms; memo calls 1.0 record reads 0.10", hc, hb) && hb < 0 &&
              hc.find("%") == std::string::npos,
          "an older line has no work share");
    CHECK(!ParseHostCpu("[host] frames 600", hc, hb), "another line is not the census");
    CHECK(sec.find("most wakes: poller#3 at 1000/s") != std::string::npos, "the polled-wait thread is named");
  }
  // 4b. S115 SCHEDWAIT: the run-queue wait (schedstat field 2). A planted schedstat with a known wait gives the right share in the line, the parse
  // back and the report; a damaged schedstat gives "?" (never a number); a platform that does not read it (Windows) prints no rq at all.
  {
    int64_t wn = -1;
    CHECK(ParseSchedstat("123456789 2500000000 77\n", wn) && wn == 2500000000LL, "wait_ns=%lld", (long long)wn);
    CHECK(ParseSchedstat("40000000 0 12\n", wn) && wn == 0, "a thread that ran and never waited reads 0");
    wn = -1;
    // fs/proc/base.c proc_pid_schedstat prints "0 0 0" when the kernel keeps no sched_info (sched_info_on() false): not a measured 0.
    CHECK(!ParseSchedstat("0 0 0\n", wn) && wn == -1, "the kernel's 'not kept' text is refused, never a 0 %% wait");
    CHECK(!ParseSchedstat("", wn) && wn == -1, "empty");
    CHECK(!ParseSchedstat("garbage\n", wn) && wn == -1, "garbage");
    CHECK(!ParseSchedstat("123456789 25000", wn) && wn == -1, "a cut file (two fields)");
    CHECK(!ParseSchedstat("123456789 -5 77\n", wn) && wn == -1, "a negative wait");
    CHECK(!ParseSchedstat("123456789 2500x000 77\n", wn) && wn == -1, "a damaged number");
    CHECK(!ParseSchedstat("1 2 3 4\n", wn) && wn == -1, "four fields is not the format");

    // Planted twin: thread 1 waits 2.5 s of a 10 s window (25 %); thread 2's schedstat was damaged (wait_ns -1) in the second reading.
    Snapshot p, c;
    p.hz = c.hz = 100.0, p.has_wait = c.has_wait = true;
    auto put = [](Snapshot& s, int tid, const char* name, unsigned long long ticks, long long wait) {
      Raw r;
      r.name = name, r.ticks = ticks, r.ctx = 0, r.wait_ns = wait;
      s.t[tid] = r;
    };
    int64_t w1 = -1, w2 = -1, wbad = -1;
    CHECK(ParseSchedstat("5000000000 1000000000 10\n", w1) && ParseSchedstat("10100000000 3500000000 40\n", w2), "planted readings parse");
    CHECK(!ParseSchedstat("10100000000 35000000??\n", wbad), "planted damage refused");
    put(p, 1, "XThreadA45F8480", 1000, w1), put(c, 1, "XThreadA45F8480", 1510, w2);
    put(p, 2, "rdr_host", 0, 7), put(c, 2, "rdr_host", 480, wbad);
    const Window sw = Compute(p, c, 10.0, 40.0);
    CHECK(sw.top.size() == 2 && sw.top[0].tid == 1 && std::abs(sw.top[0].wait - 25.0) < 1e-9 && !sw.top[0].wait_bad, "wait share %.3f",
          sw.top.empty() ? -1.0 : sw.top[0].wait);
    CHECK(sw.top.size() == 2 && sw.top[1].tid == 2 && sw.top[1].wait < 0 && sw.top[1].wait_bad, "damaged -> unknown, not a number");
    const std::string st = Format(sw);
    std::printf("%s\n", st.c_str());
    CHECK(st.find("XThreadA45F8480#1 51.0% w=0/s rq=25.0%") != std::string::npos, "the line carries rq=25.0%%");
    CHECK(st.find("rdr_host#2 48.0% w=0/s rq=?") != std::string::npos, "the damaged one reads rq=?");
    // A counter that went back (never in a sane kernel) is "?" too.
    Snapshot back_c = c;
    back_c.t[1].wait_ns = 10;
    CHECK(Compute(p, back_c, 10.0, 40.0).top[0].wait_bad, "a counter that went back is ?");
    // Windows: has_wait false -> no rq token at all, even with readings in the rows.
    Snapshot pw = p, cw = c;
    pw.has_wait = cw.has_wait = false;
    const std::string wt = Format(Compute(pw, cw, 10.0, 40.0));
    CHECK(wt.find("rq=") == std::string::npos, "the PC line has no rq: %s", wt.c_str());

    Window b1, b2;
    CHECK(ParseLine("1.0 [wwe2k14][perf][threads] " + st, "[wwe2k14][perf][threads] ", b1) && b1.top.size() == 2 &&
              std::abs(b1.top[0].wait - 25.0) < 0.05 && std::abs(b1.top[0].pct - 51.0) < 0.05 && std::abs(b1.top[0].wakes) < 0.5 &&
              b1.top[1].wait_bad && b1.top[1].wait < 0 && b1.top[1].name == "rdr_host",
          "parse back rq");
    // A second window: thread 1 at 35 %, thread 2 now readable at 4 % -> mean 30 / highest 35; thread 2 mean 4 with 1 window unreadable.
    b2 = b1;
    b2.t = 50.0, b2.top[0].wait = 35.0, b2.top[1].wait = 4.0, b2.top[1].wait_bad = false;
    const std::string sec_q = Section({b1, b2}, {});
    std::printf("%s", sec_q.c_str());
    CHECK(sec_q.find("XThreadA45F8480#1: highest 51.0%, mean 51.0% over 2 windows listed, wakes up to 0/s, waiting for a core mean 30.0%, highest 35.0%\n") != std::string::npos,
          "report: mean and highest wait share");
    CHECK(sec_q.find("rdr_host#2: highest 48.0%, mean 48.0% over 2 windows listed, wakes up to 0/s, waiting for a core mean 4.0%, highest 4.0% (1 windows unreadable)") != std::string::npos,
          "report: an unreadable window is counted, not averaged in");
    CHECK(Section({b1}, {}).find("rdr_host#2: highest 48.0%, mean 48.0% over 1 windows listed, wakes up to 0/s, waiting for a core ?\n") != std::string::npos,
          "report: only unreadable windows read ?");
    // An older log (no rq tokens): no wait text at all.
    Window old;
    CHECK(ParseLine("[wwe2k14][perf][threads] " + text, "[wwe2k14][perf][threads] ", old) && old.top.size() == 3 && old.top[0].wait < 0 && !old.top[0].wait_bad &&
              Section({old}, {}).find("waiting for a core") == std::string::npos,
          "an older log (no rq) has no wait text");
  }
  // 5. Live: this process's own readings. A thread that only sleeps must read under 1 % (and nothing here spins).
  {
#if defined(_WIN32)
    Meter m;
    Window lw;
    std::atomic<int32_t> sleeper_tid{0};
    std::atomic<bool> stop{false};
    std::thread sleeper([&] {
      sleeper_tid = int32_t(GetCurrentThreadId());
      while (!stop.load()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    StepNow(m, 0, lw);
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    const bool got = StepNow(m, 0.6, lw);
    stop = true;
    sleeper.join();
    double pct = -1;
    for (const Row& r : lw.top) if (r.tid == sleeper_tid.load()) pct = r.pct;
    CHECK(got && lw.threads >= 2, "live window threads=%d", lw.threads);
    CHECK(pct < 1.0, "the sleeping thread reads %.2f %% (not listed = under 1 %%)", pct);
    CHECK(lw.proc < 100.0, "proc=%.1f%%", lw.proc);
#else
    const Snapshot live = TakeSnapshot();
    CHECK(!live.t.empty(), "this process has threads in /proc");
#endif
  }
  std::printf(g_fail ? "FAILED %d\n" : "all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
