// S111 SHOTORDER: which picture a `screenshot` step takes, and what it costs the route. Header-only, no game types; the unit is tools\shot\shot_order_unit.cpp. Users: src\input_script.h (OnFrame, Advance,
// SaveScreenshot), src\bookmark.h (TakeImpl), src\renderer_game\frame_tick.h (g_last_posted_tick), src\renderer_host\scene_host.cpp (ShotWants, the record's want). The note: docs\research\s111\SHOTORDER.md.
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
//
// The fault (probe MC_LEFT, run 7390): the picture of a screenshot was "the next present after the request", asked from a worker thread. The script step ended at once, so the step after it (a `cvar`, a `press`)
// ran in the SAME guest frame, before that present: the shot showed the state AFTER the next step (MC_RUNS' colour-tag table: every shot held the next row's value).
// The first fix (hold the step until the picture is taken) cost a run-dependent number of guest frames (the host's present + the worker's wake + the read-back), which shifts every route laid out at frame counts.
// The form (Jarrod's decision, 2026-11-28): the picture is EXACT and the cost is CONSTANT.
//  1. The request is made on the guest thread, at the step, and names the tick it wants: the step's OWN guest frame F (t_step_frame), the tick the guest posts at its next present (the present hook posts
//     g_guest_frame before VdSwap, and VdSwap's FrameStats::OnSwap moves g_guest_frame on only after that post, then runs the script: so a step at frame F is followed by the post of tick F). Every line above the
//     shot in the script is in the picture, every line below it is not, whatever the host's timing: the host serves the request from that tick's own draw (the copy riding it, no drain), or from the picture it
//     left in F when a copy in flight kept it from queuing one. A host cvar set above the shot is read by that draw (it starts after the post). (Main session, review of 2026-11-28: the first form named the
//     LAST tick posted, which left a `cvar` above the shot in the same frame out of the picture and raced a host cvar against the host's draw of that tick.)
//     A caller off the step (a bookmark key, any thread outside InputScript::OnFrame) names the last tick posted (g_last_posted_tick): the picture on screen now, servable without waiting for a present.
//     The `shot` verb's scene record names the same tick (SceneHost::RequestRecordSave's want), so record and picture are one frame.
//  2. A `screenshot` / `shot` / `record` step ENDS the step loop of its frame: the next step runs at F + 1, always exactly one frame later. Nothing waits for the host.
//  3. A `wait_frames N` directly after the shot counts from F (the shot's frame): `screenshot; wait_frames N` ends at F + N, as before.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>

namespace shot_order {

inline int g_plant = 0;   // unit only: 1 = the old order (the request names no tick: "the next present"); 2 = a stale marker is honoured (no one-frame rule); 4 / 5: see ShotWants; 8 = the first form (a step names the last tick posted)

// The guest_frame of the newest tick the guest posted to the scene host (frame_tick.h StreamFreePresentCore, before it posts). 0 = none yet / no host.
inline std::atomic<uint64_t> g_last_posted_tick{0};

// The guest frame of the script step running on THIS thread: InputScript::OnFrame sets it around its step loop (StepFrameScope); 0 on every other thread and outside it.
inline thread_local uint64_t t_step_frame = 0;
struct StepFrameScope {
  uint64_t prev;
  explicit StepFrameScope(uint64_t frame) : prev(t_step_frame) { t_step_frame = frame; }
  ~StepFrameScope() { t_step_frame = prev; }
  StepFrameScope(const StepFrameScope&) = delete;
  StepFrameScope& operator=(const StepFrameScope&) = delete;
};

// The tick a request made now wants: a script step its own frame (the tick posted next), any other caller the last tick posted; 0 = "the next present" (no tick posted yet off the step, or plant 1).
inline uint64_t Want(uint64_t last_posted, uint64_t step_frame) {
  if (g_plant == 1) return 0;
  return step_frame && g_plant != 8 ? step_frame : last_posted;
}
inline uint64_t WantNow() { return Want(g_last_posted_tick.load(std::memory_order_acquire), t_step_frame); }

// A keyed request answered with another tick's picture (`got` = the answer's guest frame, ~0 = unknown): what to say (null = nothing to say). Later = a copy in flight kept the host from reading that tick, so
// the steps after the shot may show; earlier = that tick never presented (the mailbox dropped it, it was not drawn, or it had no picture).
inline const char* Mismatch(uint64_t want, uint64_t got) {
  if (!want || got == ~0ull || got == want) return nullptr;
  return got > want ? "later: the steps after the shot may show" : "earlier: that tick never presented";
}

// ---- the step loop's side -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Set when a shot step ends (at frame F, the next step has index `next_index`); consumed by the very next step start (Advance's step-start block, which runs one frame later): a `wait_frames` at that index counts from F.
// A marker left by a script that ended (fail_if_file, a live `!stop`) is consumed by the next batch's FIRST step start (index 0, never a marker's next_index >= 1), so it cannot shift a later wait.
struct AfterShot {
  bool valid = false;
  size_t next_index = 0;
  uint64_t frame = 0;
};
inline void Ended(AfterShot& a, size_t next_index, uint64_t frame) { a = {true, next_index, frame}; }
// The start frame of the step at `index`, clearing the marker. Plant 2 (unit only): a wait_frames after a shot starts at its own frame (the first design's arithmetic: F + 1 + N).
inline uint64_t StartFrame(AfterShot& a, size_t index, bool is_wait_frames, uint64_t frame) {
  const AfterShot m = a;
  a.valid = false;
  if (g_plant == 2 || !m.valid || !is_wait_frames || m.next_index != index) return frame;
  return m.frame;
}

// ---- the host's side: which requests a draw / a drain may answer ---------------------------------------------------------------------------------------------------------------------------------------
// Requests have increasing tickets; each may name a tick (want, 0 = none: the next draw answers it). One picture answers a PREFIX of the unanswered tickets (an answer covers every ticket up to `covers`).
// Not thread safe: the host holds shot_mu_ around every call.
class ShotWants {
 public:
  void Add(uint64_t ticket, uint64_t want) { if (want) wants_[ticket] = want; }
  // The newest ticket T (> covered, <= requested) such that every ticket in (covered, T] can be answered by a picture of tick `up_to`: its want is <= up_to, or it names none and `unkeyed` is true.
  uint64_t Covers(uint64_t covered, uint64_t requested, uint64_t up_to, bool unkeyed) const {
    if (g_plant == 4) return requested > covered ? requested : 0;   // plant 4 (unit only): every request is answered by the next draw, the tick it names is ignored
    uint64_t covers = 0;
    for (uint64_t t = covered + 1; t <= requested; ++t) {
      auto it = wants_.find(t);
      const bool ok = it == wants_.end() ? unkeyed : it->second <= up_to;
      if (!ok) break;
      covers = t;
    }
    return covers;
  }
  // Before a draw replaces F (scene_host.cpp Handle's first serve; F holds tick `up_to`'s picture): the newest KEYED ticket that picture serves, with every ticket before it (an unkeyed one there takes F too:
  // it asked for the picture on screen). Unkeyed tickets after the last keyed one are left to the coming draw (its queued copy, no drain for them). 0 = none.
  // (review: an unkeyed request ahead of a keyed one, a clip frame or photo mode asked in the same frame, held the keyed one to the next draw: a later tick's picture.)
  uint64_t BeforeDraw(uint64_t covered, uint64_t requested, uint64_t up_to) const {
    if (g_plant == 5) return Covers(covered, requested, up_to, false);   // plant 5 (unit only): an unkeyed ticket ahead holds the keyed ones behind it
    uint64_t covers = Covers(covered, requested, up_to, true);
    while (covers > covered && !wants_.count(covers)) --covers;
    return covers > covered ? covers : 0;
  }
  void Prune(uint64_t covered) { wants_.erase(wants_.begin(), wants_.upper_bound(covered)); }
  size_t Size() const { return wants_.size(); }

 private:
  std::map<uint64_t, uint64_t> wants_;
};

}  // namespace shot_order
