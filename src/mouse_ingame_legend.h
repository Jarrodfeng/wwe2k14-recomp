// wwe2k14 - S114 TOUCHBACK: the bottom legend's A / B inside a match's menus, pressed through the in-match menus' own press
// word (the SDK layer of src\mouse_ingame_legend_core.h, which decides what a point on the legend presses). Called by
// src\mouse_menu.h Listener::OnMouseDown on a left click (a touch tap arrives as one: src\touch_menu.h) only while an in-match
// menu has the input (PauseHasMouse: the pause menu or a question it opened; in play nothing reaches here).
//   - B (or whatever the legend names as the way out) = mouse_ingame::Back: the pause's own back (pop the page / close the
//     pause, sub_82383B58) or the question's cancel where it has one; the right click's path.
//   - A = the accept on the row the game's cursor is on (widget +36), through the pause's / question's ask: the same bit 16 the
//     pad's A puts in the widget's press word +76 at its fill (sub_824097A0's post-hook in src\mouse_pause.h).
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>

#include <cstdint>

#include "mouse_hit.h"                  // Word (checked guest reads)
#include "mouse_ingame.h"               // the in-match router (the pause menu, its questions)
#include "mouse_ingame_legend_core.h"   // TapAt (pure, unit-tested)

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_ingame_legend {

// UI thread: the accept on the current row of whichever in-match menu has the input. False when none has it.
inline bool AcceptCursor() {
  namespace pr = mouse_pause_rules;
  if (mouse_ingame::QuestionFirst()) {
    mouse_question::State& q = mouse_question::S();
    const uint32_t w = q.widget.load();
    const int row = w ? int32_t(mouse_hit::Word(w + pr::kWidgetCursor)) : -1;
    if (row < 0) return false;
    mouse_question_core::Click(q.c, mouse_question::KeyOf(), row, pr::kPressAccept);
    return true;
  }
  if (!mouse_pause::Up()) return false;
  mouse_pause::State& p = mouse_pause::S();
  const uint32_t menu = p.menu.load();
  const uint32_t w = menu ? mouse_hit::Word(menu + pr::kMenuWidget) : 0;
  const int row = w ? int32_t(mouse_hit::Word(w + pr::kWidgetCursor)) : -1;
  if (row < 0) return false;
  mouse_pause::LiveEnv e;
  mouse_pause_core::Click(p, e, row);
  return true;
}

// UI thread (while an in-match menu has the input): a left click / tap at the game-screen point (ux, uy). True when it was on
// a legend item that presses something here (then pressed); false = not the legend's: the rows' click goes on.
inline bool Press(float ux, float uy) {
  const Tap t = TapAt(ux, uy, [](uint32_t a) { return mouse_hit::Word(a); });
  if (t.act == Act::kNone) return false;
  const bool taken = t.act == Act::kBack ? mouse_ingame::Back() : AcceptCursor();
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] in-match legend {} ({:.0f}, {:.0f}): {} (pad {:04X}){}", t.legend, ux, uy,
                t.act == Act::kBack ? "back" : "accept", t.button, taken ? "" : ", not taken");
  return true;
}

}  // namespace wwe2k14::mouse_ingame_legend
