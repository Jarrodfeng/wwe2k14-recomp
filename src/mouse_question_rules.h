// wwe2k14 - S111 MOUSECONFIRM: the in-match questions as their own code reads them: which in-match menu owns a list widget,
// which of the drawn kinds it is, which layout elements its rows are drawn on, and the press of its axis.
// docs\systems\menu_ui.md section 4; src\mouse_question.h uses it (the pause menu itself: src\mouse_pause_rules.h).
//   - Every in-match menu (base sub_823919F0) holds its listener object at +28 (the widget's +24), its draw object at +64
//     and its list widget at +36 (the base's slot 21 sub_82409368). The base's widget maker sub_82391680 builds the
//     vertical widget (vtable 0x8201120C, mover sub_82409D10: UP 1 / DOWN 2) when the base's r9 (+152) is set, else the
//     horizontal one (vtable 0x82011224, mover sub_82409DF0: LEFT 4 / RIGHT 8); the value question's own maker
//     sub_8238F320 -> sub_82391388 builds vtable 0x8200E608 (mover sub_823913D8: UP / DOWN move the row, LEFT / RIGHT
//     report a value step to the move notice sub_823A2C20). All three tick through sub_8240AB58 (the fill sub_824097A0).
//   - B: the listener's slot 5 sub_823910F0 -> sub_82408F48 -> the menu's slot 7 (cancel report, +20 = 0); the pause
//     flow's cancel step sub_8235BC90 then rebuilds the pause page the question came from (its states 1..21 but 15).
//   - The draws (the draw object's slot 2): the YES / NO confirm sub_8236E1D0 (record 121 DrawQuitMatch: row j = text
//     element 72 + j and its frame 66 + 3 j .. 68 + 3 j); the ON / OFF question sub_823A1B70 (n = min(rows, 3): record
//     122 / text 84 + j when n is 3, else record 123 / 97 + j); the value question sub_823A25C8 (n = min(rows, 6), six =
//     the row count is 6, flag = menu+204: record 124 / 126 (+1 when six), label 115 / 153 / 195 / 223 + j and value
//     119 / 159 / 199 / 229 + j). Line j of every draw is widget row j.
// Pure (no SDK): guest words through a callable rd(guest address) -> uint32_t (tools\input_scripts\mouse_question_unit.cpp).
#pragma once

#include <algorithm>
#include <cstdint>

#include "mouse_pause_rules.h"  // the widget words, the pad, LineBand, Toward

namespace wwe2k14::mouse_question_rules {

namespace pr = mouse_pause_rules;

constexpr uint32_t kMenuListener = 28, kMenuWidget = 36, kMenuDraw = 64, kMenuRowCount = 44, kMenuValueFlag = 204;
constexpr uint32_t kDrawSlotRows = 8, kListenerSlotBack = 20;
constexpr uint32_t kDrawConfirm = 0x8236E1D0, kDrawOnOff = 0x823A1B70, kDrawValue = 0x823A25C8;
constexpr uint32_t kBackIsCancel = 0x823910F0;
constexpr uint32_t kWidgetVertical = 0x8201120C, kWidgetHorizontal = 0x82011224, kWidgetValue = 0x8200E608;
constexpr uint32_t kWidgetCount = 32;
constexpr uint32_t kPressLeft = 0x4, kPressRight = 0x8;

// kOther: an in-match menu with a known widget but none of the three draws (the wheel and the back only).
enum class Kind : int { kNone = 0, kOther, kConfirm, kOnOff, kValue };

// The in-match menu (not the pause menu) that owns list widget `w`, else 0.
template <class Rd>
inline uint32_t MenuOf(uint32_t w, Rd&& rd) {
  const uint32_t owner = w ? rd(w + pr::kWidgetOwner) : 0;
  if (owner < kMenuListener) return 0;
  const uint32_t menu = owner - kMenuListener;
  if (rd(menu + kMenuWidget) != w || rd(menu) == pr::kPauseMenuVtable) return 0;
  return menu;
}

inline bool KnownWidget(uint32_t vt) { return vt == kWidgetVertical || vt == kWidgetHorizontal || vt == kWidgetValue; }
inline bool Horizontal(uint32_t vt) { return vt == kWidgetHorizontal; }

template <class Rd>
inline Kind KindOf(uint32_t menu, uint32_t w, Rd&& rd) {
  if (!menu || !KnownWidget(rd(w))) return Kind::kNone;
  const uint32_t dvt = rd(menu + kMenuDraw);
  const uint32_t draw = dvt ? rd(dvt + kDrawSlotRows) : 0;
  if (draw == kDrawConfirm) return Kind::kConfirm;
  if (draw == kDrawOnOff) return Kind::kOnOff;
  if (draw == kDrawValue) return Kind::kValue;
  return Kind::kOther;
}

// The game's B of this menu is the base's cancel report (the screen's back), not a menu of its own.
template <class Rd>
inline bool BackIsCancel(uint32_t menu, Rd&& rd) {
  const uint32_t lvt = menu ? rd(menu + kMenuListener) : 0;
  return lvt && rd(lvt + kListenerSlotBack) == kBackIsCancel;
}

// The rows a draw puts on the layout: row j's parts are elements first[k] + step[k] j of record `record`; value_part = the
// part a click steps the value on (-1: none).
struct RowSet {
  uint32_t record = 0;
  int rows = 0, parts = 0, value_part = -1;
  uint32_t first[4] = {}, step[4] = {};
};

template <class Rd>
inline RowSet Rows(Kind kind, uint32_t menu, uint32_t widget_count, Rd&& rd) {
  RowSet s;
  const int count = int(int32_t(widget_count));
  if (kind == Kind::kConfirm) {
    s.record = 121, s.rows = std::min(count, 2), s.parts = 4;
    const uint32_t first[4] = {72, 66, 67, 68}, step[4] = {1, 3, 3, 3};
    for (int k = 0; k < 4; ++k) s.first[k] = first[k], s.step[k] = step[k];
  } else if (kind == Kind::kOnOff) {
    const int n = std::min(int(int32_t(rd(menu + kMenuRowCount))), 3);
    s.record = n == 3 ? 122 : 123, s.rows = n, s.parts = 1;
    s.first[0] = n == 3 ? 84 : 97, s.step[0] = 1;
  } else if (kind == Kind::kValue) {
    const int all = int(int32_t(rd(menu + kMenuRowCount)));
    const bool six = all == 6, flag = rd(menu + kMenuValueFlag) != 0;
    s.record = (flag ? 124u : 126u) + (six ? 1u : 0u), s.rows = std::min(all, 6), s.parts = 2, s.value_part = 1;
    s.first[0] = flag ? (six ? 153u : 115u) : (six ? 223u : 195u);
    s.first[1] = flag ? (six ? 159u : 119u) : (six ? 229u : 199u);
    s.step[0] = s.step[1] = 1;
  }
  s.rows = std::max(s.rows, 0);
  return s;
}

inline pr::Band Union(const pr::Band& a, const pr::Band& b) {
  if (!a.set) return b;
  if (!b.set) return a;
  pr::Band u;
  u.x0 = std::min(a.x0, b.x0), u.y0 = std::min(a.y0, b.y0), u.x1 = std::max(a.x1, b.x1), u.y1 = std::max(a.y1, b.y1);
  u.set = true;
  return u;
}

// The press a click at x asks for on a row: on the value part a value step (left of its centre LEFT, else RIGHT), else
// the accept.
inline uint32_t ClickAct(const pr::Band& value, float x) {
  if (!value.set || x < value.x0) return pr::kPressAccept;
  return x < (value.x0 + value.x1) / 2 ? kPressLeft : kPressRight;
}

// A walk's UP / DOWN on this widget's axis (the horizontal widget walks with LEFT / RIGHT).
inline uint32_t Axis(uint32_t bits, bool horizontal) {
  if (!horizontal) return bits;
  if (bits == pr::kPressUp) return kPressLeft;
  if (bits == pr::kPressDown) return kPressRight;
  return bits;
}

}  // namespace wwe2k14::mouse_question_rules
