// wwe2k14 - S111 WIRE: the creation suite's mouse families in ONE place, so the hook files carry one call each.
//   UI thread (src\mouse_menu.h Listener): OnMove / OnClick / OnRightClick / OnWheel, after its own gates (the switch, the OS mouse
//     held, a match). Each returns true when a family took the pointer event; the branches are ordered so a family whose screen is
//     not up returns false at once (a guest word or two):
//       move : colour square, Threads editor pages, Create-an-Arena list / tiles, Create-A-Story widgets, mixin pages
//       click: colour square, CAS tab bar (LB / RB indicators, tab icons), Threads editor pages, Create-an-Arena, story, mixin pages
//       right click: the colour square's revert (before the generic back)
//       wheel: the Create-an-Arena list / picker (one native UP / DOWN per notch)
//     (the CAS list rows keep their own branch in the Listener, right after these.)
//   Game thread: OnFill (src\mouse_press.h's fill post-hook, after its own step): notes the story / mixin page that has the input,
//     the colour square's axes (the editor's slider set is its own press step since S114 ARMCORES: mouse_editor SliderStep). OnTick
//     (src\mouse_menu.h's sub_823BD358 hook): the Create-an-Arena screen.
// Everything is behind the wwe2k14_mouse_menus switch and nothing runs in a match (the sequence id 9) except while the Create-A-Story
// editor runs there (src\mouse_story_gate.h, S111 FIXSTORY): the same gate as src\mouse_menu.h's listener.
// S114 MOUSECORE: the family hook table kFamilyHooks (a row per family with pointer code of its own, from
// src\mouse_rules\<family>_hooks.inc) is asked in table order right before the mixin pages, for the move, the click, the drag and
// the wheel (after the Create-an-Arena wheel); the wheel then goes to a rule page whose rows scroll. OnDrag (a move with the left
// button held; false = a plain move) and OnRelease (its release) come from the listener.
#pragma once

#include <rex/cvar.h>
#include <rex/ppc/context.h>

#include <cstdint>

#include "mouse_caa.h"
#include "mouse_caa_wheel.h"
#include "mouse_cas.h"
#include "mouse_cas_go.h"
#include "mouse_colour.h"
#include "mouse_editor.h"
#include "mouse_hit.h"
#include "mouse_mixin_page.h"
#include "mouse_press.h"
#include "mouse_story.h"
#include "mouse_story_gate.h"

// S114 MOUSECORE: a family's SDK code (its hook functions) lives in its own src\mouse_rules\<family>_sdk.h, included here when it
// exists (after every SDK header above), never in the host unit.
#if __has_include("mouse_rules/core_sdk.h")
#include "mouse_rules/core_sdk.h"
#endif
#if __has_include("mouse_rules/universe_a_sdk.h")
#include "mouse_rules/universe_a_sdk.h"
#endif
#if __has_include("mouse_rules/universe_b_sdk.h")
#include "mouse_rules/universe_b_sdk.h"
#endif
#if __has_include("mouse_rules/wm30_streak_sdk.h")
#include "mouse_rules/wm30_streak_sdk.h"
#endif
#if __has_include("mouse_rules/titles_sdk.h")
#include "mouse_rules/titles_sdk.h"
#endif
#if __has_include("mouse_rules/matchsetup_sdk.h")
#include "mouse_rules/matchsetup_sdk.h"
#endif
#if __has_include("mouse_rules/replay_sdk.h")
#include "mouse_rules/replay_sdk.h"
#endif
#if __has_include("mouse_rules/finisher_sdk.h")
#include "mouse_rules/finisher_sdk.h"
#endif
#if __has_include("mouse_rules/entrance_sdk.h")
#include "mouse_rules/entrance_sdk.h"
#endif
#if __has_include("mouse_rules/cas_values_sdk.h")
#include "mouse_rules/cas_values_sdk.h"
#endif
#if __has_include("mouse_rules/cas_grids_sdk.h")
#include "mouse_rules/cas_grids_sdk.h"
#endif
#if __has_include("mouse_rules/moveset_sdk.h")
#include "mouse_rules/moveset_sdk.h"
#endif
#if __has_include("mouse_rules/story_a_sdk.h")
#include "mouse_rules/story_a_sdk.h"
#endif
#if __has_include("mouse_rules/story_b_sdk.h")
#include "mouse_rules/story_b_sdk.h"
#endif
#if __has_include("mouse_rules/logo_sdk.h")
#include "mouse_rules/logo_sdk.h"
#endif
#if __has_include("mouse_rules/frontend_sdk.h")
#include "mouse_rules/frontend_sdk.h"
#endif
#if __has_include("mouse_rules/shop_sdk.h")
#include "mouse_rules/shop_sdk.h"
#endif
#if __has_include("mouse_rules/caa_sdk.h")
#include "mouse_rules/caa_sdk.h"
#endif
#if __has_include("mouse_rules/universe_c_sdk.h")
#include "mouse_rules/universe_c_sdk.h"
#endif
#if __has_include("mouse_rules/cab_sdk.h")
#include "mouse_rules/cab_sdk.h"
#endif
#if __has_include("mouse_rules/streak_sdk.h")
#include "mouse_rules/streak_sdk.h"
#endif
#if __has_include("mouse_rules/cas_grids_b_sdk.h")
#include "mouse_rules/cas_grids_b_sdk.h"
#endif
#if __has_include("mouse_rules/story_c_sdk.h")
#include "mouse_rules/story_c_sdk.h"
#endif
#if __has_include("mouse_rules/story_d_sdk.h")
#include "mouse_rules/story_d_sdk.h"
#endif
#if __has_include("mouse_rules/universe_d_sdk.h")
#include "mouse_rules/universe_d_sdk.h"
#endif
#if __has_include("mouse_rules/universe_e_sdk.h")
#include "mouse_rules/universe_e_sdk.h"
#endif
#if __has_include("mouse_rules/wm30_b_sdk.h")
#include "mouse_rules/wm30_b_sdk.h"
#endif
#if __has_include("mouse_rules/titles_b_sdk.h")
#include "mouse_rules/titles_b_sdk.h"
#endif
#if __has_include("mouse_rules/story_e_sdk.h")
#include "mouse_rules/story_e_sdk.h"
#endif
#if __has_include("mouse_rules/story_f_sdk.h")
#include "mouse_rules/story_f_sdk.h"
#endif
#if __has_include("mouse_rules/arena_sdk.h")
#include "mouse_rules/arena_sdk.h"
#endif
#if __has_include("mouse_rules/cas_misc_sdk.h")
#include "mouse_rules/cas_misc_sdk.h"
#endif
#if __has_include("mouse_rules/pickers_sdk.h")
#include "mouse_rules/pickers_sdk.h"
#endif
#if __has_include("mouse_rules/frontend_b_sdk.h")
#include "mouse_rules/frontend_b_sdk.h"
#endif
#if __has_include("mouse_rules/jukebox_sdk.h")
#include "mouse_rules/jukebox_sdk.h"  // S112 JUKEMOUSE: OPTIONS > MUSIC JUKEBOX (a UI-layout frame, no mixin page)
#endif

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus);

namespace wwe2k14::mouse_creation {

namespace mr = mouse_mixin_page_rules;

// S114 MOUSECORE: the family hook table (mouse_mixin_page_rules.h FamilyHook, RunHooks), the families in the order of kRules.
inline constexpr mr::FamilyHook kFamilyHooks[] = {
#include "mouse_rules/core_hooks.inc"
#include "mouse_rules/universe_a_hooks.inc"
#include "mouse_rules/universe_b_hooks.inc"
#include "mouse_rules/wm30_streak_hooks.inc"
#include "mouse_rules/titles_hooks.inc"
#include "mouse_rules/matchsetup_hooks.inc"
#include "mouse_rules/replay_hooks.inc"
#include "mouse_rules/finisher_hooks.inc"
#include "mouse_rules/entrance_hooks.inc"
#include "mouse_rules/cas_values_hooks.inc"
#include "mouse_rules/cas_grids_hooks.inc"
#include "mouse_rules/moveset_hooks.inc"
#include "mouse_rules/story_a_hooks.inc"
#include "mouse_rules/story_b_hooks.inc"
#include "mouse_rules/logo_hooks.inc"
#include "mouse_rules/frontend_hooks.inc"
#include "mouse_rules/shop_hooks.inc"
#include "mouse_rules/caa_hooks.inc"
#include "mouse_rules/universe_c_hooks.inc"
#include "mouse_rules/cab_hooks.inc"
#include "mouse_rules/streak_hooks.inc"
#include "mouse_rules/cas_grids_b_hooks.inc"
#include "mouse_rules/story_c_hooks.inc"
#include "mouse_rules/story_d_hooks.inc"
#include "mouse_rules/universe_d_hooks.inc"
#include "mouse_rules/universe_e_hooks.inc"
#include "mouse_rules/wm30_b_hooks.inc"
#include "mouse_rules/titles_b_hooks.inc"
#include "mouse_rules/story_e_hooks.inc"
#include "mouse_rules/story_f_hooks.inc"
#include "mouse_rules/arena_hooks.inc"
#include "mouse_rules/cas_misc_hooks.inc"
#include "mouse_rules/pickers_hooks.inc"
#include "mouse_rules/frontend_b_hooks.inc"
#include "mouse_rules/jukebox_hooks.inc"
    {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},  // the end (while no family has a row, the table is this row only)
};
constexpr int kFamilyHookCount = int(sizeof(kFamilyHooks) / sizeof(kFamilyHooks[0])) - 1;
inline bool Families(mr::HookEvent ev, float ux, float uy, int detents) {
  return mr::RunHooks(kFamilyHooks, kFamilyHookCount, ev, ux, uy, detents);
}

// The switch, and no match: sequence 9 holds the mouse except while the Create-A-Story editor runs there (S111 FIXSTORY).
inline bool On() { return REXCVAR_GET(wwe2k14_mouse_menus) && !mouse_story_gate::MatchHoldsMouse(); }

// UI thread.
inline bool OnMove(float ux, float uy) {
  if (!On()) return false;
  if (mouse_colour::OnMove(ux, uy)) return true;
  if (mouse_cas_go::Pending()) return true;  // a CAS tab click still walking wins over a row hover (mouse_cas OnMove, below)
  if (mouse_editor::OnMove(ux, uy)) return true;
  if (mouse_caa::OnMove(ux, uy)) return true;
  if (mouse_story::OnMove(ux, uy)) return true;
  if (Families(mr::HookEvent::Move, ux, uy, 0)) return true;  // S114 MOUSECORE: the family hook table
  return mouse_mixin_page::Up() && mouse_mixin_page::OnMove(ux, uy);  // only a move the page took (its cells / its pending click)
}
inline bool OnClick(float ux, float uy) {
  if (!On()) return false;
  if (mouse_colour::OnLeftClick(ux, uy)) return true;
  if (mouse_cas::Up() && mouse_cas_go::OnClick(ux, uy)) return true;
  if (mouse_editor::OnClick(ux, uy)) return true;
  if (mouse_caa::OnClick(ux, uy)) return true;
  if (mouse_story::OnClick(ux, uy)) return true;
  if (Families(mr::HookEvent::Click, ux, uy, 0)) return true;  // S114 MOUSECORE: the family hook table
  return mouse_mixin_page::AnyUp() && mouse_mixin_page::OnClick(ux, uy);  // S114 TABSTRIP: the side page's clicks too
}
inline bool OnRightClick() { return On() && mouse_colour::OnRightClick(); }
inline bool OnWheel(int detents) {
  if (!On()) return false;
  if (mouse_caa::OnWheel(detents)) return true;
  if (Families(mr::HookEvent::Wheel, 0, 0, detents)) return true;  // S114 MOUSECORE: the family hook table
  return mouse_mixin_page::OnWheel(detents);                         // a rule page whose rows scroll
}
// UI thread (S114 MOUSECORE): a move with the left button held (the listener asks it before OnMove; false = a plain move).
inline bool OnDrag(float ux, float uy) {
  if (!On()) return false;
  if (Families(mr::HookEvent::Drag, ux, uy, 0)) return true;
  return mouse_mixin_page::OnDrag(ux, uy);
}
// UI thread: the left button's release (a drag ends: the mixin pages' bar drag, and a family drag anchored at its press).
inline void OnRelease() {
  mouse_mixin_page::OnRelease();
#if __has_include("mouse_rules/cas_misc_sdk.h")
  mouse_cas_misc::OnRelease();  // S114 CASMISC review: the logo placement drag (cas_misc.h LogoDrag)
#endif
}

// Game thread: the tick of any mixin (REX_HOOK_RAW(sub_823BD358), r3 = the mixin).
inline void OnTick(uint32_t mixin) {
  if (mixin && On()) mouse_caa::NoteTick(mixin);
}
// Game thread: after the game's fill of mixin m for pad `pad` and the armed press (src\mouse_press.h).
inline void OnFill(PPCContext& ctx, uint8_t* base, uint32_t m, uint32_t pad) {
  if (!m || !On()) return;
  mouse_story::NoteFill(m, pad);
  mouse_mixin_page::OnFill(m, pad);
  mouse_colour::OnFillGame(m, pad, ctx, base);
#if __has_include("mouse_rules/jukebox_sdk.h")
  mouse_jukebox::OnFill(m);  // S112 JUKEMOUSE: the jukebox page's rows / track for the pointer
#endif
}
// Game thread (S114 MOUSECORE2): after the in-match list widgets' fill sub_824097A0 (src\mouse_pause.h's hook, after the pause and
// the question): a family's own press path into such a widget. The entrance editor's (src\mouse_rules\entrance_sdk.h OnFill, lane
// MS_ENTRANCE) is called when that file exists, so this compiles before and after it lands (the same __has_include as its include
// above); each callee gates itself (the menus switch, its own widget).
inline void OnInMatchFill(uint32_t w, uint32_t pad_object) {
#if __has_include("mouse_rules/entrance_sdk.h")
  mouse_entrance::OnFill(w, pad_object);
#endif
  (void)w, (void)pad_object;
}

}  // namespace wwe2k14::mouse_creation
