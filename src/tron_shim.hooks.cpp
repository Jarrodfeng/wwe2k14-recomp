// tron_shim.hooks.cpp: the strong definitions of tron_shim.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of tron_shim.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "tron_shim.h"

//@ hook_units: mark replaces=1 wrap=0 lines=124
// The entrance's tron request (sub_8234B038, docs\systems\video_tron.md): reads the tron id at +172 and sets the alpha
// flag for 500-545 / 550 / 685 / sub_82A9C990(id). --wwe2k14_tron_test_id swaps the id for the call only.
REX_EXTERN(__imp__sub_8234B038);
REX_HOOK_RAW(sub_8234B038) {
  const int32_t test = REXCVAR_GET(wwe2k14_tron_test_id);
  if (test < 0) {
    __imp__sub_8234B038(ctx, base);
    return;
  }
  const uint32_t obj = ctx.r3.u32;
  const uint32_t old = wwe2k14::tron_shim::Ld32(base, obj + 172);
  wwe2k14::tron_shim::St32(base, obj + 172, uint32_t(test));
  __imp__sub_8234B038(ctx, base);
  wwe2k14::tron_shim::St32(base, obj + 172, old);
  static std::atomic<uint32_t> logged{0};
  if (logged.fetch_add(1) < 4) REXLOG_INFO("[wwe2k14][tron_shim] tron test: entrance 0x{:08X} requests {} instead of {}", obj, test, old);
}

// The hooks: each passes anything that is not a shim handle to the game's Bink unchanged.
// SKIP-ORIGINAL: BinkOpen of one of our trons (TryOpen) returns our handle; any other name runs the game's Bink
REX_HOOK_RAW(sub_8359E140) {  // BinkOpen(name, flags) -> handle
  if (wwe2k14::mods::g_on) {
    if (uint32_t h = wwe2k14::tron_shim::TryOpen(base, ctx.r3.u32, ctx.r4.u32)) {
      ctx.r3.u64 = h;
      return;
    }
  }
  __imp__sub_8359E140(ctx, base);
}
// SKIP-ORIGINAL: BinkSetSpeakerVolumes on a shim handle does nothing; any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359BA60) {  // BinkSetSpeakerVolumes
  if (wwe2k14::tron_shim::Find(ctx.r3.u32)) return;
  __imp__sub_8359BA60(ctx, base);
}
// SKIP-ORIGINAL: BinkGetFrameBuffersInfo on a shim handle is answered by the shim; any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359AB88) {  // BinkGetFrameBuffersInfo(handle, block)
  if (auto* m = wwe2k14::tron_shim::Find(ctx.r3.u32)) {
    wwe2k14::tron_shim::FrameBuffersInfo(base, m, ctx.r4.u32);
    return;
  }
  __imp__sub_8359AB88(ctx, base);
}
// SKIP-ORIGINAL: BinkRegisterFrameBuffers on a shim handle is stored by the shim; any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359AC90) {  // BinkRegisterFrameBuffers(handle, block)
  if (REXCVAR_GET(wwe2k14_tron_shim_log) && ctx.r4.u32)
    wwe2k14::tron_shim::ProbeRegistered(base, ctx.r3.u32, ctx.r4.u32, wwe2k14::tron_shim::Find(ctx.r3.u32) != nullptr);
  if (wwe2k14::tron_shim::Find(ctx.r3.u32)) {
    wwe2k14::tron_shim::St32(base, ctx.r3.u32 + 224, ctx.r4.u32);
    return;
  }
  __imp__sub_8359AC90(ctx, base);
}
// SKIP-ORIGINAL: BinkDoFrame on a shim handle is done by the shim (returns 0); any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359E6E8) {  // BinkDoFrame(handle) -> 0
  if (auto* m = wwe2k14::tron_shim::Find(ctx.r3.u32)) {
    wwe2k14::tron_shim::DoFrame(base, m);
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_8359E6E8(ctx, base);
}
// SKIP-ORIGINAL: BinkWait on a shim handle is answered by the shim; any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359B430) {  // BinkWait(handle) -> 1 while too early
  const uint32_t handle = ctx.r3.u32, ret_to = uint32_t(ctx.lr), slot = ctx.r28.u32;  // S115 TIMINGDIAG: read before the call (the callee reuses lr)
  if (auto* m = wwe2k14::tron_shim::Find(handle)) {
    ctx.r3.u64 = wwe2k14::tron_shim::Wait(m);
    wwe2k14::timing_diag::Wait(base, ret_to, slot, handle, ctx.r3.u32, true);
    return;
  }
  __imp__sub_8359B430(ctx, base);
  wwe2k14::timing_diag::Wait(base, ret_to, slot, handle, ctx.r3.u32, false);  // log only (--wwe2k14_timing_log)
}
// SKIP-ORIGINAL: BinkNextFrame on a shim handle is done by the shim; any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359E6F0) {  // BinkNextFrame(handle)
  if (auto* m = wwe2k14::tron_shim::Find(ctx.r3.u32)) {
    wwe2k14::tron_shim::NextFrame(base, m);
    return;
  }
  __imp__sub_8359E6F0(ctx, base);
}
// SKIP-ORIGINAL: BinkGoto on a shim handle sets the shim's frame; any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359E8A8) {  // BinkGoto(handle, frame, flags)
  if (wwe2k14::tron_shim::Find(ctx.r3.u32)) {
    const uint32_t frames = wwe2k14::tron_shim::Ld32(base, ctx.r3.u32 + 8);
    const uint32_t f = ctx.r4.u32;
    wwe2k14::tron_shim::St32(base, ctx.r3.u32 + 12, (f >= 1 && f <= frames) ? f : 1);
    return;
  }
  __imp__sub_8359E8A8(ctx, base);
}
// SKIP-ORIGINAL: BinkClose on a shim handle is closed by the shim; any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359EBC8) {  // BinkClose(handle)
  if (wwe2k14::tron_shim::Find(ctx.r3.u32)) {
    wwe2k14::tron_shim::Close(base, ctx.r3.u32);
    return;
  }
  __imp__sub_8359EBC8(ctx, base);
}
// SKIP-ORIGINAL: BinkGetRealtime on a shim handle answers zeros (the stream throttle then does nothing); any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359B7D8) {  // BinkGetRealtime(handle, out, frames): zeros (the stream throttle then does nothing)
  if (wwe2k14::tron_shim::Find(ctx.r3.u32)) {
    if (ctx.r4.u32) std::memset(wwe2k14::tron_shim::GP(base, ctx.r4.u32), 0, 52);
    return;
  }
  __imp__sub_8359B7D8(ctx, base);
}
// SKIP-ORIGINAL: BinkControlBackgroundIO on a shim handle answers 0; any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359C1A8) {  // BinkControlBackgroundIO(handle, control)
  if (wwe2k14::tron_shim::Find(ctx.r3.u32)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_8359C1A8(ctx, base);
}
// SKIP-ORIGINAL: the per-track id on a shim handle answers 0 (never called for us); any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359BFC8) {  // per-track id (never called for us: 0 tracks)
  if (wwe2k14::tron_shim::Find(ctx.r3.u32)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_8359BFC8(ctx, base);
}
// SKIP-ORIGINAL: the per-track volume on a shim handle does nothing (never called for us); any other handle runs the game's Bink
REX_HOOK_RAW(sub_8359B9C8) {  // per-track volume (never called for us)
  if (wwe2k14::tron_shim::Find(ctx.r3.u32)) return;
  __imp__sub_8359B9C8(ctx, base);
}

// S115 TIMINGDIAG (src\timing_diag.h, --wwe2k14_timing_log): the movie thread's pass (movie_control_thread_loop sub_82806958) calls
// movie_service_slots sub_82806590 first and movie_throttle_stream_io sub_82806200 last inside the movie critical section 0x839293D0; each has
// that one call site, so their entry / exit bracket one pass. Pass-through: the game's function always runs, unchanged.
REX_EXTERN(__imp__sub_82806590);
REX_HOOK_RAW(sub_82806590) {  // movie_service_slots(backend): the pass starts
  wwe2k14::timing_diag::PassStart();
  __imp__sub_82806590(ctx, base);
}
REX_EXTERN(__imp__sub_82806200);
REX_HOOK_RAW(sub_82806200) {  // movie_throttle_stream_io(backend): the pass ends
  __imp__sub_82806200(ctx, base);
  wwe2k14::timing_diag::PassEnd();
}
