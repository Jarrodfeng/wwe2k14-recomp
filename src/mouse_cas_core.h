// wwe2k14 - S111 MOUSECAS: the pure parts of the Create a Superstar editor's mouse (src\mouse_cas.h is the game glue): which list row
// is under the pointer, the press that moves the game's cursor one step toward it, the arming conditions. Reads guest words only
// (mouse_layout's page-checked reader), so tools\menus\mouse_cas_unit\mouse_cas_unit.cpp compiles it over fake guest memory.
// Settled by docs\research\s111\CREATEINPUT.md:
//   - H = the editor host (vtable 0x821BB248), H+948 = the current page P. A list page (vtable 0x821BB3E8, P+16 == 2 when settled) takes
//     UP / DOWN / A through its input mixin at P+28: the game's move sub_823BC968 changes the row mixin+20 = P+48 over the row count
//     mixin+24 = P+52, wrapping when the FLAG mixin+28 is set (the mixin ctor sub_823BE530 sets 1; else it clamps). Its d-pad bits are the
//     pad table row mixin+12 = 4 (sub_823BD1E0 +A8: 0x8200F550 up 0x10001, down 0x40002), so the press word's 1 / 2 move it.
//   - Row k's bar = layout element [P+948] + k (17 slots, no scroll offset), drawn under record [P+448] (327) -> group element [P+452]
//     (2530) of the layout [P+656]; only the first P+52 rows are shown (sub_833DE228).
//   - The host takes LB / RB through its own mixin H+28 (previous / next tab); refused while H+976 != 0 or the tab bar's T+936 == 0.
// The bars' anchor byte (+52) in the player's p22/7000 is 0 (top-left; mouse_layout LeafBox models it since LAYOUTANCHOR): the bars are
// the list's left panel, screen x 120..480, y 118 + 24 k (S111 FIXCAS: run 001's row points at x 640 were right of it, so nothing took
// them). The tab icons' and the LB / RB indicators' rects are src\mouse_cas_tabs.h's (CASTABS).
#pragma once

#include <cstdint>

#include "mouse_layout.h"

namespace wwe2k14::mouse_cas_core {

namespace ml = mouse_layout;
using ml::Word;

constexpr uint32_t kHostVtable = 0x821BB248, kListVtable = 0x821BB3E8;
constexpr uint32_t kHState = 16, kHOverlayA = 952, kHOverlayB = 956, kHTabBar = 940, kHPage = 948, kHMessage = 972, kHTabChange = 976,
                   kHTransition = 984, kHOverlayPending = 1004;
constexpr uint32_t kTAllowed = 936, kTIndex = 940;
constexpr uint32_t kPState = 16, kPRow = 48, kPRowCount = 52, kPMixin = 28, kPLayout = 656, kPRecord = 448, kPGroup = 452, kPBars = 948,
                   kPResult = 992;
constexpr uint32_t kMixinRow = 20, kMixinWrap = 28;  // mixin + 20 = P+48; mixin + 28: the move's wrap flag (non-zero = wrap)
constexpr int kMaxRows = 17, kPageIdle = 2;
constexpr int kMaxMoves = 2 * kMaxRows;  // UP / DOWN presses one step may send: past it the game refused the move (the step ends)
// The press word's bits (src\mouse_press.h; mouse_cas.h static_asserts they are the same).
constexpr uint32_t kUp = 0x1, kDown = 0x2, kAccept = 0x10, kLb = 0x100, kRb = 0x200;

// Row k's bar on the list page P as a 1280 x 720 box (bar element [P+948] + k under the group [P+452] of record [P+448]); not set past
// the shown rows P+52 or when the page's group is not drawn. In the player's p22/7000: x 120..480, y 118 + 24 k .. 142 + 24 k.
inline ml::Rect RowBox(uint32_t P, int k) {
  const uint32_t X = P ? Word(P + kPLayout) : 0;
  const ml::Place c = ml::EnterNode(ml::Root(), ml::Record(X, int32_t(Word(P + kPRecord))));
  const ml::Place g = ml::EnterGroup(c, ml::Element(X, int32_t(Word(P + kPGroup))));
  int rows = int(Word(P + kPRowCount));
  if (rows > kMaxRows) rows = kMaxRows;
  if (!g.ok || k < 0 || k >= rows) return ml::Rect{};
  return ml::LeafBox(g, ml::Element(X, int32_t(Word(P + kPBars)) + k));
}
// The list page's row under the 1280 x 720 point, -1 when none.
inline int RowAt(uint32_t P, float ux, float uy) {
  for (int k = 0; k < kMaxRows; ++k)
    if (RowBox(P, k).Contains(ux, uy)) return k;
  return -1;
}

// The press that moves the cursor from row `cur` toward `target` over `count` rows (the shortest way when the move wraps), 0 when there.
inline uint32_t RowDir(int cur, int target, bool wraps, int count) {
  if (cur == target) return 0;
  if (wraps && count > 0 && cur >= 0 && target >= 0 && cur < count && target < count) {
    const int down = (target - cur + count) % count;
    return down <= count - down ? kDown : kUp;
  }
  return target < cur ? kUp : kDown;
}

// One tick of the list step: the bits to press, `done` when finished. A click presses A once the cursor is on the row.
// A target past the shown rows, or one not reached after kMaxMoves moves (`moves` = the UP / DOWN presses this step sent), ends it
// with nothing pressed.
inline uint32_t ListPress(int cur, int target, bool wraps, int rows, bool click, int moves, bool& done) {
  if (target < 0 || target >= rows || cur < 0 || moves >= kMaxMoves) {
    done = true;
    return 0;
  }
  if (cur != target) return RowDir(cur, target, wraps, rows);
  done = true;
  return click ? kAccept : 0;
}
// The same from the list page's own words (the glue's reading): the row mixin+20, the wrap flag mixin+28, the row count P+52.
inline uint32_t ListPressOf(uint32_t mixin, int target, bool click, int moves, bool& done) {
  const uint32_t P = mixin - kPMixin;
  return ListPress(int(Word(mixin + kMixinRow)), target, Word(mixin + kMixinWrap) != 0, int(Word(P + kPRowCount)), click, moves, done);
}

// The tab step: LB / RB toward tab `target` the straight way. The game's tab steps wrap (sub_833C73E0: tab 0 - 1 -> 3; sub_833C7428:
// tab 3 + 1 -> 0), but the walk never crosses the wrap (RB from tab 3 onto HEAD can be refused with message 6612, sub_833BE790).
// `tabs_ok` = T+936 != 0 and H+976 == 0 is
// the game's own gate, so while a tab change still runs (`moving`) nothing is pressed and the step waits; tabs off ends it.
inline uint32_t TabPress(int cur, int target, bool tabs_on, bool moving, bool& done) {
  if (target < 0 || cur < 0 || cur == target || !tabs_on) {
    done = true;
    return 0;
  }
  if (moving) return 0;
  return target > cur ? kRb : kLb;
}

// The host is settled: its start ended and nothing moves (the go-to's Busy, src\cas_goto.h, without the item page's overlay case).
inline bool HostIdle(uint32_t H) {
  return H && Word(H) == kHostVtable && Word(H + kHState) == uint32_t(kPageIdle) && !Word(H + kHMessage) && !Word(H + kHTabChange) &&
         !Word(H + kHTransition) && !Word(H + kHOverlayA) && !Word(H + kHOverlayB) && !Word(H + kHOverlayPending);
}
// The settled list page of host H, 0 when the page is another class or still moving.
inline uint32_t ListPageOf(uint32_t H) {
  const uint32_t P = H ? Word(H + kHPage) : 0;
  return P && Word(P) == kListVtable && Word(P + kPState) == uint32_t(kPageIdle) && !Word(P + kPResult) ? P : 0;
}

}  // namespace wwe2k14::mouse_cas_core
