// photo_mode.hooks.cpp: the strong definitions of photo_mode.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of photo_mode.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "photo_mode.h"

//@ hook_units: mark replaces=1 wrap=0 lines=30
// The pause menu's rows are handed to the base class (see the top of this file).
REX_HOOK_RAW(sub_82391928) {
  if (wwe2k14::photo::PauseItemOn() && uint32_t(ctx.lr) == 0x82385220) {
    using namespace wwe2k14::photo;
    if (ctx.r5.u32 == 7 && REXCVAR_GET(wwe2k14_photo_pause_test_moment) && FakeMomentRow(base, ctx.r3.u32))
      ctx.r5.u64 = 8;
    if (ctx.r5.u32 == 7 && AddPauseRow(base, ctx.r3.u32)) ctx.r5.u64 = 8;
    else if (ctx.r5.u32 == 8) SwapControlsRow(base, ctx.r3.u32);
  }
  // S111 RAMPMENU: the VISUAL PRESENTATION page's rows (page 3's filler sub_82385340): RAMP CAMERA after the seven (src/ramp_menu.h).
  if (uint32_t(ctx.lr) == wwe2k14::ramp_menu::kVpFillerRet) wwe2k14::ramp_menu::OnVpRows(ctx, base);
  __imp__sub_82391928(ctx, base);
}

// A on a pause row: PHOTO MODE becomes RETURN TO GAME for the game, and photo mode follows.
REX_HOOK_RAW(sub_823839D0) {
  using wwe2k14::gfx_menu::W;
  if (wwe2k14::photo::PauseItemOn()) {
    const uint32_t menu = ctx.r3.u32 - 28;
    if (ctx.r4.u32 == W(base, ctx.r3.u32 + 8) && W(base, menu) == wwe2k14::photo::kPauseMenuVtable) {
      const uint32_t sel = W(base, menu + 48), count = W(base, menu + 44);
      if (sel < count && sel < 8 && W(base, menu + 196 + 4 * sel) == wwe2k14::photo::kPhotoAction) {
        wwe2k14::gfx_menu::Put32(menu + 196 + 4 * sel, 0);
        wwe2k14::photo::g_enter_at = wwe2k14::g_guest_frame.load() + 40;
        REXLOG_INFO("[wwe2k14][photo] PHOTO MODE picked in the pause menu: the game resumes, photo mode in 40 frames");
      }
    }
  }
  __imp__sub_823839D0(ctx, base);
}
