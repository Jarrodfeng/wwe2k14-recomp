// trace_census_hook.hooks.cpp: the strong definitions of trace_census_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of trace_census_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "trace_census_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=41
REX_HOOK_RAW(sub_827F10C8) {
  wwe2k14::trace_census_hook::Note(trace_census::Site::FillNode, ctx, 0, 0);
  __imp__sub_827F10C8(ctx, base);
}
REX_HOOK_RAW(sub_82815840) {
  wwe2k14::trace_census_hook::Note(trace_census::Site::PlaneBlur, ctx, 0, 0);
  __imp__sub_82815840(ctx, base);
}
REX_HOOK_RAW(sub_827F9D88) {
  wwe2k14::trace_census_hook::Note(trace_census::Site::PlaneBind, ctx, ctx.r4.u32, ctx.r5.u32);   // r4 = controller, r5 = channel (STAGE_LIVE_WRITERS.md section 2)
  __imp__sub_827F9D88(ctx, base);
}
// SKIP-ORIGINAL: on an OURS frame the game's flash sprite pass is not drawn (ours draws kFxFlash rows: the comment inside); otherwise the original runs
REX_HOOK_RAW(sub_82C0F528) {
  // S103 C3: under Ours the game's flash sprite is not drawn (ours is: kFxFlash rows, flash_fx_core.h). Only the pass call is skipped: its caller sub_823B27F0 still runs the visibility test, the
  // done mark and the +52 flag around it (the writer reads that state), and ignores the result. Evidence the pass draws only flashes: run 10 (wwe2k14_078.log) 60 of 60 logged calls came from sub_823B27F0
  // (0x823B2BC8); no other caller of the method is known (first 60 calls of one entrance: [U] beyond that).
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::FlashPass)) {
    wwe2k14::trace_census_hook::Note(trace_census::Site::Flash, ctx, ctx.r3.u32, 0);
    return;
  }
  wwe2k14::trace_census_hook::Note(trace_census::Site::Flash, ctx, ctx.r3.u32, 0);
  __imp__sub_82C0F528(ctx, base);
}
// S103 A3 (bit 4, E4's finding + review round 6): the wrestler draw nodes install their EMBEDDED object through sub_82620488, which reaches sub_826203E8 only when ungated with an override word >= 0.
// Not every install ends in sub_8261FE90 (it returns without installing when its global is 0) and some skip it: THE writer of R is sub_82BCC018(G, src) = memcpy(R, src, 896), called by sub_8261FE90
// (src = obj + 48), directly by sub_823B27F0 (flash items, src = item + 64, after sub_826203E8) and by sub_827FD698 (two sites, src = item + 64). Hooking it sees exactly the copies that happen, with
// the SOURCE of every one (the block the model's draws will read). Nothing else hooks it (grep of src / config).
REX_HOOK_RAW(sub_82BCC018) {
  wwe2k14::light_index_hook::OnInstallObjectHook(ctx);   // r4 = src
  __imp__sub_82BCC018(ctx, base);
}
REX_HOOK_RAW(sub_826203E8) {
  wwe2k14::light_index_hook::OnInstallHook(ctx);   // S103 A3 (bit 4): (index, mode) -> the thread slot's current install (light_index_core.h)
  wwe2k14::trace_census_hook::Note(trace_census::Site::LightInstall, ctx, ctx.r3.u32, ctx.r4.u32);   // index, mode (INPUTS_A2.md)
  __imp__sub_826203E8(ctx, base);
}
REX_HOOK_RAW(sub_82812E90) {
  wwe2k14::trace_census_hook::Note(trace_census::Site::CircleDraw, ctx, 0, 0);
  __imp__sub_82812E90(ctx, base);
}
