// own_node_hook.hooks.cpp: the strong definitions of own_node_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of own_node_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "own_node_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=58
// SKIP-ORIGINAL: on an OURS frame, or when the shadow module is ours this frame, the node does not walk and only the install pair runs (KeepShadowInstall: OWN_THE_PASS.md 12 item 2); otherwise the original runs
REX_HOOK_RAW(sub_827E9740) {
  using namespace wwe2k14::own_node;
  wwe2k14::trace_census_hook::Note(trace_census::Site::ShadowNode, ctx, 0, 0);   // S103 T: census line (trace_census_hook.h), only while --wwe2k14_rdr_scene is not 0
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::ShadowModule)) {   // S103 H: the frame is OURS: the install pair alone (OWN_THE_PASS.md 12 item 2), no draw. The game's own off tests first (the node does nothing then)
    const uint32_t scene_node = ctx.r3.u32;
    if (!(Rd(base, scene_node + 22692) == 0 || Rd(base, scene_node + 284) == 2)) KeepShadowInstall(ctx, base, scene_node - 4);
    return;
  }
  const uint64_t guest_frame = Frame();
  if (!rdr_sw::BoolSeen(rdr_sw::kOwnShadowModule, REXCVAR_GET(wwe2k14_rdr_own_shadow_module), guest_frame)) {
    __imp__sub_827E9740(ctx, base);
    return;
  }
  const uint32_t node = ctx.r3.u32;   // saved: the original reuses r3
  // the game's own off switch first (the original's first two tests): the node does not walk, so there is nothing to decide
  if (Rd(base, node + 22692) == 0 || Rd(base, node + 284) == 2) {
    __imp__sub_827E9740(ctx, base);
    return;
  }
  if (Refused(true, false)) {
    __imp__sub_827E9740(ctx, base);
    return;
  }
  rdr_own::shadow_rim::RegisterInputs();
  const rdr_own::OwnedPassStamp st = rdr_own::DecideNode(rdr_own::Pass::ShadowModule, guest_frame, true);
  MaybeLog("shadow_module", st);
  if (st.decision != uint8_t(rdr_own::Decision::Ours)) {
    __imp__sub_827E9740(ctx, base);
    return;
  }
  KeepShadowInstall(ctx, base, node - 4);
}

// SKIP-ORIGINAL: on an OURS frame, or when the rim map is ours this frame, the rim walker does not run (OWN_SHADOW_RIM.md); otherwise the original runs
REX_HOOK_RAW(sub_827EA7B8) {
  using namespace wwe2k14::own_node;
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::RimMap)) return;   // S103 H: the frame is OURS: the rim walker writes no R word and restores the device state it touches (OWN_SHADOW_RIM.md)
  const uint64_t guest_frame = Frame();
  if (!rdr_sw::BoolSeen(rdr_sw::kOwnRimMap, REXCVAR_GET(wwe2k14_rdr_own_rim_map), guest_frame)) {
    __imp__sub_827EA7B8(ctx, base);
    return;
  }
  const uint32_t node = ctx.r3.u32;
  if (Rd(base, node + 76) == 0 || Rd(base, node + 84) != 0) {   // the game's own off switch (the original's first two tests)
    __imp__sub_827EA7B8(ctx, base);
    return;
  }
  if (Refused(false, true)) {
    __imp__sub_827EA7B8(ctx, base);
    return;
  }
  rdr_own::shadow_rim::RegisterInputs();
  const rdr_own::OwnedPassStamp st = rdr_own::DecideNode(rdr_own::Pass::Rim, guest_frame, true);
  MaybeLog("rim_map", st);
  if (st.decision != uint8_t(rdr_own::Decision::Ours)) __imp__sub_827EA7B8(ctx, base);
  // Ours: the node does not walk. Nothing else to run (see the header).
}
