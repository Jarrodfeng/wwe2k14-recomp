// S102 H3: --wwe2k14_frame_split (default off): the per-frame split of the game's render-command (swap) thread, as seven csv columns at the END of frames_NNN.csv.
// The arithmetic and the column definitions are src\frame_split_math.h (read its header first). This file gathers the counters on the swap thread:
//   * the reader's draw / present time: the reader already times both for its census (reader.h g_times, rdtsc ticks, one pair per draw TODAY); a function the
//     reader registers hands the two totals over as nanoseconds. NO new clock on the per-draw path, on or off.
//   * the scene-live EndFrame, the replay walk, the fence waits and the frame-barrier wait: a steady_clock pair each, per frame / per wait (not per draw or per
//     record), taken only while g_on is set (one relaxed load otherwise); S112 ENDFREEZE: the fence and barrier pairs are also taken ALWAYS, into t_waits, with a
//     third pair around our present hooks (t_waits.hooks), for the slow-frame line (FrameStats::OnSwap). The sums are thread_local: OnSwap runs on the swap thread, so another thread's waits
//     (the update thread's own fence waits) never reach the row.
// Instruments never change the game's device or hot path: nothing here touches a guest register or memory.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

#include "frame_split_math.h"

namespace wwe2k14::frame_split {

inline std::atomic<bool> g_on{false};  // set ONCE, when the csv opens (FrameStats::OpenCsv, from the cvar: F6); read relaxed by the hooks

inline uint64_t NowNs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

struct ReaderNs {
  uint64_t draw = 0, present = 0;  // cumulative ns, the reader's g_times.draw / g_times.present
};
inline ReaderNs (*g_reader_read)() = nullptr;  // registered by reader.h (a plain pointer: frame_stats.cpp does not include the reader)

struct ThreadSums {
  Counters c;
  uint64_t walk_start = 0, fence_start = 0, barrier_start = 0;
  ReaderNs walk_reader;  // the reader's totals at the walk's start / last cut (F1: what ran inside the walk = the difference)
  bool in_walk = false;
};
inline thread_local ThreadSums t_sums;

// S112 ENDFREEZE (docs\research\s112\ENDFREEZE.md): where the swap thread spends a frame off its own CPU, counted ALWAYS, not only with the csv split on: the frame
// barrier (sub_82C3BAE0: the game's update threads, CGameMainThread and the other barrier clients), the GPU fence waits, and the wall time of our own present hooks
// (t_waits.hooks: half2_hooks.h's hook of sub_82CB37C0 and kernel_overrides.h VdSwapOverride). FrameStats::OnSwap names all three in every slow-frame line, so a long
// frame with little CPU on this thread says which side held it. Cumulative wall-time ns, this thread only (another thread's waits never reach it).
struct WaitTotals {
  uint64_t fence = 0, barrier = 0, hooks = 0, fence_start = 0, barrier_start = 0;
  uint64_t taken_fence = 0, taken_barrier = 0, taken_hooks = 0;  // the totals at this thread's last TakeWaits
  // S115 C65STALL (phone report 006: a menu frame with 104.5 ms in our hooks): two named parts of `hooks`, the hook of sub_82CB37C0 (frame_tick's present: the scene's EndFrame) and
  // VdSwap_entry; the rest of `hooks` is VdSwapOverride's per-frame features.
  uint64_t hooks_present = 0, hooks_vdswap = 0, taken_hooks_present = 0, taken_hooks_vdswap = 0;
  // S115 HOOKWAIT: the scene record's build moved after the game's release (frame_tick.h FinishStreamTail), NOT part of `hooks`: the update threads run meanwhile.
  uint64_t after_release = 0, taken_after_release = 0;
};
inline thread_local WaitTotals t_waits;

// The waits since THIS thread's last take, ms. The snapshot lives in the thread_local, so a VdSwap on another thread takes that thread's own waits and never diffs one
// thread's totals against another's (S112 ENDFREEZE review: a FrameStats member snapshot would wrap around when the swapping thread changes).
struct WaitsMs {
  double barrier = 0, fence = 0, hooks = 0;
  double hooks_present = 0, hooks_vdswap = 0;  // S115 C65STALL: parts of hooks
  double after_release = 0;                    // S115 HOOKWAIT: the record's build after the release (not in hooks)
};
inline WaitsMs TakeWaits() {
  WaitTotals& w = t_waits;
  WaitsMs r;
  r.barrier = double(w.barrier - w.taken_barrier) / 1e6, r.fence = double(w.fence - w.taken_fence) / 1e6, r.hooks = double(w.hooks - w.taken_hooks) / 1e6;
  r.hooks_present = double(w.hooks_present - w.taken_hooks_present) / 1e6, r.hooks_vdswap = double(w.hooks_vdswap - w.taken_hooks_vdswap) / 1e6;
  r.after_release = double(w.after_release - w.taken_after_release) / 1e6;
  w.taken_barrier = w.barrier, w.taken_fence = w.fence, w.taken_hooks = w.hooks;
  w.taken_hooks_present = w.hooks_present, w.taken_hooks_vdswap = w.hooks_vdswap;
  w.taken_after_release = w.after_release;
  return r;
}

// Our present hooks' wall time on this thread, CPU included, into t_waits.hooks (one clock pair per present each: the hook of sub_82CB37C0 times its own work before the
// original as a plain pair; VdSwapOverride times the det barrier before FrameStats::OnSwap as a pair and the rest after it with this timer). Always on, like the waits above.
struct HookTimer {
  uint64_t t0 = NowNs();
  HookTimer() = default;
  ~HookTimer() { t_waits.hooks += NowNs() - t0; }
  HookTimer(const HookTimer&) = delete;
  HookTimer& operator=(const HookTimer&) = delete;
};

// sub_82BB5BE8's hook (replay_watch.h): once per frame.
inline void WalkAddReader(ThreadSums& s) {  // F1: the reader's draw / present time that ran since the walk's start / last cut
  if (!g_reader_read) return;
  const ReaderNs r = g_reader_read();
  s.c.reader_draw_in_walk += r.draw >= s.walk_reader.draw ? r.draw - s.walk_reader.draw : 0;
  s.c.reader_present_in_walk += r.present >= s.walk_reader.present ? r.present - s.walk_reader.present : 0;
  s.walk_reader = r;
}
inline void WalkBegin() {
  if (!g_on.load(std::memory_order_relaxed)) return;
  t_sums.in_walk = true;
  if (g_reader_read) t_sums.walk_reader = g_reader_read();
  t_sums.walk_start = NowNs();
}
inline void WalkEnd() {
  ThreadSums& s = t_sums;
  if (!s.in_walk) return;  // (opened while off, or already ended)
  s.c.walk += NowNs() - s.walk_start;
  WalkAddReader(s);
  s.in_walk = false;
}
inline void WalkCut() {  // at a frame boundary inside the walk: the walk so far belongs to this row
  ThreadSums& s = t_sums;
  if (!s.in_walk) return;
  const uint64_t now = NowNs();
  s.c.walk += now - s.walk_start;
  s.walk_start = now;
  WalkAddReader(s);
}

// The walk of one hook call, whichever way it leaves (W3's native loop returns early; the recompiled walk falls through).
struct WalkScope {
  WalkScope() { WalkBegin(); }
  ~WalkScope() { WalkEnd(); }
  WalkScope(const WalkScope&) = delete;
  WalkScope& operator=(const WalkScope&) = delete;
};

// gpu_timeline.h's gwait_b / gwait_e (a wait: per frame a handful). S112 ENDFREEZE: t_waits always; t_sums only with the split on.
inline void FenceBegin() {
  const uint64_t now = NowNs();
  t_waits.fence_start = now;
  if (!g_on.load(std::memory_order_relaxed)) return;
  t_sums.fence_start = now;
}
inline void FenceEnd() {
  WaitTotals& w = t_waits;
  ThreadSums& s = t_sums;
  if (!w.fence_start && !s.fence_start) return;
  const uint64_t now = NowNs();
  if (w.fence_start) {
    w.fence += now - w.fence_start;
    w.fence_start = 0;
  }
  if (!s.fence_start) return;
  const uint64_t d = now - s.fence_start;
  s.fence_start = 0;
  s.c.fence += d;
  if (s.in_walk) s.c.fence_in_walk += d;
}

// barrier_probe.h's wait_begin / wait_end (sub_82C3BAE0: once per frame). S112 ENDFREEZE: t_waits always; t_sums only with the split on.
inline void BarrierBegin() {
  const uint64_t now = NowNs();
  t_waits.barrier_start = now;
  if (!g_on.load(std::memory_order_relaxed)) return;
  t_sums.barrier_start = now;
}
inline void BarrierEnd() {
  WaitTotals& w = t_waits;
  ThreadSums& s = t_sums;
  if (!w.barrier_start && !s.barrier_start) return;
  const uint64_t now = NowNs();
  if (w.barrier_start) {
    w.barrier += now - w.barrier_start;
    w.barrier_start = 0;
  }
  if (!s.barrier_start) return;
  s.c.barrier += now - s.barrier_start;
  s.barrier_start = 0;
}

// reader.h: around rdr_scene::live::EndFrame (in_walk is measured: it is only added to the walk's parts when the walk is open).
struct ScopedSceneEnd {
  uint64_t t0 = 0;
  ScopedSceneEnd() {
    if (g_on.load(std::memory_order_relaxed)) t0 = NowNs();
  }
  ~ScopedSceneEnd() {
    if (!t0) return;
    const uint64_t d = NowNs() - t0;
    t_sums.c.scene_end += d;
    if (t_sums.in_walk) t_sums.c.scene_end_in_walk += d;  // F1: EndFrame normally runs AFTER the walk (sub_82BB5CC0), outside it
  }
};

// FrameStats::OnSwap: this thread's cumulative counters now (the walk cut first).
inline Counters Gather() {
  WalkCut();
  Counters c = t_sums.c;
  if (g_reader_read) {
    const ReaderNs r = g_reader_read();
    c.reader_draw = r.draw;
    c.reader_present = r.present;
  }
  return c;
}

}  // namespace wwe2k14::frame_split
