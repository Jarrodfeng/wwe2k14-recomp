// wwe2k14 - S111 MOUSECONFIRM: which in-match menu gets the mouse: the pause menu (src\mouse_pause.h) or a question it opened
// (src\mouse_question.h). The pause flow replaces one menu by the other (one at a time), so the one whose widget filled
// last has the input; for up to 10 frames after a switch both still read as up, and the newer one wins. src\mouse_menu.h's
// listener calls these while Up(); in play neither is up and the mouse presses nothing.
#pragma once

#include "mouse_pause.h"     // the pause menu (and its fill hook, which also feeds the questions)
#include "mouse_question.h"  // the questions

namespace wwe2k14::mouse_ingame {

// UI thread: a question has the input and filled no earlier than the pause menu.
inline bool QuestionFirst() {
  return mouse_question::Up() && mouse_question::S().c.seen.load() >= mouse_pause::S().seen.load();
}
inline bool Up() { return QuestionFirst() || mouse_pause::Up(); }

inline void Hover(bool inside, float ux, float uy) {
  if (QuestionFirst())
    mouse_question::Hover(inside, ux, uy);
  else
    mouse_pause::Hover(inside, ux, uy);
}
inline void Click(bool inside, float ux, float uy) {
  if (QuestionFirst())
    mouse_question::Click(inside, ux, uy);
  else
    mouse_pause::Click(inside, ux, uy);
}
inline void Wheel(int detents) {
  if (QuestionFirst())
    mouse_question::Wheel(detents);
  else
    mouse_pause::Wheel(detents);
}
// The right click's BACK of whichever menu has the input; false when none took it.
inline bool Back() { return QuestionFirst() ? mouse_question::Back() : mouse_pause::Back(); }

}  // namespace wwe2k14::mouse_ingame
