// wwe2k14 - frame pacing, Step 0 of docs/systems/frame_pacing.md "Safe experiment for 60 fps entrances".
// Mostly log only. Two hooks change the game: the entrance-60 skip of the halve call at 0x82331778
// (--wwe2k14_entrance_60fps) and the late-frame threshold (--wwe2k14_late_frame_threshold, Session 73: r4 replaced).
// Hooks: config/s7_pacing_hooks.toml.
//
// Goal: name the exact call that sets the frame-rate word to 30 in entrances, with guest frame numbers to line up
// against logs/timeline_NNN.csv and logs/frames_NNN.csv.
//
// Timeline events (written only when --wwe2k14_timeline=true; values are hex in the CSV like every other event):
//   fps_word     a = frame-rate word (0x8392DC40), b = the end-of-frame code's copy of it (engine +472),
//                c = guest frame. Only when the word differs from the last one seen here or from that copy (the
//                frame on which the game re-sets the present interval), plus the first presented frame.
//   fps_halve    a call to sub_82BB6D50 is about to run. a = call-site address (the site id), b = word before the
//   fps_restore  call, c = guest frame. Same for sub_82BB6DF0. Every call, including no-op ones.
//   fps_thresh   the late-frame threshold setter sub_82CAA838 ran with a new value. a = value passed (low 7 bits are
//                used), b = D3D device, c = guest frame.
// Log lines, prefix [wwe2k14][pacing] (off with --wwe2k14_pacing_log=false): every word change seen at the end of a
// frame; every halve/restore call that will change the word; the first kMaxNoopLines no-op calls per site, then
// only a count (shown as "call #n" in that site's later lines; each call is also a timeline event when the
// timeline is on); every new threshold value.
//
// "Guest frame" = g_guest_frame (frame_stats.h, VdSwap calls so far). The halve/restore calls run wherever the
// game calls them (probably the update thread; the timeline records the host thread id), so their frame number is
// "frames presented so far" at that moment. At the end-of-frame hook the present has just returned; statically,
// both present paths (sub_82CB3F28, sub_82C227E8) go through sub_82CB37C0, the function that calls VdSwap.
//
// Whether a halve/restore call will change the word is predicted from the callees' code (Session 7 listing of
// sub_82BB6D50 and sub_82BB6DF0): halve changes 60 -> 30 and 50 -> 25, nothing else; restore changes 30 -> 60
// and 25 -> 50 unless the lock flag 0x8392DC44 is non-zero. The fps_word line at the end of the frame confirms it.
//
// Cost: the end-of-frame hook runs once per presented frame (one atomic load and two compares when nothing
// changed). The halve/restore/threshold hooks run only when the game calls those routines.

#pragma once

#include <rex/cvar.h>
#include <rex/det.h>  // Session 73: the late-frame threshold stays the game's in replay mode
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/perf/timeline.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <algorithm>
#include <atomic>
#include <cstdint>

#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "lever_scene.h"   // S110 FLASHHOLD

REXCVAR_DECLARE(bool, wwe2k14_pacing_log);

namespace wwe2k14::pacing {

// Timing block (db/frame_pacing.json video_timing_block). Its base is built as a lis/addi pair in sub_82BB6D50,
// sub_82BB6DF0 and sub_82BA84E8 (Session 7 listing: 0x83930000 - 0x23C8 = 0x8392DC38).
constexpr uint32_t kTimingBlock = 0x8392DC38;
constexpr uint32_t kFrameRateWord = kTimingBlock + 8;  // 0x8392DC40
constexpr uint32_t kLockFlag = kTimingBlock + 12;      // 0x8392DC44: the restore routine returns at once if non-zero
constexpr uint32_t kMaxNoopLines = 8;                  // per call site
constexpr uint32_t kNone = 0xFFFFFFFFu;                // "nothing seen yet"

enum class Kind { kHalve, kRestore };

inline uint32_t ReadGuestU32(uint32_t address) {
  return rex::memory::load_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<const uint8_t*>(address));
}

inline uint32_t GuestFrame() {
  return static_cast<uint32_t>(g_guest_frame.load(std::memory_order_relaxed));
}

// End-of-frame hook state (render command thread only; atomics so a stray caller can't tear them).
inline std::atomic<uint32_t> g_last_word{kNone};
// Threshold hook state.
inline std::atomic<uint32_t> g_last_threshold{kNone};
inline std::atomic<uint32_t> g_threshold_calls{0};

// What the callee will store, from its code: 0 = no change.
inline uint32_t PredictedWord(Kind kind, uint32_t word, uint32_t lock) {
  if (kind == Kind::kHalve) return word == 60 ? 30 : word == 50 ? 25 : 0;
  if (lock != 0) return 0;
  return word == 30 ? 60 : word == 25 ? 50 : 0;
}

// One instantiation per call site, so each site has its own call counter.
template <uint32_t kSite>
void OnRateCall(Kind kind, uint32_t caller) {
  static std::atomic<uint32_t> calls{0};
  static std::atomic<uint32_t> noop_lines{0};
  const uint32_t word = ReadGuestU32(kFrameRateWord);
  const uint32_t frame = GuestFrame();
  const uint32_t n = calls.fetch_add(1, std::memory_order_relaxed) + 1;
  const bool halve = kind == Kind::kHalve;
  rex::perf::timeline::Record(halve ? "fps_halve" : "fps_restore", kSite, word, frame);
  if (!REXCVAR_GET(wwe2k14_pacing_log)) return;
  const uint32_t lock = halve ? 0 : ReadGuestU32(kLockFlag);
  const uint32_t next = PredictedWord(kind, word, lock);
  if (next != 0) {
    REXLOG_INFO("[wwe2k14][pacing] frame {}: {} call at 0x{:08X} (sub_{:08X}) changes the word {} -> {} "
                "(call #{} from this site)",
                frame, halve ? "halve" : "restore", kSite, caller, word, next, n);
    return;
  }
  const uint32_t line = noop_lines.fetch_add(1, std::memory_order_relaxed) + 1;
  if (line > kMaxNoopLines) return;
  // On the last line, say where the later no-op calls go. The timeline is off by default, and then they are only
  // counted: the count shows up as "call #n" in this site's later lines.
  const char* tail = "";
  if (line == kMaxNoopLines) {
    tail = rex::perf::timeline::Enabled()
               ? "; further no-op calls from this site are not logged (each one is still a timeline event)"
               : "; further no-op calls from this site are not logged, only counted (the count shows as call #n "
                 "in this site's later lines; --wwe2k14_timeline=true records each one)";
  }
  REXLOG_INFO("[wwe2k14][pacing] frame {}: {} call at 0x{:08X} (sub_{:08X}), word {}{}: no change (call #{} from "
              "this site){}",
              frame, halve ? "halve" : "restore", kSite, caller, word, lock ? ", lock flag set" : "", n, tail);
}

template <uint32_t kSite>
void Halve(uint32_t caller) {
  OnRateCall<kSite>(Kind::kHalve, caller);
}

// S110 FLASHHOLD (review F1): every restore call puts the game back at 60 (30 -> 60 even where ours already is 60), so the scene is no longer one the game runs at
// 30: the lever-scene flag clears here, at all 15 sites, not at three named ones (the sequence exit takes the HALVE 0x82330BC0 when it began at 30, and the
// Create-a-Story screen restores at 0x82A49C58 every frame). The lock flag makes the game's call a no-op: then the game stays where it was and so does the flag.
template <uint32_t kSite>
void Restore(uint32_t caller) {
  OnRateCall<kSite>(Kind::kRestore, caller);
  if (ReadGuestU32(kLockFlag) == 0) {
    g_lever_scene.store(false);
    g_lever_began.store(false);  // S115 ENTRSYNC review: the scene that began at our 60 ends with it
  }
}

}  // namespace wwe2k14::pacing

// Mid-asm hooks (config/s7_pacing_hooks.toml). Global, non-inline: the generated code declares them extern, and
// this header is only included from main.cpp.

// hooks: pacing_hooks.hooks.cpp
// Session 73 (Jarrod: "the first second or two of everything, entrances, matches starting, runs in slow motion"):
// the game sets its D3D late-frame threshold to 0 at boot, so every frame that misses its vblank waits a whole extra
// one (docs/systems/frame_pacing.md finding 3): a scene start's slightly late frames become 33.3 ms each, half speed.
// >= 0 replaces the value the game passes (percent of a vblank period a frame may be late and still flip at once).
// DEFAULT 100 (Session 73, PC A/B runs 4685-4689, normal speed, one lane): a late frame flips when it is ready (20-25
// ms) instead of at the next vblank (33.3 ms); the entrance start's first 0.5 s 0.82-0.86 -> 0.95 of real time, frames
// of 30-40 ms over a run 34-36 -> 9. The presenter shows whole frames, so no tearing. Replay mode (det) keeps the
// game's 0: its flips are on the det vblank grid, and the replays' picture references were taken that way.
REXCVAR_DECLARE(int32_t, wwe2k14_late_frame_threshold);

// Session 7 prep experiment: 0x82331778 is the one call that switches every entrance to 30 fps (run 126). With
// --wwe2k14_entrance_60fps=true the hook returns true and the generated code jumps over the call
// (jump_address_on_true = 0x8233177C in config/s7_pacing_hooks.toml), so the word stays 60: the game's own 60 fps
// mode (step 1/60 s, present interval 1). Read when the call is about to run (entrance start). Default off.
REXCVAR_DECLARE(bool, wwe2k14_entrance_60fps);
