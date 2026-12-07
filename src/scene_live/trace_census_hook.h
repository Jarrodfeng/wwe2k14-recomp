// S103 lane T: census hooks (docs\renderer\TRACE_CENSUS.md). One hook per function; sub_827E9740 already has its hook (own_node_hook.h), whose first line calls Note. Each hook
// counts while the dev switch --wwe2k14_rdr_scene_census is on, logs one line [wwe2k14][census] on the first call, on every
// new (caller, a, b) key and every 600th call, and calls the original. No game state is touched. Remove a hook below to retire its census.
#pragma once

#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "../dev_build.h"    // IsDevBuild
#include "../guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "../run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "../renderer_game/scene_frame.h"
#include "scene_skip.h"   // S103 C3: the flash pass skip
#include "trace_census_core.h"
#include "light_index_hook.h"   // S103 A3 (bit 4)

REXCVAR_DECLARE(bool, wwe2k14_rdr_scene_census);

REX_EXTERN(__imp__sub_827F10C8);
REX_EXTERN(__imp__sub_82815840);
REX_EXTERN(__imp__sub_827F9D88);
REX_EXTERN(__imp__sub_82C0F528);
REX_EXTERN(__imp__sub_826203E8);
REX_EXTERN(__imp__sub_82BCC018);   // S103 A3 (bit 4, round 6): the real R writer (memcpy 896 bytes into the slot's render-camera record)
REX_EXTERN(__imp__sub_82812E90);

namespace wwe2k14::trace_census_hook {

inline trace_census::Table& T(trace_census::Site s) {
  static trace_census::Table tables[int(trace_census::Site::Count)];
  return tables[int(s)];
}

// a / b: the two argument registers that make a key with the caller (see the Site comments); the line prints them as hex.
inline void Note(trace_census::Site s, const PPCContext& ctx, uint32_t a, uint32_t b) {
  static const bool dev = wwe2k14::IsDevBuild();   // S103 P4F: DEV ONLY switch, +dev builds only (one cached bool)
  if (!dev || !REXCVAR_GET(wwe2k14_rdr_scene_census)) return;   // dev only, default off (review B2): the timed flips pay one load
  trace_census::Table& t = T(s);
  const trace_census::Result r = trace_census::Note(t, uint32_t(ctx.lr), a, b);
  if (r.log) REXLOG_INFO("[wwe2k14][census] {}", trace_census::Format(s, t, r, wwe2k14::g_guest_frame.load(std::memory_order_relaxed), 2));   // mode 2 (Ours): the line's mode field, as before
}

}  // namespace wwe2k14::trace_census_hook

// hooks: trace_census_hook.hooks.cpp
