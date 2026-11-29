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
//     the editor's slider set, the colour square's axes. OnTick (src\mouse_menu.h's sub_823BD358 hook): the Create-an-Arena screen.
// Everything is behind the wwe2k14_mouse_menus switch and nothing runs in a match (the sequence id 9) except while the Create-A-Story
// editor runs there (src\mouse_story_gate.h, S111 FIXSTORY): the same gate as src\mouse_menu.h's listener.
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

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus);

namespace wwe2k14::mouse_creation {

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
  return mouse_mixin_page::Up() && mouse_mixin_page::OnMove(ux, uy);  // only a move the page took (its cells / its pending click)
}
inline bool OnClick(float ux, float uy) {
  if (!On()) return false;
  if (mouse_colour::OnLeftClick(ux, uy)) return true;
  if (mouse_cas::Up() && mouse_cas_go::OnClick(ux, uy)) return true;
  if (mouse_editor::OnClick(ux, uy)) return true;
  if (mouse_caa::OnClick(ux, uy)) return true;
  if (mouse_story::OnClick(ux, uy)) return true;
  return mouse_mixin_page::Up() && mouse_mixin_page::OnClick(ux, uy);
}
inline bool OnRightClick() { return On() && mouse_colour::OnRightClick(); }
inline bool OnWheel(int detents) { return On() && mouse_caa::OnWheel(detents); }

// Game thread: the tick of any mixin (REX_HOOK_RAW(sub_823BD358), r3 = the mixin).
inline void OnTick(uint32_t mixin) {
  if (mixin && On()) mouse_caa::NoteTick(mixin);
}
// Game thread: after the game's fill of mixin m for pad `pad` and the armed press (src\mouse_press.h).
inline void OnFill(PPCContext& ctx, uint8_t* base, uint32_t m, uint32_t pad) {
  if (!m || !On()) return;
  mouse_story::NoteFill(m, pad);
  mouse_mixin_page::OnFill(m, pad);
  mouse_editor::OnFillGame(m, pad, ctx, base);
  mouse_colour::OnFillGame(m, pad, ctx, base);
}

}  // namespace wwe2k14::mouse_creation
