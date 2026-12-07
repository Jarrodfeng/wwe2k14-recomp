// wwe2k14 - S115 TIMINGDIAG (docs\research\s115\TIMINGDIAG.md; the missing lines of docs\research\s115\TRON_TIMING.md "Not measured"):
// two timing lines behind ONE dev switch, --wwe2k14_timing_log (off by default). Log only: nothing here changes what the game or our code does,
// and with the switch off every entry point is one cvar read and a return.
//   (8) the theme post: every Play_MUS_ post the game makes through the emitter post wrapper sub_82AA6300 or the global post wrapper
//       sub_82AA63A0 (our hooks in entrance_theme.hooks.cpp), whether or not a custom theme answers it:
//         [wwe2k14][music] post 'Play_MUS_NNNN' emitter 0xE frame F via slot|global
//   (a) the movie thread's pass (movie_control_thread_loop sub_82806958): its first call movie_service_slots sub_82806590 opens the pass, its
//       last call movie_throttle_stream_io sub_82806200 closes it (both inside the movie critical section, one call site each); every BinkWait
//       (sub_8359B430, called only from movie_advance_frames sub_82806158) in between adds its slot, result, the handle's read-pending word
//       (+72) and decoded frame (+16):
//         [wwe2k14][movie] pass N frame F start_us S end_us E dur_us D waits K: s0 h=0x.. wait=R pend=0x.. f=..; s1 ...
//       A pass with no BinkWait and under 1000 us is not logged (no movie playing: the thread still makes one pass a present).
// Lines leave through the one diagnostic sink (src\diag_log.h). Host clock: std::chrono::steady_clock, microseconds.
#pragma once

#include <rex/cvar.h>

#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "diag_log.h"
#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "guest_read.h"   // GuestWordReadableFast

REXCVAR_DECLARE(bool, wwe2k14_timing_log);

namespace wwe2k14::timing_diag {

// The return address of the one BinkWait call (movie_advance_frames sub_82806158 +0x64, the bl at 0x828061BC). At that call r28 holds the
// slot index the loop counts (mr r28,r26 = 0 at +0x18, addi r28,r28,1 at +0x90) and r31 the slot record whose +12 is the handle.
constexpr uint32_t kWaitReturn = 0x828061C0;
constexpr uint32_t kReadPending = 72;  // Bink handle +72: a frame read is pending (docs\research\s115\BINKAPI.md sections 3 and 4)
constexpr uint32_t kLastFrame = 16;    // Bink handle +16: the frame last decoded

inline bool On() { return REXCVAR_GET(wwe2k14_timing_log); }

inline uint64_t NowUs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

inline uint64_t Frame() { return g_guest_frame.load(std::memory_order_relaxed); }

// A big-endian guest word, or 0xFFFFFFFF when the page cannot be read.
inline uint32_t Word(uint8_t* base, uint32_t a) {
  if (a < 0x1000 || (a & 3) || !GuestWordReadableFast(a)) return 0xFFFFFFFFu;
  uint32_t v;
  std::memcpy(&v, base + a, 4);
  return std::byteswap(v);
}

// (8) Every Play_MUS_ post of the game's (via: "slot" = the emitter post wrapper, "global" = the global one, emitter 0).
inline void MusicPost(const char* name, uint32_t emitter, const char* via) {
  if (!On() || std::strncmp(name, "Play_MUS_", 9) != 0) return;
  diag::Print("[wwe2k14][music] post '%s' emitter 0x%X frame %llu via %s", name, emitter, (unsigned long long)Frame(), via);
}

// (a) One movie-thread pass. Written by the movie thread only (its three entry points run on it), so the state is the thread's own.
struct Pass {
  bool open = false;
  uint64_t start_us = 0;
  uint64_t n = 0;
  int waits = 0;
  size_t len = 0;
  char text[640] = {};
};

inline Pass& State() {
  thread_local Pass p;
  return p;
}

inline void PassStart() {
  if (!On()) return;
  Pass& p = State();
  p.open = true;
  p.start_us = NowUs();
  p.waits = 0;
  p.len = 0;
  p.text[0] = 0;
}

// After the BinkWait of one slot: ret_to / slot are ctx.lr / ctx.r28 read at the hook's entry; result = what BinkWait returned (1 = too early).
inline void Wait(uint8_t* base, uint32_t ret_to, uint32_t slot, uint32_t handle, uint32_t result, bool shim) {
  if (!On()) return;
  Pass& p = State();
  if (!p.open) return;  // outside a pass (the switch turned on mid-pass)
  ++p.waits;
  if (p.len + 96 >= sizeof(p.text)) return;  // (about eight slots fit; more are counted, not listed)
  const int s = ret_to == kWaitReturn ? int(slot) : -1;
  int w;
  if (shim) {
    w = std::snprintf(p.text + p.len, sizeof(p.text) - p.len, "%s s%d h=0x%08X wait=%u shim", p.len ? ";" : "", s, handle, result);
  } else {
    w = std::snprintf(p.text + p.len, sizeof(p.text) - p.len, "%s s%d h=0x%08X wait=%u pend=0x%X f=%u", p.len ? ";" : "", s, handle, result,
                      Word(base, handle + kReadPending), Word(base, handle + kLastFrame));
  }
  if (w > 0) p.len += size_t(w);
}

inline void PassEnd() {
  if (!On()) return;
  Pass& p = State();
  if (!p.open) return;
  p.open = false;
  const uint64_t end = NowUs();
  const uint64_t dur = end - p.start_us;
  const uint64_t n = ++p.n;
  if (p.waits == 0 && dur < 1000) return;
  diag::Print("[wwe2k14][movie] pass %llu frame %llu start_us %llu end_us %llu dur_us %llu waits %d:%s", (unsigned long long)n,
              (unsigned long long)Frame(), (unsigned long long)p.start_us, (unsigned long long)end, (unsigned long long)dur, p.waits, p.text);
}

}  // namespace wwe2k14::timing_diag
