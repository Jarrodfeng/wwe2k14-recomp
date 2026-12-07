// jukebox_custom.hooks.cpp: the strong definitions of jukebox_custom.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of jukebox_custom.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "jukebox_custom.h"

//@ hook_units: mark replaces=1 wrap=0 lines=62
// The page's enter: a new jukebox opens on the game's tab.
REX_HOOK_RAW(sub_82B3AAB8) {
  wwe2k14::jukebox_custom::g_obj = ctx.r3.u32;
  wwe2k14::jukebox_custom::g_page = 0;
  ++wwe2k14::jukebox_custom::g_visit;
  __imp__sub_82B3AAB8(ctx, base);
}

// The page's destructor: forget it.
REX_HOOK_RAW(sub_82B396E0) {
  if (ctx.r3.u32 == wwe2k14::jukebox_custom::g_obj.load()) {
    wwe2k14::jukebox_custom::g_obj = 0;
    wwe2k14::jukebox_custom::g_page = 0;
  }
  __imp__sub_82B396E0(ctx, base);
}

// The list builder: on our tab, our rows replace the game's in its own array (any rebuild the game asks for keeps our tab).
REX_HOOK_RAW(sub_82B397B8) {
  using namespace wwe2k14::jukebox_custom;
  const uint32_t self = ctx.r3.u32;
  __imp__sub_82B397B8(ctx, base);
  if (g_page.load() != 1 || !PageIsOurs(base, self) || W(base, self + 12) != 0) return;
  std::lock_guard lock(g_mutex);
  if (!OverlayRowsLocked(base, self)) g_page = 0;
}

// The page's input on our tab (main list, not busy): A / LB / RB run the game's own handler (it flips one row / ticks every row /
// unticks every row; its flag writer ignores our indexes), then the saved choice follows the rows (and the menu playlist is rebuilt,
// S112 JUKEPLAY); PLAY (CB_InputSub2) runs the game's own preview for a row armed by ArmPreview (src\jukebox_play.h turns the preview's
// track into the custom one). The game's tab: the original only.
// SKIP-ORIGINAL: PLAY on the CUSTOM MUSIC tab is dropped when there is nothing to preview (the placeholder, or no player); every other press runs the original
REX_HOOK_RAW(sub_82B3A4B8) {
  using namespace wwe2k14::jukebox_custom;
  const uint32_t self = ctx.r3.u32, act = ctx.r4.u32;
  if (g_page.load() != 1 || !PageIsOurs(base, self) || W(base, self + 8) == 1 || W(base, self + 12) != 0) {
    return __imp__sub_82B3A4B8(ctx, base);
  }
  const std::string name = ActionName(base, act);
  if (name == "cb_inputsub2" && !ArmPreview(base, self)) {
    ctx.r3.u64 = self;
    return;
  }
  const bool ticks = name == "cb_inputdecision" || name == "cb_inputl1" || name == "cb_inputr1";
  __imp__sub_82B3A4B8(ctx, base);
  if (ticks && AfterTicks(base, self) && g_choice_changed) g_choice_changed(ctx, base);
}

// A UIPR page's command records (every page, each running update): after the game ran them, on the open jukebox (main list, not
// busy) LT turns to the previous tab, RT to the next. The page is the frame's owner (sub_82B55968 sends the page's events to the
// frame [page+1056]); its input object is page+924, the one sub_82B44F40 reads.
REX_HOOK_RAW(sub_82B584F8) {
  using namespace wwe2k14::jukebox_custom;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_82B584F8(ctx, base);
  const uint32_t self = g_obj.load();
  if (!self || W(base, page + 1056) != self || !PageIsOurs(base, self)) return;
  if (W(base, self + 8) != 0 || W(base, self + 12) != 0) return;
  const bool lt = CallGuest(ctx, base, sub_82B44F40, page, kLogicalLt) != 0;
  const bool rt = CallGuest(ctx, base, sub_82B44F40, page, kLogicalRt) != 0;
  if (lt != rt) SwitchPage(ctx, base, self, lt ? kPressLt : kPressRt);
}
