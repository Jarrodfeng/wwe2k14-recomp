// The game side of the movie planes from guest memory (S103 lane P4; src\scene_live\movie_planes.h has the rules). Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// The existing plane-flush hook of sub_827FB540 (d3d_textures.hooks.cpp) calls OnFlush(base, set) before the original runs: the movie present has finished writing the display buffer by then. Read only: nothing is
// written to the guest, no register changes, no call is skipped, NO NEW HOOK. Armed always (S103 PN4; S115: the old dev switch is gone): every flush of every display set
// copies its display buffer into the store (about 1.3 MB for a 1280x400 movie with alpha).
// WHICH THREAD runs the flush is [U] (screen_planes_glue.h says the same): the store is mutex-guarded and the render thread never reads guest memory.
#pragma once
#include <atomic>
#include <cstdint>

#include "../dev_build.h"      // wwe2k14::IsDevBuild (a DEV ONLY switch is honoured by +dev builds only)
#include "../guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "../run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "../guest_read.h"    // GuestWordReadableFast
#include "wrestler_hook.h"    // wwe2k14::wrestlers::ReadGuest (the bounds- and fault-checked guest reader)
#include "movie_planes.h"

namespace wwe2k14::movie_planes_tap {

inline std::atomic<int> g_state{-1};   // -1 = not decided yet, 0 off, 1 on
inline bool Active() {
  const int s = g_state.load(std::memory_order_relaxed);
  if (s >= 0) return s != 0;
  const int v = 1;   // S103 PN4: the host's movie rows take their planes only from this store: armed always in a build without the stream (the ON build / player default: the line below, unchanged)
  g_state.store(v, std::memory_order_relaxed);
  return v != 0;
}
// ReadGuest page-checks off Windows and has the SEH on Windows (wrestler_hook.h).
inline bool ReadBase(uint32_t guest, void* dst, size_t n) { return wwe2k14::wrestlers::ReadGuest(guest, dst, n); }

// r3 = the display set (the flush hook's own argument).
inline void OnFlush(uint32_t set) {
  if (!Active()) return;
  rdr_scene::live::movieplanes::Store().OnFlush(&ReadBase, set, wwe2k14::g_guest_frame.load(std::memory_order_relaxed), &wwe2k14::wrestlers::ReadGuestRows);   // S108 RDS: a plane in one page check
}

}  // namespace wwe2k14::movie_planes_tap
