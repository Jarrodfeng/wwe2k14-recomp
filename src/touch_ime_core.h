// wwe2k14 - S114 TOUCHIME: the pure part of the phone keyboard on the game's text entry (std only; host unit
// tools\input_scripts\touch_ime_unit.cpp; the SDK side is src\touch_ime.h; note docs\research\s114\TOUCHIME.md): which elements of the
// game keyboard's layout are its INPUT TEXT, and whether a screen point is on one of them.
//
// The keyboard view's layout (/MLYE/SKYL, our leaf p40/7000, the same element numbers in MnLayHD.pac and MnLaySD.pac:
// `py -I tools\menus\yxmlbin.py --pac menu/MnLayHD.pac --leaf p40/7000`) holds the board (group 2, elements 10..158: the keys,
// src\mouse_rules\frontend.h) and the input line in four variants, groups 3..6 = elements 159..208 (one text line 159..171, two
// 172..185, three 186..200, the raw variant 201..208). The game draws one variant: the element draw skips a hidden group, so only the
// drawn variant has a box in the recorder (src\ui_box_recorder.h). The input text is that variant's field: its frame pieces, its text
// lines, the characters-left counter and the text cursor. Each of the first three variants starts with three red glow strips (159..161,
// 172..174, 186..188) that reach down over the top key row: they are not the field (a tap there belongs to the keys).
#pragma once

#include "ui_box_recorder_core.h"

namespace wwe2k14::touch_ime {

constexpr int kInputFirst = 159, kInputLast = 208;  // groups 3..6 of the keyboard layout
constexpr int kGlowFirst[3] = {159, 172, 186};      // each line variant's three glow strips
constexpr int kGlowCount = 3;

// True for an element of the input line's field (any variant), false for the glow strips and everything else.
constexpr bool IsInputText(int e) {
  if (e < kInputFirst || e > kInputLast) return false;
  for (int g : kGlowFirst)
    if (e >= g && e < g + kGlowCount) return false;
  return true;
}

// Whether the screen point (x, y) is on the drawn input text. find(element, box) gives the element's drawn box (false: not drawn).
template <class FindBox>
bool OnInputText(FindBox&& find, float x, float y) {
  for (int e = kInputFirst; e <= kInputLast; ++e) {
    if (!IsInputText(e)) continue;
    ui_box::Box b;
    if (find(e, b) && b.Contains(x, y)) return true;
  }
  return false;
}

}  // namespace wwe2k14::touch_ime
