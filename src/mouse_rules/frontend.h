// wwe2k14 - S114 MS_FRONTEND: the front-end family's pure part (std only; host unit tools\input_scripts\mouse_frontend_unit.cpp):
// the facts the family's rows (src\mouse_rules\frontend.inc) and its pointer code (src\mouse_rules\frontend_sdk.h) read. Note:
// docs\research\s114\MS_FRONTEND.md.
//   - The game's message box [0x839294BC] (vtable 0x82047548, its mixin at +28): the YES / NO kinds 2 / 3 (+1800) are a ROW OF
//     BUTTONS on the mixin's column words (sub_8291FEF8: +64 = 0, +68 = the button count +1804, wrap +72 = 1, on +76 = 1); button k's
//     label is element 146 + k of the box's layout [box + 1960] (sub_82920A40 kinds 2 / 3: r22 = 146, highlight on k == +64).
//   - The on-screen keyboard: the grid widget (vtable 0x82048B70; its mixin is the widget itself: row +20, column +36, shown +216 == 2)
//     over the keyboard view [[widget + 260] + 8] whose layout is at view + 1904 (/MLYE/SKYL p40/7000). The cursor's grid is 5 rows x 15
//     key numbers (table 0x82047FF0); key k's elements run from KeyFirst(k) (its select box) to KeyFirst(k + 1) - 1 (its text, and
//     the arrow of the LB / RB / up / down keys), the text element by the rule of sub_8292E860 (docs\formats\yxmlbin.md section 5).
//   - The CONTROLS help page (vtable 0x8203C370, its mixin at +44, ctor sub_82894350): the text shows 17 of +1412 lines from +1416;
//     its update sub_82894DF8 scrolls one line up while the mixin's held word +60 has 0x100000 (needs +1412 > 17 and +1416 > 0) and
//     one down on 0x400000 (needs +1416 < +1412 - 17), animating +1520 frames (16, then 4 while held) before the next line.
#pragma once

#include <cstdint>
#include <cstdlib>

namespace wwe2k14::mouse_frontend {

// ---- The message box (YES / NO kinds).
constexpr uint32_t kBoxVtable = 0x82047548, kBoxMixin = 28, kBoxLayout = 1960, kBoxKind = 1800;
constexpr int32_t kYesNoLabelFirst = 146;
constexpr uint64_t kYesNoKinds = (1ull << 2) | (1ull << 3);
// S114 SMALLS: the OK-only kinds 0 / 1 (text + OK, no cursor: sub_8291FEF8 leaves rows and columns 0 for them). The pad's A answers
// them: the action table's A (sub_823BC7C0) asks the mixin's slot 35, which returns the box's A flag +1856 (sub_8291F7C8 reads mixin
// + 1828), 1 for every kind but 6 / 7 (sub_8291FEF8 stores 1, then 0 only on the kind 6 / 7 branch), and runs slot 22, the box's
// slot 6 sub_8291F7D8 (sub_823BE7A0 reports the answer, sub_82921288 closes the box; no kind read on the way). A left click
// anywhere is that A (the main session's decision 2026-12-02 21:3x): the row `message_box_ok` (whole_screen).
constexpr uint64_t kOkKinds = (1ull << 0) | (1ull << 1);

// ---- The on-screen keyboard.
constexpr uint32_t kKbdVtable = 0x82048B70, kKbdRow = 20, kKbdCol = 36, kKbdPadSlot = 12, kKbdShown = 216, kKbdShownOn = 2,
                   kKbdHolder = 260, kHolderView = 8, kViewLayout = 1904;
constexpr int kGridRows = 5, kGridCols = 15, kKeys = 56;
// Table 0x82047FF0 (u32 key numbers, row-major), as `py -I tools\menus\help_data.py --keyboard` prints it.
constexpr int kGrid[kGridRows][kGridCols] = {
    {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 14},
    {15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 28},
    {29, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 41},
    {42, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 54},
    {55, 55, 55, 55, 55, 55, 55, 56, 56, 56, 56, 56, 56, 56, 56},
};
constexpr int kMaxKeyPresses = 30;  // a walk longer than this is given up (the longest grid walk is 4 + 14)

// Key k's text element (sub_8292E860's rule; for the LB / RB / up / down keys it lands on their arrow).
constexpr int KeyText(int k) { return 2 * (k + 17) + (k > 29) + (k > 41) + 5 * (k > 42) + 4 * (k > 54) + 1; }
// Key k's first element: its select box (select_0N), one before the text.
constexpr int KeyFirst(int k) { return KeyText(k) - 1; }
// The key an element of the board belongs to, 0 = none (the board's other parts, the input lines).
inline int KeyOfElement(int e) {
  for (int k = 1; k <= kKeys; ++k) {
    const int end = k < kKeys ? KeyFirst(k + 1) : KeyText(kKeys) + 1;
    if (e >= KeyFirst(k) && e < end) return k;
  }
  return 0;
}

// A drawn key's centre (screen units), for the nearest-key pick when the point is between keys.
struct KeyCentre {
  float x = 0, y = 0;
  bool set = false;
};
// The key whose centre is nearest (ux, uy) when it is within 0.6 key pitches (the pitch: keys 2 and 3, '1' and '2'); 0 = none.
inline int NearestKey(const KeyCentre (&c)[kKeys + 1], float ux, float uy) {
  if (!c[2].set || !c[3].set) return 0;
  const float px = c[3].x - c[2].x, py = c[3].y - c[2].y, pitch2 = px * px + py * py;
  if (pitch2 <= 1) return 0;
  int best = 0;
  float bd = 0.36f * pitch2;  // (0.6 pitch)^2
  for (int k = 1; k <= kKeys; ++k) {
    if (!c[k].set) continue;
    const float dx = ux - c[k].x, dy = uy - c[k].y, d = dx * dx + dy * dy;
    if (d < bd) bd = d, best = k;
  }
  return best;
}

// The keys the game's cursor never lands on in the keyboard's mode (review, S114): the cursor's setter sub_82933218 (on the view
// K = [[widget + 260] + 8], its config [K + 44]: the kind word +16, the flag +88) sends a step into row 4 back to rows 0..3 when
// the kind is 16, or the flag is 1 with the kind 1 / 2 / 4 / 32 (keys 55 / 56); and a sideways step onto key 54 / 42 (row 3's ends)
// on to column 2 / 12 when the flag is 1 with the kind 1 / 2 / 4 / 16 / 32 (keys 42 / 54). A walk to such a key would press until
// its budget ran out (the cursor cycling, a sound a press): it is no target. (With the kind 16 a step DOWN still lands on 42 / 54:
// those stay refused, the pad's own way there.)
constexpr uint32_t kViewCfg = 44, kCfgKind = 16, kCfgFlag = 88;
inline bool KeyReachable(int k, uint32_t kind, uint32_t flag) {
  if (k < 1 || k > kKeys) return false;
  const bool listed = kind == 1 || kind == 2 || kind == 4 || kind == 32;
  if ((k == 55 || k == 56) && (kind == 16 || (flag == 1 && listed))) return false;
  if ((k == 42 || k == 54) && flag == 1 && (listed || kind == 16)) return false;
  return true;
}

// One step of the walk to key `target` from the cursor (row, col): the direction to press (0 up, 1 right, 2 down, 3 left; -1 none),
// or done (on the key: accept = the click's A; off the grid: nothing). The nearest cell of the key: fewest rows, then fewest columns;
// rows first (the game's own move then lands wherever the model puts a wide key's cursor, and the next step reads it again).
struct KbdMove {
  int dir = -1;
  bool done = false, accept = false;
};
inline KbdMove KbdNext(int row, int col, int target, bool click) {
  KbdMove m;
  if (row < 0 || row >= kGridRows || col < 0 || col >= kGridCols || target < 1 || target > kKeys) return m.done = true, m;
  if (kGrid[row][col] == target) return m.done = true, m.accept = click, m;
  int br = -1, bc = -1, bdr = 99, bdc = 99;
  for (int r = 0; r < kGridRows; ++r)
    for (int c = 0; c < kGridCols; ++c) {
      if (kGrid[r][c] != target) continue;
      const int dr = std::abs(r - row), dc = std::abs(c - col);
      if (dr < bdr || (dr == bdr && dc < bdc)) bdr = dr, bdc = dc, br = r, bc = c;
    }
  if (br < 0) return m.done = true, m;
  m.dir = br < row ? 0 : br > row ? 2 : bc > col ? 1 : 3;
  return m;
}

// ---- The CONTROLS help page.
constexpr uint32_t kCtlVtable = 0x8203C370, kCtlMixin = 44, kCtlLines = 1412, kCtlScroll = 1416, kCtlAnim = 1520;
constexpr uint32_t kMixinHeld = 60, kHeldUp = 0x100000, kHeldDown = 0x400000;
constexpr int kCtlShown = 17, kLinesPerNotch = 3, kMaxPendingLines = 30;
// The page's update moves the text that way now (sub_82894DF8 +0x6C..+0x80 / +0x114..+0x12C).
inline bool CanScroll(int lines, int scroll, bool down) {
  return lines > kCtlShown && (down ? scroll < lines - kCtlShown : scroll > 0);
}

}  // namespace wwe2k14::mouse_frontend
