// title_logo_ext.hooks.cpp: the strong definitions of title_logo_ext.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of title_logo_ext.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "title_logo_ext.h"

//@ hook_units: mark replaces=1 wrap=0 lines=105
// When on the pick applies with no box (the check's own +0x238 path); off runs the original (the console's six boxes).
REX_HOOK_RAW(sub_83341060) {
  if (wwe2k14::title_logo_ext::Enabled()) {
    sub_83340FD8(ctx, base);
    return;  // SKIP-ORIGINAL: no limit box; the pick applies as the check's own no-box path (+0x238) applies it
  }
  __imp__sub_83341060(ctx, base);
}
// WRAP: the game's save page, then the plan for a title outside the console's rule.
REX_HOOK_RAW(sub_8333BA00) {
  namespace tl = wwe2k14::title_logo_ext;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_8333BA00(ctx, base);
  if (tl::Enabled()) tl::PlanSave(ctx, base, page);
}
// WRAP: with a plan, the game's image without its logo loop (mode word 0 around it), then the block / side / sidecar; else the original.
// The plan is read, not taken: the save update sub_83342288 (state 6) builds the image again on every update while the save request
// sub_8332A178 answers 0, and a rebuild without the plan would run the game's loop over the renumbered table (a loaded part numbered
// 8.. reads past the manager's 8 TGA words). The page's ctor hook replaces it (PlanSave erases first).
REX_HOOK_RAW(sub_83342020) {
  namespace tl = wwe2k14::title_logo_ext;
  const uint32_t page = ctx.r3.u32;
  tl::Plan plan;
  bool planned = false;
  if (tl::Enabled()) {
    std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
    const auto it = tl::g_plans.find(page);
    if (it != tl::g_plans.end()) plan = it->second, planned = true;
  }
  const uint32_t mgr = tl::Manager(base);
  if (!planned || !mgr) return __imp__sub_83342020(ctx, base);
  const uint32_t mode = tl::Ld32(base, mgr + tl::kMgrMode);
  tl::St32(base, mgr + tl::kMgrMode, 0);
  __imp__sub_83342020(ctx, base);
  tl::St32(base, mgr + tl::kMgrMode, mode);
  std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
  tl::BuildImage(ctx, base, page, plan);
}
// WRAP: the editor's own copies are freed first (the game frees its 8 words), then the game's load, then the side.
REX_HOOK_RAW(sub_8333F688) {
  namespace tl = wwe2k14::title_logo_ext;
  const uint32_t page = ctx.r3.u32;
  if (tl::Enabled()) {
    std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
    tl::FreeEditor(ctx, base, tl::Manager(base));
  }
  __imp__sub_8333F688(ctx, base);
  if (tl::Enabled()) tl::LoadEditor(ctx, base, page);
}
// WRAP: the game's per-part load; after the pass that ends it, the parts numbered 8..
REX_HOOK_RAW(sub_83339058) {
  namespace tl = wwe2k14::title_logo_ext;
  const uint32_t page = ctx.r3.u32, before = tl::Ld32(base, page + tl::kPageState);
  __imp__sub_83339058(ctx, base);
  if (tl::Enabled() && before != tl::kStatePartsDone && tl::Ld32(base, page + tl::kPageState) == tl::kStatePartsDone)
    tl::LoadPartsPastTable(ctx, base);
}
// Positions 8..14 when on are ours (the game's table holds 8 words); every other position runs the original.
REX_HOOK_RAW(sub_83336390) {
  namespace tl = wwe2k14::title_logo_ext;
  const uint32_t out = ctx.r3.u32, mgr = ctx.r4.u32, k = ctx.r5.u32;
  if (tl::Enabled() && k >= tl::kTableEntries && k < tl::kMaxParts) {
    uint32_t tex = 0;
    {
      std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
      if (tl::g_editor.mgr == mgr) tex = tl::g_editor.tex[k];
    }
    if (tex) tl::Call(ctx, base, sub_822FEF50, {out, tex});
    else std::memset(tl::At(base, out), 0, 8);  // the game's empty pair (+0x48..+0x6C)
    ctx.r3.u64 = out;
    return;  // SKIP-ORIGINAL: positions 8..14 lie past the game's 8-word texture table; the side's textures answer them
  }
  __imp__sub_83336390(ctx, base);
}
// WRAP: the editor's own copies and textures go before the game's teardown.
REX_HOOK_RAW(sub_83335548) {
  namespace tl = wwe2k14::title_logo_ext;
  if (tl::Enabled()) {
    std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
    tl::FreeEditor(ctx, base, ctx.r3.u32);
  }
  __imp__sub_83335548(ctx, base);
}
// WRAP: the block sub_83325C88 builds from is the one it checks at +0xC4; its hash is taken there (the game frees it before returning).
REX_HOOK_RAW(sub_833238C0) {
  namespace tl = wwe2k14::title_logo_ext;
  if (tl::t_match_armed && uint32_t(ctx.lr) == tl::kMatchCheckReturn && ctx.r3.u32) {
    tl::t_match_hash = tl::BlockHash(tl::At(base, ctx.r3.u32));
    tl::t_match_seen = true;
  }
  __imp__sub_833238C0(ctx, base);
}
// WRAP: the game's belt logo build, then the side pictures.
REX_HOOK_RAW(sub_83325C88) {
  namespace tl = wwe2k14::title_logo_ext;
  if (!tl::Enabled()) return __imp__sub_83325C88(ctx, base);
  const uint32_t obj = ctx.r3.u32;
  tl::t_match_armed = true, tl::t_match_seen = false;
  __imp__sub_83325C88(ctx, base);
  tl::t_match_armed = false;
  if (tl::t_match_seen) {
    std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
    tl::ExtendMatch(ctx, base, obj, tl::t_match_hash);
  }
}
