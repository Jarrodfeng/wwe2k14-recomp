// wwe2k14 - S114 STARTP1: the keyboard player's order rule (src\keyboard_player.h), pure: which guest user each device is, and the
// title's "first to press Start = P1" (Jarrod, Session 76 round 2). keyboard_player.h Assignment::Assign and TitleStart use it; the
// mouse's title click (src\mouse_rules\frontend_b_sdk.h TitleClick: the mouse is the keyboard's player) goes through TitleStart too.
// No SDK: tools\input_scripts\mouse_frontend_b_unit.cpp drives it.
#pragma once

#include <cstdint>

namespace wwe2k14::keyboard_title {

// The guest user of the controller with this ordinal (as SlotAssignment: by ordinal); the keyboard first puts every controller one up.
inline int PadUser(int ordinal, bool keyboard, bool first) { return ordinal + (keyboard && first ? 1 : 0); }

// The keyboard's guest user, -1 = no keyboard player (KEYBOARD CONTROLS off, or not its own player). pads = the users holding a
// controller (pretend ones included), pad_on[users] = which; prev = the keyboard's user before this assignment. P1 with no controller
// or once it pressed Start first; else the user it had while no controller holds it; else the lowest user with none; else P1 (four
// controllers: shared).
inline int Slot(bool keyboard, int pads, bool first, int prev, const bool* pad_on, int users) {
  if (!keyboard) return -1;
  if (pads == 0 || first) return 0;
  if (prev >= 0 && prev < users && !pad_on[prev]) return prev;
  for (int i = 0; i < users; ++i)
    if (!pad_on[i]) return i;
  return 0;
}

// The mouse's player (input_script.h g_mouse_user): the keyboard's, P1 when the keyboard has none.
inline int MouseUser(int slot) { return slot > 0 ? slot : 0; }

// The title rule: `user` pressed Start (or A) on the title. True = the order flips (first = !first): the keyboard's press while it
// is not P1 puts the keyboard first; any controller's press while the keyboard is first puts the controllers first again. keyboard =
// the keyboard's user (-1 none), own = wwe2k14_keyboard_own_player, on_title = keyboard_player OnTitle (before Start is accepted).
inline bool Flips(uint32_t user, int keyboard, bool own, bool first, bool on_title, uint32_t users) {
  if (user == 0 || user >= users) return false;  // player 1 pressed: it is the profile already
  if (keyboard < 0 || !own) return false;
  if (!first && int(user) != keyboard) return false;  // a second controller: ReXGlue's order, as before
  return on_title;
}

}  // namespace wwe2k14::keyboard_title
