// wwe2k14 - S115 ENTRSYNC glue (docs\research\s115\ENTRSYNC.md): the rule of entrance_sync_core.h on the game. Included by
// src\pacing_hooks.hooks.cpp: the scene start (the halve call at 0x82331778), every presented frame (the end-of-frame word check at 0x82BA85E8)
// and the scene end (the restore calls at 0x8232F80C and 0x82330BC8); and by src\scene_start_wait_hooks.hooks.cpp: the entrance's own start
// (its part's first update, sub_8232E1E8; S115 ENTR30 review).
//
// Threads: the start and the end run on the game's update thread (CGameMainThread calls the halve / restore, frame_pacing.md run 276); the frame
// hook on the render thread inside sub_82BA84E8, which runs after the barrier wait and before the release (sub_82BB5CC0, frame_pacing.md S102 U1),
// so the update thread is waiting at the barrier while the frame hook writes the timing block. The mutex only keeps the clock whole.
// Replay mode (det) keeps the lever alone, as before (the replays' references were taken that way), and writes nothing.
#pragma once

#include <rex/cvar.h>
#include <rex/det.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>

#include "entrance_sync_core.h"
#include "guest_frame.h"   // g_guest_frame
#include "lever_scene.h"   // g_lever_scene: cleared when the scene moves to the game's 30

REXCVAR_DECLARE(bool, wwe2k14_entrance_rate_follow);

namespace wwe2k14::entrance_sync {

inline std::mutex g_mu;
inline Clock g_clock;
inline int64_t g_last_present_ns = 0;  // the render thread's own

inline int64_t NowNs() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline uint32_t Ld(uint32_t a) { return rex::memory::load_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<const uint8_t*>(a)); }
inline float LdF(uint32_t a) {
  const uint32_t v = Ld(a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
inline void St(uint32_t a, uint32_t v) { rex::memory::store_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(a), v); }
inline uint64_t Frame() { return g_guest_frame.load(std::memory_order_relaxed); }

// The halve call at 0x82331778 is about to run. lever = wwe2k14_entrance_60fps. True = skip it (the scene runs at 60).
inline bool SceneStart(bool lever) {
  if (rex::det::Enabled()) return lever;
  std::lock_guard<std::mutex> lock(g_mu);
  const bool skip = OnStart(g_clock, lever, REXCVAR_GET(wwe2k14_entrance_rate_follow));
  if (g_clock.start == Start::kThirtyHeld) {
    REXLOG_INFO("[wwe2k14][entrsync] frame {}: scene start at the game's own 30 fps, not our 60: an earlier scene of this run fell behind its "
                "music and tron at 60 (--wwe2k14_entrance_rate_follow=false keeps 60)",
                Frame());
  }
  return skip;
}

// Every presented frame, at 0x82BA85E8 (r10 = the frame-rate word the end-of-frame code is about to compare with its copy).
inline void OnPresent(PPCRegister& r10) {
  const int64_t now = NowNs();
  const int64_t last = g_last_present_ns;
  g_last_present_ns = now;
  if (last == 0 || rex::det::Enabled()) return;
  std::lock_guard<std::mutex> lock(g_mu);
  if (!g_clock.open) return;
  const double step = double(LdF(kBlock + kOffStepS));
  // Review: g_lever_scene too: our skip of THIS scene's halve still stands (every one of the 15 restore sites clears it, pacing::Restore). The clock
  // closes at only two of them (SceneEnd); without this a clock left open (a sequence exit that takes its halve branch, which begins at 30) would
  // count a later 60 (a match) as this scene and write the halve's words into it. With it, the words are written only where the game itself would be at 30.
  const bool own60 = g_lever_scene.load(std::memory_order_relaxed) && Ld(kBlock + kOffWord) == 60 && LdF(kBlock + kOffTick) == 1.0f;
  if (!OnFrame(g_clock, double(now - last) * 1e-9, step, own60, REXCVAR_GET(wwe2k14_entrance_rate_follow))) return;
  for (const HalveWrite& w : kHalve30) St(kBlock + w.off, w.Bits());
  // The end-of-frame code compares r10 with its copy (0x82BA85E8), stores it, re-reads the word and sets the present interval 2 for 30
  // (0x82BA85F0..0x82BA8638): the same frame the game's own halve would take effect in.
  r10.u32 = 30;
  g_lever_scene.store(false);
  const double fps = g_clock.wall60_s > 0.0 ? double(g_clock.frames60) / g_clock.wall60_s : 0.0;
  REXLOG_INFO("[wwe2k14][entrsync] frame {}: the picture is {:.2f} s behind the music and the tron after {:.1f} s at {:.1f} fps (60 not held): "
              "the game's own 30 fps from here (the halve's seven words); sustained {:.1f} fps (hitches and the first second left out): {}",
              Frame(), g_clock.drift_at_switch_s, g_clock.wall60_s, fps, g_clock.steady_fps_at_switch,
              g_clock.held_learned ? "every later scene of this run starts at 30"
                                   : "hitches, not the device's rate: the next scene starts at 60 again");
}

// S115 ENTR30 review: a part's first update ran its start (sub_8232E1E8 -> slot 4, part +124 0 -> 1; game update thread): the entrance's own clock
// starts here, so the rule counts from this frame on (entrance_sync_core.h OnBegin), not from the halve call before the loading card.
inline void PartStarted() {
  if (rex::det::Enabled()) return;
  std::lock_guard<std::mutex> lock(g_mu);
  OnBegin(g_clock);
}

// A restore call at the scene's end (0x8232F80C the state handler, 0x82330BC8 the sequence exit), before it runs: the line the next report shows.
inline void SceneEnd(uint32_t site) {
  if (rex::det::Enabled()) return;
  std::lock_guard<std::mutex> lock(g_mu);
  if (!g_clock.open) return;
  const Clock& c = g_clock;
  const double drift = c.wall_s - c.picture_s;
  const double fps60 = c.wall60_s > 0.0 ? double(c.frames60) / c.wall60_s : 0.0;
  const double fps = c.wall_s > 0.0 ? double(c.frames) / c.wall_s : 0.0;
  const char* how = c.start == Start::kThirtyOwn    ? "the game's 30 throughout (our 60 fps entrance off)"
                    : c.start == Start::kThirtyHeld ? "the game's 30 throughout (an earlier scene fell behind at 60)"
                    : c.switched                    ? "60, then the game's 30"
                                                    : "60 throughout";
  REXLOG_INFO("[wwe2k14][entrsync] scene end frame {} (restore 0x{:08X}): picture {:.2f} s of game time, music / tron {:.2f} s of wall time "
              "(the music also loses the silence the [audio] line counts), behind by {:.2f} s (most {:.2f}); {}; {} frames, {:.1f} fps "
              "({:.1f} fps over {:.1f} s at 60); {} frames before the entrance's own start not counted{}",
              Frame(), site, c.picture_s, c.wall_s, drift, c.max_drift_s, how, c.frames, fps, fps60, c.wall60_s, c.frames_before,
              c.began ? "" : " (its part never started: nothing counted)");
  OnEnd(g_clock);
}

}  // namespace wwe2k14::entrance_sync
