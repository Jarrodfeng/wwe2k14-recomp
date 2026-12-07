// load_probe.hooks.cpp: the strong definitions of load_probe.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of load_probe.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "load_probe.h"

//@ hook_units: mark replaces=1 wrap=0 lines=97
REX_HOOK_RAW(sub_82C37070) {
  using namespace wwe2k14::load_probe;
  __imp__sub_82C37070(ctx, base);
  uint32_t req = 0;
  const uint32_t state = ReqState(base, &req);
  if (REXCVAR_GET(wwe2k14_load_probe)) {
    StepTrack& s = g_step;
    g_worker_tid.store(HostTid(), std::memory_order_relaxed);
    ++s.steps;
    if (req != s.req || state != s.state) {
      const int64_t us = Us();
      const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
      REXLOG_INFO("[wwe2k14][load] state us={} frame={} req=0x{:08X} {} -> req=0x{:08X} {} (prev lasted {} us, {} "
                  "frames, {} steps)",
                  us, frame, s.req, s.state, req, state, us - s.since_us, frame - s.since_frame, s.steps);
      s.req = req;
      s.state = state;
      s.steps = 0;
      s.since_us = us;
      s.since_frame = frame;
    }
  }
  // S103, ALWAYS ON (players too; no switch): a request stuck in state 9 > 5 s = its read-end callback never returned (MVL.md).
  // Cost per worker step (one per ~2 ms): two guest loads, one clock read, a few compares; no lock, no allocation, no
  // behaviour change. On fire (once per stall): a WARN naming the request and the last file; the first stall of a run also
  // dumps every thread's stacks to logs\flight_NNN.txt (works without --wwe2k14_flight_recorder) on a helper thread.
  const int64_t now = Us();
  g_worker_last_step_us.store(now ? now : 1, std::memory_order_relaxed);  // S105 A6W: the loader watch's "worker last stepped" (one relaxed store)
  {  // S105 A6W2: the worker's thread ids, once per thread (players too: the watch reads its CPU time)
    static thread_local bool noted = false;
    if (!noted) {
      noted = true;
      g_worker_tid.store(HostTid(), std::memory_order_relaxed);
#ifdef _WIN32
      g_worker_ktid.store(uint32_t(GetCurrentThreadId()), std::memory_order_relaxed);
#else
      g_worker_ktid.store(uint32_t(syscall(SYS_gettid)), std::memory_order_relaxed);
#endif
      // the guest thread id (XThread::thread_id): the guest thread list's host_tid is pthread_t on Android, not HostTid()'s hash
      g_worker_guest_tid.store(uint32_t(rex::system::XThread::GetCurrentThreadId()), std::memory_order_relaxed);
    }
  }
  if (g_stall.Update(req, state, now, 5'000'000, wwe2k14::g_guest_frame.load(std::memory_order_relaxed))) {
    const std::string newest = g_last_path.Get();
    // The stuck request's own file name: the step copies up to 15 chars from request+50 with sub_82C35118 (q decomp
    // sub_82C37070: r4 = [0x839400A4]+50 at +1B8, +81C, +898) before it opens the file; read once, here, on the fire.
    LastPath own;
    {   // BH3-6: the name bytes at req+50..65 through five checked aligned word reads (SafeRead32 refuses unaligned: the words at +48..+64 hold them)
      uint8_t nm[20] = {};
      for (uint32_t k = 0; k < 5; ++k) {
        uint32_t w = 0;
        if (!SafeRead32(req + 48 + 4 * k, &w)) break;
        nm[4 * k] = uint8_t(w >> 24), nm[4 * k + 1] = uint8_t(w >> 16), nm[4 * k + 2] = uint8_t(w >> 8), nm[4 * k + 3] = uint8_t(w);
      }
      own.Set(nm + 2);
    }
    const std::string own_name = own.Get();
    const double secs = double(g_stall.HeldUs(now)) / 1e6;
    REXLOG_WARN("[wwe2k14][load] STALL: req 0x{:08X} (file {}) state 9 for {:.1f} s, newest queued file {} (please send "
                "this log)",
                req, own_name, secs, newest);
    if (g_stall_once.TakeDump()) {
      try {  // an exception must never escape a guest hook
        const std::string detail = fmt::format("pac request 0x{:08X} (file {}) in state 9 for {:.1f} s, newest queued file {}",
                                               req, own_name, secs, newest);
        // samples -1 = guest thread stacks only: no host thread is suspended on a healthy game.
        std::thread([detail] {
          wwe2k14::NameThread(L"load_stall_dump");
          wwe2k14::FlightDump("loader stall", detail, nullptr, -1);
        }).detach();
      } catch (...) {
      }
    }
  }
}

REX_HOOK_RAW(sub_82C37E48) {
  using namespace wwe2k14::load_probe;
  // S110 SEATREL: the pac lookups this request makes (sub_82C51D20, hooked in pac_answer_hook.h) are the read's own: the current reader, cleared (restored) on exit
  const rdr_scene::live::model_file_note::ReaderScope reader_scope(ctx.r3.u32);
  if (!REXCVAR_GET(wwe2k14_load_probe)) {
    const uint32_t reader_off = ctx.r3.u32 + 20;
    __imp__sub_82C37E48(ctx, base);
    g_last_path.Set(GuestPtr(base, reader_off));  // S103: always kept, lock-free (the stall WARN names it)
    return;
  }
  const uint32_t reader = ctx.r3.u32;
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t lr2 = Lr2(ctx, base);
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  const int64_t us = Us();
  __imp__sub_82C37E48(ctx, base);
  g_last_path.Set(GuestPtr(base, reader + 20));
  REXLOG_INFO("[wwe2k14][load] enq us={} frame={} tid={} reader=0x{:08X} path={} lr=0x{:08X} lr2=0x{:08X}", us, frame,
              HostTid(), reader, Path(base, reader), lr, lr2);
}


//@ hook_units: after=90a26131419b#1 replaces=0 wrap=0 lines=26
REX_HOOK_RAW(sub_82C37C08) {
#ifdef _WIN32
  if (REXCVAR_GET(wwe2k14_name_loader)) {
    static thread_local bool named = false;
    if (!named) {
      named = true;
      SetThreadDescription(GetCurrentThread(), L"PacComplete");
      REXLOG_INFO("[wwe2k14][load] PacComplete = host thread {}", GetCurrentThreadId());
    }
  }
#endif
  if (!REXCVAR_GET(wwe2k14_load_probe)) {
    __imp__sub_82C37C08(ctx, base);
    wwe2k14::load_probe::g_loader_completions.fetch_add(1, std::memory_order_relaxed);  // S105 A6W: a read-end completion finished (watch progress)
    return;
  }
  using namespace wwe2k14::load_probe;
  const uint32_t reader = ctx.r5.u32;
  const uint32_t size = ctx.r4.u32;
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  const int64_t us = Us();
  __imp__sub_82C37C08(ctx, base);
  g_loader_completions.fetch_add(1, std::memory_order_relaxed);  // S105 A6W
  REXLOG_INFO("[wwe2k14][load] done us={} frame={} tid={} reader=0x{:08X} size={} path={} cb_us={}", us, frame,
              HostTid(), reader, size, Path(base, reader), Us() - us);
}

//@ hook_units: after=da39a3ee5e6b#18 replaces=0 wrap=0 lines=3
WWE2K14_LOAD_TIMED_HOOK(sub_82261FD0, 4000)
WWE2K14_LOAD_TIMED_HOOK(sub_82C36090, 1000)


//@ hook_units: after=da39a3ee5e6b#30 replaces=0 wrap=0 lines=65
REX_EXTERN(__imp__sub_82C37B98);
// TWICE-ORIGINAL: the fast loader re-runs the original in its extra-step loop (up to max_steps within the budget), so the state machine steps several times per pass
REX_HOOK_RAW(sub_82C37B98) {
  using namespace wwe2k14::load_probe;
#ifdef _WIN32
  static thread_local bool named = false;
  if (!named && REXCVAR_GET(wwe2k14_name_loader)) {
    named = true;
    SetThreadDescription(GetCurrentThread(), L"PacLoader");
    REXLOG_INFO("[wwe2k14][load] PacLoader = host thread {}", GetCurrentThreadId());
  }
#endif
  const bool probe = REXCVAR_GET(wwe2k14_load_probe);
  const bool fast = FastLoaderActive();
  if (!probe && !fast) {
    __imp__sub_82C37B98(ctx, base);
    return;
  }
  const int64_t t0 = Ticks();
  __imp__sub_82C37B98(ctx, base);
  uint32_t steps = 1, spins = 0;
  bool budget_hit = false;
  if (fast) {
    const double budget_ms = REXCVAR_GET(wwe2k14_fast_loader_budget_ms);
    const int32_t max_steps = REXCVAR_GET(wwe2k14_fast_loader_max_steps);
    while (int32_t(steps) < max_steps) {
      // S110 DETLOADS: no host-time budget under det + fast replay loads (max_steps bounds the pass).
      if (wwe2k14::det_loads::FastLoaderBudgetApplies() && double(Ticks() - t0) / TicksPerMs() >= budget_ms) {
        budget_hit = true;
        break;
      }
      uint32_t req_before = 0;
      const uint32_t state_before = ReqState(base, &req_before);
      ctx.r3.u64 = 0;  // 0 ms
      ctx.r4.u64 = 1;  // alertable: runs the read-completion APCs
      __imp__sub_82261FD0(ctx, base);
      __imp__sub_82C36090(ctx, base);
      if (ctx.r3.u32 == 0) break;  // nothing queued, nothing in flight
      __imp__sub_82C37B98(ctx, base);
      uint32_t req_after = 0;
      const uint32_t state_after = ReqState(base, &req_after);
      if (req_after == req_before && state_after == state_before) ++spins;  // waiting for a read to finish
      ++steps;
    }
    g_fast.passes.fetch_add(1, std::memory_order_relaxed);
    g_fast.extra_steps.fetch_add(steps - 1, std::memory_order_relaxed);
    g_fast.idle_spins.fetch_add(spins, std::memory_order_relaxed);
    if (budget_hit) g_fast.budget_hits.fetch_add(1, std::memory_order_relaxed);
    const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
    uint64_t next = g_fast.next_report_frame.load(std::memory_order_relaxed);
    if (frame >= next && g_fast.next_report_frame.compare_exchange_strong(next, (frame / 600 + 1) * 600)) {
      REXLOG_INFO("[wwe2k14][fast_loader] at frame {}: passes={} extra_steps={} idle_spins={} budget_hits={} "
                  "short_waits={} (pac {} jobs {})",
                  frame, g_fast.passes.load(), g_fast.extra_steps.load(), g_fast.idle_spins.load(),
                  g_fast.budget_hits.load(), g_short_waits.load(), g_wait_cut_pac.load(), g_wait_cut_jobs.load());
    }
  }
  const int64_t d = int64_t(double(Ticks() - t0) * 1000.0 / TicksPerMs());
  if (probe && (d >= 1000 || steps > 1)) {
    REXLOG_INFO("[wwe2k14][load] pass us={} frame={} tid={} dur_us={} steps={} idle_spins={} budget_hit={}", Us() - d,
                wwe2k14::g_guest_frame.load(std::memory_order_relaxed), HostTid(), d, steps, spins,
                budget_hit ? 1 : 0);
  }
}


//@ hook_units: after=930281670982#3 replaces=0 wrap=0 lines=75
// SKIP-ORIGINAL: a frame wait from the loader loop's two sites while the loader has work runs the same sequence with a short wait instead (the comment above); every other caller runs the original
REX_HOOK_RAW(sub_82C2F878) {
  using namespace wwe2k14::load_probe;
  const uint32_t lr = uint32_t(ctx.lr);
  const bool loop_site = lr == 0x822603D8u || lr == 0x822603F0u;
  const int32_t wait_ms = REXCVAR_GET(wwe2k14_fast_loader_wait_ms);
  if (loop_site && wait_ms >= 0 && FastLoaderActive()) {
    const uint32_t obj = ctx.r3.u32;
    __imp__sub_82C36090(ctx, base);  // the loop's own work check (same lock order: thread lock held here)
    bool busy = ctx.r3.u32 != 0;
    if (busy) {
      g_wait_cut_pac.fetch_add(1, std::memory_order_relaxed);
    } else {
      // The loop's second job queue: [0x8394012C] = queue object, +48 = head of its job list (sub_82C3BF80 runs one
      // job per pass). Read without its lock: only a hint for how long to wait.
      const uint32_t q = Be32(GuestPtr(base, 0x8394012Cu));
      busy = q != 0 && Be32(GuestPtr(base, q + 48)) != 0;
      if (busy) g_wait_cut_jobs.fetch_add(1, std::memory_order_relaxed);
    }
    if (busy) {
      ctx.r3.u64 = obj + 12;
      __imp__RtlLeaveCriticalSection(ctx, base);
      StoreBe32(base, obj + 40, 0);
      StoreBe32(base, obj + 8, 1);
      ctx.r3.u64 = Be32(GuestPtr(base, obj + 104));
      ctx.r4.u64 = uint64_t(uint32_t(wait_ms));
      ctx.r5.u64 = 0;
      sub_82263C00(ctx, base);
      ctx.r3.u64 = Be32(GuestPtr(base, obj + 104));
      sub_82C8F0F0(ctx, base);
      ctx.r3.u64 = obj + 12;
      __imp__RtlEnterCriticalSection(ctx, base);
      StoreBe32(base, obj + 40, 1);
      StoreBe32(base, obj + 8, 0);
      ctx.r3.u64 = 1;
      g_short_waits.fetch_add(1, std::memory_order_relaxed);
      return;
    }
    ctx.r3.u64 = obj;
  }
  if (!REXCVAR_GET(wwe2k14_load_probe)) {
    __imp__sub_82C2F878(ctx, base);
    return;
  }
  const uint32_t a0 = ctx.r3.u32;
  const int64_t us = Us();
  __imp__sub_82C2F878(ctx, base);
  const int64_t d = Us() - us;
  if (d >= 1000 && HostTid() == g_worker_tid.load(std::memory_order_relaxed)) {
    REXLOG_INFO("[wwe2k14][load] slow sub_82C2F878 us={} frame={} tid={} dur_us={} r3=0x{:08X} lr=0x{:08X}", us,
                wwe2k14::g_guest_frame.load(std::memory_order_relaxed), HostTid(), d, a0, lr);
  }
}

// Second job queue of the loader loop (sub_82C3BF80(queue): job = [queue+48]; calls [job+8]([job+12]); pops it):
// with the probe on, one line per job: function, argument, duration.
REX_EXTERN(__imp__sub_82C3BF80);
REX_HOOK_RAW(sub_82C3BF80) {
  if (!REXCVAR_GET(wwe2k14_load_probe)) {
    __imp__sub_82C3BF80(ctx, base);
    return;
  }
  using namespace wwe2k14::load_probe;
  const uint32_t q = ctx.r3.u32;
  const uint32_t job = Be32(GuestPtr(base, q + 48));
  const uint32_t fn = job ? Be32(GuestPtr(base, job + 8)) : 0;
  const uint32_t arg = job ? Be32(GuestPtr(base, job + 12)) : 0;
  const int64_t us = Us();
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  __imp__sub_82C3BF80(ctx, base);
  if (job) {
    REXLOG_INFO("[wwe2k14][load] job us={} frame={} tid={} job=0x{:08X} fn=0x{:08X} arg=0x{:08X} dur_us={}", us, frame,
                HostTid(), job, fn, arg, Us() - us);
  }
}

//@ hook_units: after=930281670982#4 replaces=0 wrap=0 lines=23
REX_HOOK_RAW(sub_8232B868) {
  if (!REXCVAR_GET(wwe2k14_load_probe)) {
    __imp__sub_8232B868(ctx, base);
    return;
  }
  using namespace wwe2k14::load_probe;
  uint32_t i = 0xFFFFFFFFu, v = 0xFFFFFFFFu;
  const uint32_t root = Be32(GuestPtr(base, 0x836F2E58u));
  if (root) {
    const uint32_t x = root + 16;
    const uint32_t y = x + 12 + Be32(GuestPtr(base, x + 4)) * 332;
    i = Be32(GuestPtr(base, y + 12));
    v = i < 8 ? Be32(GuestPtr(base, y + 140 + 24 * i)) : 0;
  }
  if (i != g_seq_idx_last || v != g_seq_last) {
    REXLOG_INFO("[wwe2k14][load] seq us={} frame={} idx={} value={} (was idx={} value={})", Us(),
                wwe2k14::g_guest_frame.load(std::memory_order_relaxed), int32_t(i), v, int32_t(g_seq_idx_last),
                g_seq_last);
    g_seq_idx_last = i;
    g_seq_last = v;
  }
  __imp__sub_8232B868(ctx, base);
}

//@ hook_units: after=48d033810df1#9 replaces=0 wrap=0 lines=11
WWE2K14_LOAD_RUN_HOOK(sub_82808CF0)
WWE2K14_LOAD_RUN_HOOK(sub_82808D48)
WWE2K14_LOAD_RUN_HOOK(sub_82809398)
WWE2K14_LOAD_RUN_HOOK(sub_8281C8C8)
WWE2K14_LOAD_RUN_HOOK(sub_8281CC48)
WWE2K14_LOAD_RUN_HOOK(sub_82329D40)
WWE2K14_LOAD_RUN_HOOK(sub_8232ADC8)
WWE2K14_LOAD_RUN_HOOK(sub_825C2F40)
WWE2K14_LOAD_RUN_HOOK(sub_827E4538)
WWE2K14_LOAD_RUN_HOOK(sub_82EAAB80)
WWE2K14_LOAD_RUN_HOOK(sub_82F0FEA8)
