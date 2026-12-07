// replay_watch.hooks.cpp: the strong definitions of replay_watch.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of replay_watch.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "replay_watch.h"
#include "frame_split.h"                     // S115 HUBSPLIT: frame_split::WalkScope (it came through frame_stats.h before)
#include "renderer_adapter/rdr_switches.h"   // S115 HUBSPLIT: rdr_sw::BoolSeen and the kNf* switch ids (likewise)

//@ hook_units: mark replaces=1 wrap=0 lines=33
// render_cmd_replay_lists: one call per frame; the count starts again and the lists' bounds are kept.
// SKIP-ORIGINAL: with the native replay loop on (wwe2k14_nf_replay_loop) ReplayLists walks the lists instead of the recompiled walk; off runs the original
REX_HOOK_RAW(sub_82BB5BE8) {
  rdr_adapter::tail::The().FlushIfPending(rdr_adapter::tail::kAtWalk);  // S102 U1 (safety net; the release hook normally finished it): one relaxed load
  namespace rw = wwe2k14::replay_watch;
  wwe2k14::frame_split::WalkScope split_walk;  // S102 H3: the walk (the native loop or the recompiled one) timed for the swap-thread split; one relaxed load when off
  const uint64_t guest_frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  // S102 W3 (review F1): the switches are read here, once per replay, as the table's PerFrame entries (a mid-run flip is logged "[switch] frame N" and
  // "[switch] seen frame N"); the raw cvar is only the answer before the table's first refresh.
  const bool loop_on = rdr_sw::BoolSeen(rdr_sw::kNfReplayLoop, REXCVAR_GET(wwe2k14_nf_replay_loop), guest_frame);
  const bool dispatch_on = rdr_sw::BoolSeen(rdr_sw::kNfRenderDispatch, REXCVAR_GET(wwe2k14_nf_render_dispatch), guest_frame);
  rw::t_native_dispatch = dispatch_on;
  rw::BeginReplay(base, ctx.r3.u32, REXCVAR_GET(wwe2k14_replay_guard));
  if (loop_on) {
    // `fast` = no per-record bookkeeping is on (the replay guard, the cost counters, the Android watch) and the dispatcher switch is on, so a record
    // other than op 81 goes straight to the native dispatcher.
#if defined(__ANDROID__)
    constexpr bool kFast = false;
#else
    const bool kFast = dispatch_on && !REXCVAR_GET(wwe2k14_replay_guard) && !wwe2k14::cost::On();
#endif
    wwe2k14::nf_replay::g_census.loop_on = loop_on, wwe2k14::nf_replay::g_census.dispatch_on = dispatch_on;
    wwe2k14::nf_replay::ReplayLists(ctx, base, kFast, dispatch_on);
    rw::CensusTick(guest_frame);
    return;
  }
  __imp__sub_82BB5BE8(ctx, base);
  if (dispatch_on) {  // the dispatcher switch alone also reports (the recompiled loop calls the hook, which counts what Dispatch took)
    wwe2k14::nf_replay::g_census.loop_on = loop_on, wwe2k14::nf_replay::g_census.dispatch_on = dispatch_on;
    rw::CensusTick(guest_frame);
  }
}


//@ hook_units: after=da39a3ee5e6b#12 replaces=0 wrap=0 lines=17
REX_HOOK_RAW(sub_82BB53D0) {
  namespace rw = wwe2k14::replay_watch;
#if defined(__ANDROID__)
  constexpr bool kWatch = true;
#else
  const bool kWatch = REXCVAR_GET(wwe2k14_replay_guard);
#endif
  rw::HookedDispatch(ctx, base, REXCVAR_GET(wwe2k14_replay_call_check), kWatch, REXCVAR_GET(wwe2k14_replay_guard), [&] {
    // S101 lane 83: replay cost per record by opcode (outermost dispatch only; the record's opcode is read only when the counters are on).
    wwe2k14::cost::ReplaySpan cost_span(wwe2k14::cost::On() ? rw::Be32(base, rw::Be32(base, ctx.r4.u32)) : 0u);
    if (rw::t_native_dispatch) {
      wwe2k14::nf_replay::Dispatch(ctx, base);  // S102 W3: the native interpreter (latched for this replay); its Fall ops run the recompiled one
    } else {
      __imp__sub_82BB53D0(ctx, base);
    }
  });
}
