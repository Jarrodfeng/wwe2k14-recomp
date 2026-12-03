// S114 TOUCHMENU host unit: src\touch_tap.h (the tap policy at the press sinks), src\touch_menu_core.h (tap / drag / swipe / free
// moves, the fat-finger snap), and the policy end to end over the superstar grid's real press step (src\mouse_grid_core.h GridStep)
// on a fake grid. No SDK, no game.   pwsh -NoProfile -File tools\input_scripts\build_touch_menu_unit.ps1 ; .\out\tools\touch_menu_unit.exe
// TOUCH_MENU_PLANT=1 builds the planted twin (Filter never drops the accept): the select cases must fail.
// TOUCH_MENU_PLANT=2 (S114 ARMCORES) builds the no-serial twin (the sink changes the state word it finds, not the one it read): the
// "a tap armed between the sink's load and its change" case must fail.
#include <array>
#include <cstdio>
#include <initializer_list>
#include <vector>

#include "../../src/mouse_grid_core.h"
#include "../../src/touch_menu_core.h"
#include "../../src/touch_tap.h"

#ifndef TOUCH_MENU_PLANT
#define TOUCH_MENU_PLANT 0
#endif

namespace tt = wwe2k14::touch_tap;
namespace tc = wwe2k14::touch_menu_core;
namespace gc = wwe2k14::mouse_grid_core;
namespace ma = wwe2k14::mouse_ask;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, what)                                   \
  do {                                                      \
    if (cond) {                                             \
      ++g_pass;                                             \
    } else {                                                \
      ++g_fail;                                             \
      std::printf("FAIL %s (line %d)\n", what, __LINE__);   \
    }                                                       \
  } while (0)

static uint32_t Filt(uint32_t bits, uint32_t move, uint32_t accept, const void* step = nullptr) {
#if TOUCH_MENU_PLANT == 1
  (void)move, (void)accept, (void)step;
  return bits;
#else
  return tt::Filter(bits, move, accept, step);
#endif
}
// A press sink's Filter on the state word it read earlier (`seen`), with the walk's bits.
static uint32_t FiltSeen(const ma::Count& seen, uint32_t bits) {
#if TOUCH_MENU_PLANT == 1
  (void)seen;
  return bits;
#elif TOUCH_MENU_PLANT == 2
  (void)seen;
  return tt::FilterSeen(tt::Seen(), bits, tt::kMoveBits, tt::kAcceptBit);  // the twin: the word found now, not the one read
#else
  return tt::FilterSeen(seen, bits, tt::kMoveBits, tt::kAcceptBit);
#endif
}

// ---- the tap guard alone
static void GuardCases() {
  tt::Disarm();
  CHECK(Filt(0x10, tt::kMoveBits, tt::kAcceptBit) == 0x10, "off: the accept passes (the PC mouse, a script)");
  CHECK(Filt(0x2, tt::kMoveBits, tt::kAcceptBit) == 0x2, "off: a move passes");

  tt::Arm();
  CHECK(Filt(0x10, tt::kMoveBits, tt::kAcceptBit) == 0x10, "armed, no walk: the accept passes (the tap enters)");

  tt::Arm();
  CHECK(Filt(0x2, tt::kMoveBits, tt::kAcceptBit) == 0x2, "armed: the walk's move passes");
  CHECK(Filt(0x10, tt::kMoveBits, tt::kAcceptBit) == 0, "armed, walked: the accept is dropped (the tap selects)");
  CHECK(Filt(0x4, tt::kMoveBits, tt::kAcceptBit) == 0x4, "walked: a value step (LEFT) still passes");

  tt::Arm();
  CHECK(Filt(0x8 | 0x10, tt::kMoveBits, tt::kAcceptBit) == 0x8, "move and accept in one press: the accept is dropped");

  tt::Arm();
  CHECK(Filt(0x100, tt::kMoveBits, tt::kAcceptBit) == 0x100, "an LB (edge paging) passes");
  CHECK(Filt(0x10, tt::kMoveBits, tt::kAcceptBit) == 0, "after a page step the accept is dropped");

  tt::Arm();
  CHECK(Filt(0x0002, tt::kPadMoveBits, tt::kPadAccept) == 0x0002, "pad: d-pad down passes");
  CHECK(Filt(0x1000, tt::kPadMoveBits, tt::kPadAccept) == 0, "pad: A after a walk is dropped (the player slots)");

  static int direct_step = 0;
  tt::RegisterDirect(&direct_step);
  tt::Arm();
  CHECK(Filt(0x2, tt::kMoveBits, tt::kAcceptBit, &direct_step) == 0x2, "direct: the move passes");
  CHECK(Filt(0x10, tt::kMoveBits, tt::kAcceptBit, &direct_step) == 0x10, "direct: the accept passes (the colour square opens in one touch)");
  CHECK(tt::IsDirect(&direct_step) && !tt::IsDirect(&g_pass), "registered steps only are direct");

  // review TOUCHMENU: a drag's button-down (src\touch_menu.h Deliver kDown) is the mouse's click at the down point; a swipe is never
  // a tap (TOUCH_BRIEF item 4): its accept is dropped even with no walk (the cursor already on the point), its moves and value steps
  // pass, a registered direct control (the colour square opening under the finger) still passes
  tt::ArmDrag();
  CHECK(Filt(0x10, tt::kMoveBits, tt::kAcceptBit) == 0, "drag, no walk: the accept is dropped (a drag never enters)");
  CHECK(Filt(0x2, tt::kMoveBits, tt::kAcceptBit) == 0x2, "drag: the walk's move passes");
  CHECK(Filt(0x8 | 0x10, tt::kMoveBits, tt::kAcceptBit) == 0x8, "drag: a move with the accept keeps the move only");
  CHECK(Filt(0x4, tt::kMoveBits, tt::kAcceptBit) == 0x4, "drag: a bar's LEFT passes (the bar's drag)");
  CHECK(Filt(0x1000, tt::kPadMoveBits, tt::kPadAccept) == 0, "drag: the slots' A is dropped");
  CHECK(Filt(0x10, tt::kMoveBits, tt::kAcceptBit, &direct_step) == 0x10, "drag: a direct control's accept passes");
  {
    tt::Scope s;
    tt::OnPointerDown();
    CHECK(tt::State() != tt::kOff, "the drag's own press keeps its policy");
  }

  // S114 ARMCORES: a new tap armed between a sink's load of the state and its armed -> moved change is the new tap's, not the old
  // tap's move (the old exchange compared the state only: the new tap turned moved and its accept was dropped)
  tt::Arm();
  {
    const ma::Count seen = tt::Seen();  // the sink's load: the old tap, armed
    tt::Arm();                          // the new tap lands (the same state, kArmed)
    CHECK(FiltSeen(seen, 0x2) == 0x2, "the old tap's walk passes");
    CHECK(tt::State() == tt::kArmed, "a tap armed after the sink's load stays armed (it is not the old tap's move)");
    CHECK(Filt(0x10, tt::kMoveBits, tt::kAcceptBit) == 0x10, "that new tap, on the selection, enters");
  }

  tt::Arm();
  tt::OnPointerDown();  // an OS mouse press (no touch Scope)
  CHECK(tt::State() == tt::kOff, "a press that is not the touch's disarms");
  tt::Arm();
  {
    tt::Scope s;
    tt::OnPointerDown();
    CHECK(tt::State() == tt::kArmed, "the touch's own press keeps it armed");
  }
  CHECK(!tt::Delivering(), "the scope ends with its block");
  tt::Disarm();
}

// ---- the policy end to end over the grid's press step
struct Grid {
  ma::AskCell ask;
  uint64_t next_frame = 0;
  int tries = 0, active_col = -1, active_row = -1;
  bool jump_pending = false;
  int jump_col = 0, jump_row = 0;
};
struct GridEnv {
  int col = 0, row = 0;
  bool Current(uint32_t) const { return true; }
  bool Pressed(uint32_t) const { return false; }
  int Col(uint32_t) const { return col; }
  int Row(uint32_t) const { return row; }
  bool Selectable(uint32_t, int, int) const { return true; }
  bool Open() const { return true; }
  bool Holds(bool) const { return false; }
  void GaveUp(int, int, int, int, int) const {}
};
// One tap = the mouse's click on (col, row); the game's move takes a direction press with a pending jump (sub_8282F550's start).
// Returns true when the game got the accept (= the tap entered).
static bool TapGrid(Grid& g, GridEnv& e, int col, int row, uint64_t& frame) {
  tt::Arm();
  g.ask.Click(ma::RowCol(row, col), ma::Src::kOs);
  bool accepted = false;
  for (int i = 0; i < 20; ++i, ++frame) {
    bool done = false;
    const uint32_t raw = gc::GridStep(g, e, 1, frame, done);
    const uint32_t bits = Filt(raw, tt::kMoveBits, tt::kAcceptBit);
    if ((bits & gc::kPressRight) && g.jump_pending) e.col = g.jump_col, e.row = g.jump_row;
    if (bits & gc::kPressAccept) accepted = true;
    if (done) break;
  }
  return accepted;
}
// One drag starting on (col, row) = the mouse's click-and-hold there under the drag's policy. True when the game got the accept.
static bool DragGrid(Grid& g, GridEnv& e, int col, int row, uint64_t& frame) {
  tt::ArmDrag();
  g.ask.Click(ma::RowCol(row, col), ma::Src::kOs);
  bool accepted = false;
  for (int i = 0; i < 20; ++i, ++frame) {
    bool done = false;
    const uint32_t raw = gc::GridStep(g, e, 1, frame, done);
    const uint32_t bits = Filt(raw, tt::kMoveBits, tt::kAcceptBit);
    if ((bits & gc::kPressRight) && g.jump_pending) e.col = g.jump_col, e.row = g.jump_row;
    if (bits & gc::kPressAccept) accepted = true;
    if (done) break;
  }
  return accepted;
}
static void GridCases() {
  Grid g;
  GridEnv e;
  uint64_t frame = 10;
  e.col = 0, e.row = 0;
  CHECK(!TapGrid(g, e, 3, 1, frame), "tap on another cell: no accept (select)");
  CHECK(e.col == 3 && e.row == 1, "tap on another cell: the game's cursor moved there");
  CHECK(TapGrid(g, e, 3, 1, frame), "second tap on the selected cell: the accept (enter)");
  e.col = 2, e.row = 0;  // the pad moved the cursor meanwhile
  CHECK(TapGrid(g, e, 2, 0, frame), "tap on the cell the PAD selected: enter (the game's cursor, not a remembered tap)");
  CHECK(!TapGrid(g, e, 3, 1, frame), "tap back on the old cell: select only");
  // review TOUCHMENU: a horizontal drag that starts on a cell (the mouse's click-and-hold there): never the pick, wherever the cursor
  CHECK(!DragGrid(g, e, 3, 1, frame), "a drag starting on the selected cell: no accept (a swipe is never an enter)");
  CHECK(!DragGrid(g, e, 5, 2, frame) && e.col == 5 && e.row == 2, "a drag starting on another cell: the cursor follows, no accept");
  tt::Disarm();
}

// ---- gestures
static std::vector<tc::Action> Run(tc::Gesture& g, const tc::Config& c, std::initializer_list<std::array<float, 3>> pts,
                                   bool live = true, bool free_moves = false, bool cancel = false) {
  std::vector<tc::Action> out;
  bool first = true;
  float lx = 0, ly = 0;
  for (const auto& p : pts) {
    if (first) tc::Down(g, int64_t(p[2]), p[0], p[1], live), first = false;
    else tc::Move(g, c, int64_t(p[2]), p[0], p[1], free_moves, out);
    lx = p[0], ly = p[1];
  }
  tc::Up(g, int64_t(pts.begin()->at(2)), lx, ly, cancel, out);
  return out;
}
static void GestureCases() {
  const tc::Config c{24, 72, 40};
  tc::Gesture g;
  auto a = Run(g, c, {{100, 100, 1}});
  CHECK(a.size() == 1 && a[0].out == tc::Out::kClick && a[0].x == 100 && a[0].y == 100, "a tap = one click at the down point");
  a = Run(g, c, {{100, 100, 1}, {110, 108, 1}, {112, 95, 1}});
  CHECK(a.size() == 1 && a[0].out == tc::Out::kClick, "a jitter inside the slop is still a tap");
  a = Run(g, c, {{100, 100, 1}, {140, 105, 1}, {200, 110, 1}});
  CHECK(a.size() == 4 && a[0].out == tc::Out::kDown && a[0].x == 100 && a[1].out == tc::Out::kMove && a[2].out == tc::Out::kMove &&
            a[3].out == tc::Out::kUp,
        "a horizontal move past the slop = down at the start, moves, up (a bar's drag), no click");
  a = Run(g, c, {{100, 400, 1}, {102, 370, 1}, {104, 250, 1}, {104, 150, 1}});
  int notches = 0;
  bool click = false;
  for (const auto& x : a) notches += x.out == tc::Out::kWheel ? x.notches : 0, click |= x.out == tc::Out::kClick;
  CHECK(notches == 3 && !click, "a swipe up of 250 px = 3 notches DOWN, never a click");
  a = Run(g, c, {{100, 100, 1}, {100, 180, 1}, {100, 260, 1}});
  notches = 0;
  for (const auto& x : a) notches += x.out == tc::Out::kWheel ? x.notches : 0;
  CHECK(notches == -2, "a swipe down = notches UP");
  a = Run(g, c, {{100, 100, 1}}, false);
  CHECK(a.empty(), "not live at the down: the finger is left alone to its lift");
  a = Run(g, c, {{100, 100, 1}, {100, 200, 1}, {150, 220, 1}}, true, true);
  bool down = false;
  click = false;
  int moves = 0;
  for (const auto& x : a) down |= x.out == tc::Out::kDown, click |= x.out == tc::Out::kClick, moves += x.out == tc::Out::kMove;
  CHECK(!down && !click && moves == 2, "picking the colour square: plain moves only (the circle follows), no button");
  a = Run(g, c, {{100, 100, 1}}, true, false, true);
  CHECK(a.empty(), "a cancelled touch never clicks");
  a = Run(g, c, {{100, 100, 1}, {200, 100, 1}}, true, false, true);
  CHECK(a.size() == 3 && a[2].out == tc::Out::kUp, "a cancelled drag still releases");

  // a second finger while the first is down is ignored
  std::vector<tc::Action> out;
  tc::Down(g, 1, 100, 100, true);
  tc::Down(g, 2, 500, 500, true);
  tc::Move(g, c, 2, 900, 500, false, out);
  tc::Up(g, 2, 900, 500, false, out);
  CHECK(out.empty(), "the second finger does nothing");
  tc::Up(g, 1, 100, 100, false, out);
  CHECK(out.size() == 1 && out[0].out == tc::Out::kClick && out[0].x == 100, "the first finger's tap stands");
}

static void SnapCases() {
  const tc::Config c{24, 72, 40};
  auto box = [](float x, float y) { return x >= 200 && x < 300 && y >= 200 && y < 240; };
  float x = 250, y = 220;
  tc::Snap(c, true, box, x, y);
  CHECK(x == 250 && y == 220, "on the element: unchanged");
  x = 250, y = 255;
  tc::Snap(c, true, box, x, y);
  CHECK(box(x, y), "15 px below the element: snapped onto it");
  x = 250, y = 300;
  tc::Snap(c, true, box, x, y);
  CHECK(x == 250 && y == 300, "far from any element: unchanged (a tap on nothing)");
  x = 250, y = 255;
  tc::Snap(c, false, box, x, y);
  CHECK(x == 250 && y == 255, "elements not known: no snap");
}

int main() {
  GuardCases();
  GridCases();
  GestureCases();
  SnapCases();
  std::printf("touch_menu_unit: %d passed, %d failed%s\n", g_pass, g_fail, TOUCH_MENU_PLANT ? " (PLANTED twin)" : "");
  return g_fail ? 1 : 0;
}
