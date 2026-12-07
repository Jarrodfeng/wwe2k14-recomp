// wwe2k14 - pac load request probe (Session 12, load-time profiling). Default OFF. LOG ONLY.
//
// Why: in the launch loading screen the loader opens one pac every 4 frames exactly (run 843, f2032, 2036, ...),
// whatever the file's size, so the load looks paced rather than busy. This probe times each request from the
// reader's side (docs/systems/file_loading.md "Request" / "Done"):
//   sub_82C37E48 nonblock_reader_request_impl: r3 = reader; copies the path (16 chars) to reader+20 and enqueues it
//       with the completion trampoline sub_82C37C08.
//   sub_82C37C08 nonblock_reader_read_end_trampoline: r3 = data, r4 = size, r5 = reader; calls the reader's
//       ReadEndProcess (vtable slot 2).
//   --wwe2k14_load_probe=true   one line per call of each:
//       "[wwe2k14][load] enq us=T frame=F tid=H reader=0x.. path=P lr=0x.. lr2=0x.."
//       "[wwe2k14][load] done us=T frame=F tid=H reader=0x.. size=N cb_us=D"   (cb_us = time spent in ReadEndProcess)
//   us = host microseconds since the first probe line. lr = the enqueue's guest caller, lr2 = its caller.
// Cost when off: one setting read per call. (S103: the loader stall watch in the sub_82C37070 hook and the newest-file
// record in the sub_82C37E48 hook run with the switch off too; see their comments.)

#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <cstring>
#include <string>
#include <thread>

#include "decode_probe.h"  // Ticks, TicksPerMs, HostTid, GuestPtr
#include "det_loads.h"  // S110 DETLOADS: FastLoaderBudgetApplies
#include "flight_recorder.h"  // FlightDump (loader stall dump, S103)
#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "load_stall.h"
#include "load_watch.h"  // S105 A6W: the loader watch (own thread) and its progress counters
#include "load_watch_dump.h"  // S105 A6W2: the first-fire dump fields (H3 heap statistics, queue, pause gate), worker CPU window
#ifndef _WIN32
#include <sys/syscall.h>
#include <unistd.h>
#include <cstdio>
#endif
#include "thread_name.h"
#include "load_turbo.h"  // g_load_turbo_ingame_window (fast loader scope, Session 15)
#include "scene_live/model_file_note.h"    // S110 SEATREL: ReaderScope (the real read's window for the pac-answer note)
#include "scene_live/safe_guest_pages.h"   // BH3-2: PlausibleGuestPtr

REXCVAR_DECLARE(bool, wwe2k14_load_probe);

REX_EXTERN(__imp__sub_82C37E48);
REX_EXTERN(__imp__sub_82C37C08);
REX_EXTERN(__imp__sub_82C37070);

namespace wwe2k14::load_probe {

using decode_probe::GuestPtr;
using decode_probe::HostTid;
using decode_probe::Ticks;
using decode_probe::TicksPerMs;

inline int64_t Us() {
  static const int64_t t0 = Ticks();
  return int64_t(double(Ticks() - t0) * 1000.0 / TicksPerMs());
}

inline uint32_t Be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

// The caller's own return address, one frame up (same walk as decode_probe.h BpeCall).
inline uint32_t Lr2(PPCContext& ctx, uint8_t* base) {
  const uint32_t sp = ctx.r1.u32;
  if (sp == 0 || (sp & 3) != 0) return 0;
  const uint32_t chain = Be32(GuestPtr(base, sp));
  if (chain <= sp || chain - sp >= (1u << 20) || (chain & 3) != 0) return 0;
  return Be32(GuestPtr(base, chain - 8));
}

inline std::string Path(uint8_t* base, uint32_t reader) {
  std::string s;
  const uint8_t* p = GuestPtr(base, reader + 20);
  for (int i = 0; i < 16 && p[i]; ++i) s.push_back((p[i] >= 32 && p[i] < 127) ? char(p[i]) : '?');
  return s;
}

// State machine (sub_82C37070): current request = [0x839400A4], state = request+104 (1..21, jump table at
// 0x82C37190). Logged when the (request, state) pair changes after a step: how long the previous pair lasted and in
// how many steps (one step per pass of the worker loop, which sleeps 2 ms alertable between passes).
struct StepTrack {
  uint32_t req = 0, state = 0, steps = 0;
  int64_t since_us = 0;
  uint64_t since_frame = 0;
};
inline StepTrack g_step;  // only the CGameWorkerThread steps (under the loader lock)
inline StallWatch g_stall;  // same thread as g_step
inline LastPath g_last_path;  // newest enqueued path (the stall line names it); lock-free, always kept (S103)
inline StallOnce g_stall_once;
inline std::atomic<uint32_t> g_worker_tid{0};  // host tid of the thread that steps the state machine
inline std::atomic<uint32_t> g_worker_guest_tid{0};  // S105 A6W2: the worker's XThread guest thread id (the match key for the guest thread list)
inline std::atomic<uint32_t> g_worker_ktid{0};  // S105 A6W2: the worker's kernel tid (Android: /proc/self/task/<tid>; HostTid is a hash there)

inline bool SafeRead32(uint32_t guest, uint32_t* out);   // defined below
// BH3-2: runs after every worker step (stall watch): table-checked reads, and a request pointer that is low / MMIO / unaligned is not followed.
inline uint32_t ReqState(uint8_t* base, uint32_t* req) {
  (void)base;
  *req = 0;
  uint32_t r = 0, st = 0;
  if (!SafeRead32(0x839400A4u, &r) || !wwe2k14::safe_pages::PlausibleGuestPtr(r, 104)) return 0;
  *req = r;
  return SafeRead32(r + 104, &st) ? st : 0;
}

}  // namespace wwe2k14::load_probe

// hooks: load_probe.hooks.cpp
// Session 15 (A4): name the pac loader's host thread (the only caller of sub_82C37B98: the CGameWorkerThread loop
// sub_82260310) "PacLoader", and (sub-second loads) the thread that runs the read-end completions and their callbacks
// (sub_82C37C08; run 1182: a different host thread, e.g. the arena's 191 ms callback) "PacComplete", so
// --wwe2k14_profile_threads=PacLoader,PacComplete can sample them. Default off.
REXCVAR_DECLARE(bool, wwe2k14_name_loader);

// Worker-loop timing (sub_82260310 game_worker_thread_main calls, per pass: sub_82261FD0(2, 1) = 2 ms alertable
// sleep, sub_82C36090 = work check, sub_82C37B98 = one locked state-machine step, sub_82C2F878(r24) = unknown).
// With the probe on, every call of these on the state-machine thread that takes >= MIN_US is logged with its guest
// caller (the sleep: >= 4 ms; the others: >= 1 ms).
#define WWE2K14_LOAD_TIMED_HOOK(NAME, MIN_US)                                                                          \
  REX_EXTERN(__imp__##NAME);                                                                                     \
  REX_HOOK_RAW(NAME) {                                                                                           \
    if (!REXCVAR_GET(wwe2k14_load_probe)) {                                                                      \
      __imp__##NAME(ctx, base);                                                                                  \
      return;                                                                                                    \
    }                                                                                                            \
    using namespace wwe2k14::load_probe;                                                                         \
    const uint32_t lr = uint32_t(ctx.lr);                                                                        \
    const uint32_t a0 = ctx.r3.u32;                                                                              \
    const int64_t us = Us();                                                                                     \
    __imp__##NAME(ctx, base);                                                                                    \
    const int64_t d = Us() - us;                                                                                 \
    if (d >= (MIN_US) && HostTid() == g_worker_tid.load(std::memory_order_relaxed)) {                          \
      REXLOG_INFO("[wwe2k14][load] slow " #NAME " us={} frame={} tid={} dur_us={} r3=0x{:08X} lr=0x{:08X}", us, \
                  wwe2k14::g_guest_frame.load(std::memory_order_relaxed), HostTid(), d, a0, lr);                 \
    }                                                                                                            \
  }

// --- Fast loader (--wwe2k14_fast_loader, DEFAULT ON since Session 12) ---------------------------------------------------------------
// The loader thread (sub_82260310) runs one state-machine step (sub_82C37B98, its only caller) per pass and then waits
// twice on its per-frame event (sub_82C2F878: leaves the thread object's lock, waits for the event, takes the lock
// again), so the loader advances one step every two frames: a request (open + read, then done + next) costs 4
// frames, whatever its size (run 847: 288 waits = 4.2 s of the 5.4 s launch loading screen). With the setting on,
// each pass keeps stepping inside the same window the game already gives it (lock held, right after the frame
// event): deliver pending read completions (the game's own 0 ms alertable sleep, sub_82261FD0, which runs the I/O
// APCs), check for work (sub_82C36090, the loop's own check) and step again, until there is no work, the budget
// (wwe2k14_fast_loader_budget_ms, measured from the start of the pass's first step) is used or max_steps is reached.
REXCVAR_DECLARE(bool, wwe2k14_fast_loader);
REXCVAR_DECLARE(double, wwe2k14_fast_loader_budget_ms);
REXCVAR_DECLARE(int32_t, wwe2k14_fast_loader_max_steps);

// Session 14 (Track B): the fast loader steps aside in the game sequences listed here, so the game's own pacing
// applies. 76 = Create a Superstar (Create-a-Wrestler): run 992 (defaults on) shows the sequence id 75 -> 76 at
// frame 3216, 14 frames after the NEW press and before its first load (LOADHD 3219, CREATEMODE.PAC 3229); with the
// fast loader its CREATEMODE.PAC read-end callback runs before the object it fills exists and crashes in
// sub_829BF558 (runs 911 / 919 / 922 / 992), with the game's pacing it does not (run 921).
// Create-a-Story (Session 14, run 1039 in the close-out list): the same kind of crash in its scene editor, a story-only
// read-end callback (sub_82A97D10 -> sub_82BAA6F8) on MENUHD.PAC writing through a null object; intermittent (runs
// 912 / 1045 passed). The editor runs in the in-game sequence 9 entered from the story menus 11 (run 1045 peek:
// 75 -> 11 -> 9), hence "9<11".
REXCVAR_DECLARE(std::string, wwe2k14_fast_loader_off_sequences);

// Session 15 (A1): where the fast loader runs. "turbo" = only while the load turbo's in-game windows are open (the
// pre-entrance load "ingame" and the match load "match", load_turbo.h; the loads it was measured on in Sessions 12 /
// 14), so boot, menus and the creation modes keep the game's own pacing; with --wwe2k14_load_turbo=false there are no
// windows, so no fast loader either. "all" = every load (Sessions 12-14). The sequence list above applies in both.
REXCVAR_DECLARE(std::string, wwe2k14_fast_loader_scope);

REXCVAR_DECLARE(int32_t, wwe2k14_load_watch_seconds);

namespace wwe2k14::load_probe {
// Fault-safe guest word read (sequence chain read from the loader thread; same checks as load_turbo.h Read).
inline bool SafeRead32(uint32_t guest, uint32_t* out) {
  if (guest == 0 || (guest & 3) != 0) return false;
  auto* host = REX_KERNEL_MEMORY()->TranslateVirtual<const uint8_t*>(guest);
  if (!host || !wwe2k14::GuestWordReadable(guest, host)) return false;  // guest_read.h (Session 15)
  return wwe2k14::GuestLoadBe32Guarded(host, out);  // S105 A6W2: the load itself under __try on Windows (guest_read.h)
}

// S105 A6W: the loader watch (docs/systems/file_loading.md "Loader watch"). ALWAYS ON for players, its own host thread named
// "load_watch", one wake every 250 ms, a few relaxed loads and two table-checked guest reads; nothing in the worker's path but one
// timestamp store. Fires (LoadWatch, load_watch.h) when a pac request is current and no (request, state) change, file open or file
// read happened for wwe2k14_load_watch_seconds while >= 100 guest frames advanced. Log only; never touches guest memory except
// through SafeRead32 (table-checked). The first fire of a run also prints the request's 32 state words and dumps every guest
// thread's stack (FlightDump, works without --wwe2k14_flight_recorder; a no-op on Android: there the log line and the words carry it).
inline std::string ReqFileName(uint32_t req) {  // the request's own file name: 15 chars at request+50 (same read as the STALL line)
  LastPath own;
  uint8_t nm[20] = {};
  for (uint32_t k = 0; k < 5; ++k) {
    uint32_t w = 0;
    if (!SafeRead32(req + 48 + 4 * k, &w)) break;
    nm[4 * k] = uint8_t(w >> 24), nm[4 * k + 1] = uint8_t(w >> 16), nm[4 * k + 2] = uint8_t(w >> 8), nm[4 * k + 3] = uint8_t(w);
  }
  own.Set(nm + 2);
  return own.Get();
}

#ifndef _WIN32
// Android: FlightDump is a no-op there, so the guest stacks go into the log (the phone report zip carries it): one WARN line per guest
// thread. FlightGuestThreads takes the object table lock, which a stuck thread might hold: a helper thread, given up after 2 s.
inline void LogGuestStacks() {
  try {
    auto task = std::make_shared<std::packaged_task<std::vector<FlightGuestThread>()>>(FlightGuestThreads);
    std::future<std::vector<FlightGuestThread>> future = task->get_future();
    std::thread([task] { wwe2k14::NameThread(L"watch_stacks"); (*task)(); }).detach();
    if (future.wait_for(std::chrono::seconds(2)) != std::future_status::ready) {
      REXLOG_WARN("[wwe2k14][load] WATCH stacks: the guest thread list did not answer in 2 s (the object table lock is held)");
      return;
    }
    for (const FlightGuestThread& g : future.get()) {
      std::string stack = g.stack;
      for (size_t p; (p = stack.find("\n      <- ")) != std::string::npos;) stack.replace(p, 10, " <- ");
      REXLOG_WARN("[wwe2k14][load] WATCH stack tid {} '{}': {}", g.host_tid, g.name, stack);
    }
  } catch (...) {
  }
}
#endif

// S105 A6W2: a host thread's CPU time (kernel + user) in microseconds, -1 = unavailable. Windows: GetThreadTimes; Android / Linux:
// /proc/self/task/<tid>/stat fields 14 + 15 (clock ticks, 100 Hz assumed: sysconf is read once).
inline int64_t ThreadCpuUs(uint32_t tid) {
  if (tid == 0) return -1;
#ifdef _WIN32
  HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
  if (!h) return -1;
  FILETIME cr, ex, kr, us;
  const BOOL ok = GetThreadTimes(h, &cr, &ex, &kr, &us);
  CloseHandle(h);
  if (!ok) return -1;
  auto u64 = [](const FILETIME& f) { return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
  return int64_t((u64(kr) + u64(us)) / 10);  // 100 ns units
#else
  char path[64];
  std::snprintf(path, sizeof path, "/proc/self/task/%u/stat", tid);
  FILE* f = std::fopen(path, "r");
  if (!f) return -1;
  char buf[1024];
  const size_t n = std::fread(buf, 1, sizeof buf - 1, f);
  std::fclose(f);
  buf[n] = 0;
  const char* p = std::strrchr(buf, ')');  // the name (field 2) may hold spaces: count after its closing paren
  if (!p) return -1;
  unsigned long long ut = 0, st = 0;
  if (std::sscanf(p + 1, " %*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu", &ut, &st) != 2) return -1;
  static const long hz = sysconf(_SC_CLK_TCK) > 0 ? sysconf(_SC_CLK_TCK) : 100;
  return int64_t((ut + st) * 1'000'000ull / uint64_t(hz));
#endif
}

// S105 A6W2: where the read-end thread and the worker are (their guest stack, innermost first), one WARN line each. The guest thread list
// takes the object table lock, which a stuck thread might hold: a helper thread, given up after 2 s. Reads go through FlightGuestThreads'
// guarded walk (guest_stack_walk.h).
inline void LogLoaderThreadWhere() {
  try {
    {  // S105 A6W2: the function names are loaded only inside FlightDump on Windows; load them here, under the dump mutex (FlightDump's own Load()
       // reallocates the table: a late helper must never read it while it does, and the helper below runs after this returns)
#ifdef _WIN32
      std::lock_guard<std::mutex> lock(g_flight_dump_mutex);
      g_flight_names.Load();
#endif
    }
    auto task = std::make_shared<std::packaged_task<std::vector<FlightGuestThread>()>>(FlightGuestThreads);
    std::future<std::vector<FlightGuestThread>> future = task->get_future();
    std::thread([task] { wwe2k14::NameThread(L"watch_where"); (*task)(); }).detach();
    if (future.wait_for(std::chrono::seconds(2)) != std::future_status::ready) {
      REXLOG_WARN("[wwe2k14][load] WATCH where: the guest thread list did not answer in 2 s (the object table lock is held)");
      return;
    }
    const uint32_t worker = g_worker_guest_tid.load(std::memory_order_relaxed);
    bool found_end = false, found_worker = false;
    for (const FlightGuestThread& g : future.get()) {
      const std::string which_s = WhichLoaderThread(g.name, g.guest_tid, worker);
      const bool is_end = which_s == "read-end thread", is_worker = which_s == "worker";
      if (!is_end && !is_worker) continue;
      found_end |= is_end, found_worker |= is_worker;
      std::string stack = g.stack;
      for (size_t p; (p = stack.find("\n      <- ")) != std::string::npos;) stack.replace(p, 10, " <- ");
      REXLOG_WARN("[wwe2k14][load] WATCH where: {} tid {} '{}': {}", is_end ? "read-end thread" : "worker", g.host_tid, g.name, stack);
    }
    if (!found_end) REXLOG_WARN("[wwe2k14][load] WATCH where: no guest thread named like the read-end thread (PacComplete / ReadEnd / FileRead) in the list");
    if (!found_worker) REXLOG_WARN("[wwe2k14][load] WATCH where: the worker (guest thread id {}) is not in the guest thread list", worker);
  } catch (...) {
  }
}

inline void LoadWatchTick(LoadWatch& w, StallOnce& once) {
  if (g_load_watch_stop.load(std::memory_order_relaxed) || !REX_KERNEL_STATE()) return;  // teardown: the guest may be gone
  const int64_t limit_us = int64_t(REXCVAR_GET(wwe2k14_load_watch_seconds)) * 1'000'000;
  if (limit_us <= 0) return;
  Sample s;
  s.state = ReqState(nullptr, &s.req);
  uint32_t c = 0;  // the read-end thread object [0x8394024C]; +40 = the request it works on
  if (SafeRead32(0x8394024Cu, &c) && wwe2k14::safe_pages::PlausibleGuestPtr(c, 56)) SafeRead32(c + 40, &s.job);
  // S105 A6W2 (run 064's false fire): [0x839400A8] is the queue OBJECT (never 0 after boot); the LIST HEAD is [[0x839400A8]+4] (sub_82C54FA8 +34)
  FillQueueHead(s, [](uint32_t a, uint32_t* v) { return SafeRead32(a, v); },
                [](uint32_t p) { return wwe2k14::safe_pages::PlausibleGuestPtr(p, 8); });
  SafeRead32(0x8362A0B0u, &s.pause);
  s.opens = g_loader_opens.load(std::memory_order_relaxed);
  s.reads = g_loader_reads.load(std::memory_order_relaxed);
  s.completions = g_loader_completions.load(std::memory_order_relaxed);
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  const int64_t now = Us();
  static CpuWindow cpu_window;  // S105 A6W2: only this thread runs the tick
  const int64_t cpu_now = ThreadCpuUs(g_worker_ktid.load(std::memory_order_relaxed));
  const bool fire = w.Update(s, frame, now, limit_us);
  cpu_window.Note(w.since_us, now, cpu_now);  // re-arms the baseline whenever the no-progress window restarts
  if (!fire) return;
  const std::string cpu_text = CpuTextFor(cpu_window, now, cpu_now);
  const int64_t step = g_worker_last_step_us.load(std::memory_order_relaxed);
  const uint32_t shown = s.req ? s.req : s.job;  // the request to describe: the current one, else the read-end job's
  const std::string file = shown ? ReqFileName(shown) : std::string(), newest = g_last_path.Get();
  const double secs = double(w.HeldUs(now)) / 1e6;
  const uint64_t frames = w.FramesHeld(frame);
  const std::string stepped = step ? fmt::format("{}", (now - step) / 1000) : std::string("never");
  REXLOG_WARN("[wwe2k14][load] WATCH: no loader progress for {:.1f} s while {} guest frames advanced: req 0x{:08X} state {} "
              "(file {}), read-end job 0x{:08X}, queue 0x{:08X}, pause {}, worker last stepped {} ms ago, newest queued file {}, "
              "opens {} reads {} completions {}, {} (please send this log)",
              secs, frames, s.req, s.state, file, s.job, s.queue, s.pause, stepped, newest, s.opens, s.reads, s.completions, cpu_text);
  if (!once.TakeDump()) return;
  // S105 A6W2: the fields that decide H3 (worker spinning on a full loader heap) vs H1 / H2 (A6.md "Still needed"): words only, table-checked.
  for (const std::string& line : FireLines([](uint32_t a, uint32_t* v) { return SafeRead32(a, v); }, s.req, c))
    REXLOG_WARN("{}", line);
  LogLoaderThreadWhere();
  // 44 words of the request (the step uses +140..+168), and of the read-end job's request when it is a different one.
  auto words = [](uint32_t base, const char* what) {
    if (!base) return;
    std::string w3[3];
    for (uint32_t k = 0; k < 44; ++k) {
      uint32_t v = 0;
      w3[k / 16] += SafeRead32(base + 4 * k, &v) ? fmt::format(" {:08X}", v) : std::string(" ????????");
    }
    REXLOG_WARN("[wwe2k14][load] WATCH {} 0x{:08X} words 0..15:{}", what, base, w3[0]);
    REXLOG_WARN("[wwe2k14][load] WATCH {} 0x{:08X} words 16..31:{}", what, base, w3[1]);
    REXLOG_WARN("[wwe2k14][load] WATCH {} 0x{:08X} words 32..43:{}", what, base, w3[2]);
  };
  words(s.req, "request");
  if (s.job != s.req) words(s.job, "read-end job");
  words(c, "read-end object");
  const std::string detail = fmt::format("pac request 0x{:08X} (file {}) state {}, read-end job 0x{:08X}, queue 0x{:08X}: no loader "
                                         "progress for {:.1f} s, worker last stepped {} ms ago, newest queued file {}, opens {} "
                                         "reads {} completions {}",
                                         s.req, file, s.state, s.job, s.queue, secs, stepped, newest, s.opens, s.reads, s.completions);
  // samples -1 = guest thread stacks only: no host thread is suspended on a healthy game. Run here on the watch thread: it has
  // nothing else to do, and a stuck guest thread cannot block it (the dump reads stacks, it takes no guest lock).
  FlightDump("loader watch", detail, nullptr, -1);
#ifndef _WIN32
  LogGuestStacks();
#endif
}

inline void StartLoadWatch() {
  if (REXCVAR_GET(wwe2k14_load_watch_seconds) <= 0) return;
  try {
    std::thread([] {
      wwe2k14::NameThread(L"load_watch");
      static LoadWatch watch;
      static StallOnce once;
      // Windows SafeRead32 takes BaseHeap::heap_mutex_ inside QueryProtect (xmemory.cpp): a few short reads per tick, never in the worker's path.
      while (!g_load_watch_stop.load(std::memory_order_relaxed)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        try {  // nothing may escape the thread (std::terminate would end the game)
          LoadWatchTick(watch, once);
        } catch (...) {
        }
      }
    }).detach();
  } catch (...) {
  }
}
// Current game sequence id (0 if unreadable), read at most once per guest frame, and the sequence it was entered from
// (the previous non-zero id; 0 until a change has been seen). Called on every loader pass (each frame).
inline std::atomic<uint32_t> g_seq_from{0};
inline uint32_t CurrentSequence() {
  static std::atomic<uint64_t> last_frame{~0ull};
  static std::atomic<uint32_t> last_seq{0};
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  if (last_frame.load(std::memory_order_relaxed) == frame) return last_seq.load(std::memory_order_relaxed);
  uint32_t a = 0, b = 0, seq = 0;
  if (!(SafeRead32(0x839400F8u, &a) && SafeRead32(a, &b) && SafeRead32(b + 48, &seq))) seq = 0;
  const uint32_t before = last_seq.load(std::memory_order_relaxed);
  if (seq != 0 && before != 0 && seq != before) g_seq_from.store(before, std::memory_order_relaxed);
  if (seq != 0) last_seq.store(seq, std::memory_order_relaxed);
  last_frame.store(frame, std::memory_order_relaxed);
  return seq ? seq : before;
}
// Tokens: "N" = sequence N; "N<M" = sequence N entered from sequence M (Create-a-Story's scene editor runs in the
// in-game sequence 9 entered from the story menus 11; matches enter 9 from the main menu 75).
inline bool SequenceListed(uint32_t seq, uint32_t from, const std::string& list) {
  size_t pos = 0;
  while (pos < list.size()) {
    size_t comma = list.find(',', pos);
    if (comma == std::string::npos) comma = list.size();
    const std::string token = list.substr(pos, comma - pos);
    pos = comma + 1;
    char* end = nullptr;
    const unsigned long v = std::strtoul(token.c_str(), &end, 0);
    if (end == token.c_str() || v != seq) continue;
    if (*end == '<') {
      char* end2 = nullptr;
      const unsigned long f = std::strtoul(end + 1, &end2, 0);
      if (end2 != end + 1 && f == from) return true;
      continue;
    }
    return true;
  }
  return false;
}
// The fast loader's on/off for this call: the setting and its scope, unless the current sequence is listed (logged on
// change).
inline bool FastLoaderActive() {
  if (!REXCVAR_GET(wwe2k14_fast_loader)) return false;
  const std::string list = REXCVAR_GET(wwe2k14_fast_loader_off_sequences);
  const uint32_t seq = list.empty() ? 0 : CurrentSequence();
  const uint32_t from = g_seq_from.load(std::memory_order_relaxed);
  const bool suspended = !list.empty() && seq != 0 && SequenceListed(seq, from, list);
  const bool out_of_scope = REXCVAR_GET(wwe2k14_fast_loader_scope) != "all" &&
                            !wwe2k14::g_load_turbo_ingame_window().load(std::memory_order_relaxed);
  // 0 = active, 1 = suspended by the sequence list, 2 = outside the load turbo's in-game windows (scope "turbo").
  static std::atomic<int> last{-1};
  const int now = suspended ? 1 : out_of_scope ? 2 : 0, prev = last.exchange(now);
  if (prev != now && !(prev == -1 && now == 0)) {  // first call while active: no line
    REXLOG_INFO("[wwe2k14][fast_loader] {} (sequence {}, entered from {}) frame={}",
                now == 1   ? "suspended: the game's own pacing"
                : now == 2 ? "idle: outside the load turbo's in-game windows"
                           : "active",
                seq, from, wwe2k14::g_guest_frame.load(std::memory_order_relaxed));
  }
  return now == 0;
}

struct FastStats {
  std::atomic<uint64_t> passes{0}, extra_steps{0}, budget_hits{0}, idle_spins{0};
  std::atomic<uint64_t> next_report_frame{600};
};
inline FastStats g_fast;
inline std::atomic<uint64_t> g_short_waits{0};  // frame waits cut short (sub_82C2F878 hook below)
inline std::atomic<uint64_t> g_wait_cut_pac{0}, g_wait_cut_jobs{0};  // ... because pac work / a job was queued
}  // namespace wwe2k14::load_probe

// Frame wait (sub_82C2F878, thread object r3): leave the object's lock (+12), flags +40 = 0 / +8 = 1, wait on the
// per-frame event (+104) with no timeout (sub_82261F38 -> sub_82263C00(handle, ms, alertable)), reset it
// (sub_82C8F0F0), take the lock again, flags back, return 1. With --wwe2k14_fast_loader and the call coming from the
// loader loop's two wait sites (return addresses 0x822603D8 / 0x822603F0) while the loader has work (sub_82C36090),
// or a job waits in the loop's second queue ([0x8394012C]+48, sub_82C3BF80: one job per pass, e.g. the memory-pool
// sizing that probes MmAllocatePhysicalMemoryEx, run 849), the same sequence runs with a wait of
// wwe2k14_fast_loader_wait_ms instead of a whole frame. Other callers
// (sub_82C3D490) and an idle loader keep the game's wait.
REXCVAR_DECLARE(int32_t, wwe2k14_fast_loader_wait_ms);
REX_EXTERN(__imp__sub_82C2F878);
REX_EXTERN(__imp__RtlLeaveCriticalSection);
REX_EXTERN(__imp__RtlEnterCriticalSection);
REX_EXTERN(sub_82263C00);
REX_EXTERN(sub_82C8F0F0);
namespace wwe2k14::load_probe {
inline void StoreBe32(uint8_t* base, uint32_t addr, uint32_t v) {
  uint8_t* p = GuestPtr(base, addr);
  p[0] = uint8_t(v >> 24);
  p[1] = uint8_t(v >> 16);
  p[2] = uint8_t(v >> 8);
  p[3] = uint8_t(v);
}
}  // namespace wwe2k14::load_probe

// Entrance-motion poller (sub_8232B868, once per frame on the game logic thread; requests MOVN/MOVL... through
// sub_8232B1C8 when the sequence value is 855 or a flag holds). Its value: X = [0x836F2E58] + 16;
// Y = X + 12 + [X+4] * 332 (sub_82321528); i = [Y+12] (< 8); value = [Y + 140 + 24 * i] (sub_8230AD78). With the
// probe on, logs each change of (i, value) with the frame.
REX_EXTERN(__imp__sub_8232B868);
namespace wwe2k14::load_probe {
inline uint32_t g_seq_last = 0xFFFFFFFFu, g_seq_idx_last = 0xFFFFFFFFu;
}  // namespace wwe2k14::load_probe

// Loading-screen candidates (Session 12): coverage says these ran in match_load / entrance_to_match_load (and story)
// but never in entrances, in the ring or the menus. With the probe on, each hooked function logs every run of
// consecutive frames it was called on: "[wwe2k14][load] runs NAME frames A-B calls N" (written when the run ends).
namespace wwe2k14::load_probe {
struct FrameRun {
  const char* name;
  uint64_t first = ~0ull, last = ~0ull, calls = 0;
  void Hit(uint64_t frame) {
    if (last != ~0ull && frame > last + 1) {
      REXLOG_INFO("[wwe2k14][load] runs {} frames {}-{} calls {}", name, first, last, calls);
      first = ~0ull;
      calls = 0;
    }
    if (first == ~0ull) first = frame;
    last = frame;
    ++calls;
  }
};
}  // namespace wwe2k14::load_probe
#define WWE2K14_LOAD_RUN_HOOK(NAME)                                                              \
  REX_EXTERN(__imp__##NAME);                                                                     \
  namespace wwe2k14::load_probe {                                                                \
  inline FrameRun g_run_##NAME{#NAME};                                                           \
  }                                                                                              \
  REX_HOOK_RAW(NAME) {                                                                           \
    if (REXCVAR_GET(wwe2k14_load_probe)) {                                                       \
      wwe2k14::load_probe::g_run_##NAME.Hit(wwe2k14::g_guest_frame.load(std::memory_order_relaxed)); \
    }                                                                                            \
    __imp__##NAME(ctx, base);                                                                    \
  }
