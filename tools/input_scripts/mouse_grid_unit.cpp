// S111 MOUSENATIVE: unit for src/mouse_grid_core.h (the superstar grid's and the SELECT ARENA grids' press steps) over a
// planted grid mixin (its press word +56, its cursor) and a frame clock. Pure: no game, no SDK.
// The twin: every press a moved site makes lands as a press-word bit in the planted mixin's +56 in the tick it is decided (the
// accept is bit 16, never the pad's A 0x1000), and a hover sweep moves the cursor every tick (the pad path pressed every third).
//   mouse_grid_unit                 run every case (exit 0 = all pass)
//   mouse_grid_unit --plant NAME    NAME = pad_accept (the accept as the pad's A button, S67's) | pad_pace (one press every
//                                   three frames, S67's hold + gap) | side_test (S114 SELECT2 review: which grid the mouse
//                                   drives by S76's side test, not the mixin's pad mask): the checks must SEE the plant, so it
//                                   exits 1 (expect-fail; side_test: exactly its 4 "(side test wrong)" checks fail)
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../../src/mouse_grid_core.h"

namespace gc = wwe2k14::mouse_grid_core;
namespace ma = wwe2k14::mouse_ask;

static int g_fail = 0;
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
    }                                          \
  } while (0)

struct PadAcceptTraits : gc::Traits {
  static constexpr uint32_t kAccept = 0x1000;  // XInput A
};
struct PadPaceTraits : gc::Traits {
  static constexpr uint64_t kGap = 3;  // S67: held 2 frames, the next press the frame after
};

constexpr uint32_t kW = 0x40001000;      // the planted grid mixin
constexpr uint32_t kPressWord = 56;      // its press word (src\mouse_press.h kPressWord)

// The planted mixin's memory: the fill clears +56, the step's bits are ORed in (src\mouse_press.h OnFill), the move reads them.
struct Mixin {
  std::map<uint32_t, uint32_t> mem;
  uint32_t Word() const {
    auto it = mem.find(kW + kPressWord);
    return it == mem.end() ? 0u : it->second;
  }
  void Fill(uint32_t bits) { mem[kW + kPressWord] = bits; }  // the tick cleared it, then the game's fill (no pad press) and ours
};

// ---- the superstar grid
struct GridSt {
  ma::AskCell ask;
  uint64_t next_frame = 0;
  int tries = 0, active_col = -1, active_row = -1;
  bool jump_pending = false;
  int jump_col = 0, jump_row = 0;
};
struct GridEnv {
  int col = 0, row = 0;
  bool open = true;
  std::set<std::pair<int, int>> empty;  // cells that are not selectable
  int Col(uint32_t) const { return col; }
  int Row(uint32_t) const { return row; }
  bool Selectable(uint32_t, int c, int r) const { return !empty.count({c, r}); }
  bool Open() const { return open; }
  bool Holds(bool) const { return false; }
  void GaveUp(int, int, int, int, int) const {}
  // the review's twins (S111 MOUSENATIVE review): the grid the mouse drives is still this mixin; the player's own bits in the
  // press word after the game's fill of this tick
  bool current = true;
  uint32_t pressed = 0;
  bool Current(uint32_t) const { return current; }
  bool Pressed(uint32_t) const { return pressed != 0; }
};
template <class T>
struct GridSim {
  GridSt s;
  GridEnv env;
  Mixin m;
  uint64_t frame = 2000;
  bool done = false;
  int accepts = 0, moves = 0;
  uint32_t last = 0, player = 0;  // player: the bits the game's own fill put in +56 this tick (the pad), before our step
  uint32_t Tick() {
    ++frame;
    done = false;
    env.pressed = player;
    const uint32_t bits = gc::GridStep<T>(s, env, kW, frame, done);
    m.Fill(player | bits);
    last = m.Word();
    // the dispatch: bit 16 = the accept (table 0x8200F580 entry 0); a direction = the move, whose walk starts at the jump's cell
    if (last & gc::kPressAccept) ++accepts;
    else if ((last & gc::kPressRight) && s.jump_pending) env.col = s.jump_col, env.row = s.jump_row, ++moves;
    return bits;
  }
};

template <class T>
static void GridCases() {
  // 1. A hover: one RIGHT bit in the mixin's own press word in the tick it is asked, the walk's start = the target, landed.
  {
    GridSim<T> g;
    g.env.col = 2, g.env.row = 0;
    g.s.ask.Aim(ma::RowCol(1, 5), ma::Src::kOs);
    const uint32_t bits = g.Tick();
    CHECK(bits == gc::kPressRight && g.m.Word() == gc::kPressRight, "hover: press word %X (want RIGHT 8 in +56)", g.m.Word());
    CHECK(g.env.col == 5 && g.env.row == 1, "hover: the move landed on the target (cursor %d / %d)", g.env.col, g.env.row);
    g.Tick();
    CHECK(g.accepts == 0 && g.s.ask.Load().target < 0 && g.done && g.m.Word() == 0, "hover: spent on arrival, no accept");
  }
  // 2. A click on another cell: jump, then the accept as press-word bit 16 (never the pad's A).
  {
    GridSim<T> g;
    g.s.ask.Click(ma::RowCol(0, 7), ma::Src::kOs);
    g.Tick();
    g.Tick();
    CHECK(g.accepts == 1 && g.last == gc::kPressAccept, "click: one accept, press word %X (want 16)", g.last);
    CHECK(g.done && g.s.ask.Load().target < 0, "click: done");
  }
  // 3. An empty cell: no press at all, the ask dropped.
  {
    GridSim<T> g;
    g.env.empty.insert({9, 0});
    g.s.ask.Click(ma::RowCol(0, 9), ma::Src::kOs);
    g.Tick();
    CHECK(g.moves == 0 && g.accepts == 0 && g.last == 0 && g.done, "empty cell: nothing pressed");
  }
  // 4. A jump no move took (the dispatch ran another handler that tick) is cleared at the next fill.
  {
    GridSim<T> g;
    g.s.ask.Aim(ma::RowCol(1, 3), ma::Src::kOs);
    ++g.frame;
    bool done = false;
    gc::GridStep<T>(g.s, g.env, kW, g.frame, done);  // pressed, but no move ran
    CHECK(g.s.jump_pending, "the jump is armed with its press");
    g.s.ask.Clear();
    ++g.frame;
    gc::GridStep<T>(g.s, g.env, kW, g.frame, done);
    CHECK(!g.s.jump_pending, "a jump no move took does not outlive its tick");
  }
  // 5. The gate closed (a match, no SmartMenu): dropped, nothing pressed.
  {
    GridSim<T> g;
    g.env.open = false;
    g.s.ask.Click(ma::RowCol(0, 4), ma::Src::kOs);
    g.Tick();
    CHECK(g.last == 0 && g.s.ask.Load().target < 0 && g.done, "gate closed: dropped");
  }
  // 6. The hover lag (Jarrod: "lags a little behind, at a fixed pace"): the pointer crosses six cells, one a tick; the cursor
  //    is on each cell in the tick the pointer reaches it.
  {
    GridSim<T> g;
    int behind = 0;
    for (int c = 1; c <= 6; ++c) {
      g.s.ask.Aim(ma::RowCol(0, c), ma::Src::kOs);
      g.Tick();
      behind += g.env.col != c;
    }
    CHECK(behind == 0, "sweep: the cursor was behind the pointer in %d of 6 ticks", behind);
  }
  // 7. The player's own press in the same tick wins (S111 MOUSENATIVE review): the dispatch would take the player's bit with
  //    ours (LEFT + our RIGHT: the walk from the target goes left; B + our accept: table entry 0 accepts first). Nothing is
  //    pressed and the mouse's ask is dropped.
  {
    GridSim<T> g;
    g.env.col = 2;
    g.s.ask.Click(ma::RowCol(0, 6), ma::Src::kOs);
    g.player = gc::kPressLeft;
    const uint32_t bits = g.Tick();
    CHECK(bits == 0 && !g.s.jump_pending && g.s.ask.Load().target < 0 && g.done, "player press: ours %X (want none, ask dropped)",
          bits);
    g.player = 0;
    g.Tick();
    CHECK(g.accepts == 0 && g.last == 0, "player press: the dropped click never accepts (word %X)", g.last);
  }
  // 8. Another grid has the input (the other side's, a new screen): the click armed on this one is dropped, never stepped on
  //    a later arm.
  {
    GridSim<T> g;
    g.env.col = 1;
    g.s.ask.Click(ma::RowCol(0, 4), ma::Src::kOs);
    g.env.current = false;
    const uint32_t bits = g.Tick();
    CHECK(bits == 0 && g.done && g.s.ask.Load().target < 0, "grid changed: press %X, ask %d (want none, dropped)", bits,
          g.s.ask.Load().target);
    g.env.current = true;
    g.Tick();
    g.Tick();
    CHECK(g.accepts == 0 && g.moves == 0, "grid changed: the old click fired on the new grid (%d accepts)", g.accepts);
  }
}

// ---- the SELECT ARENA grids
struct ArenaSt {
  ma::AskCell ask;
  ma::CountCell wheel;
  uint64_t step_next = 0;
  int tries = 0, active_row = -1, active_col = -1;
  bool jump_pending = false;
  int jump_row = 0, jump_col = 0, jump_target_row = 0, jump_target_col = 0;
  uint64_t jump_until = 0;
};
struct ArenaEnv {
  int row = 0, col = 0, scroll = 0, scroll_max = 2;
  bool scrolls = true;
  std::vector<int> lens{5, 4, 4, 5};  // the tiles in each shown row (ARENAS: 5 / 4 / 4 / 5)
  int Row(uint32_t) const { return row; }
  int Col(uint32_t) const { return col; }
  bool Scrolls() const { return scrolls; }
  int Scroll(uint32_t) const { return scroll; }
  int ScrollMax(uint32_t) const { return scroll_max; }
  int Tiles() const {
    int n = 0;
    for (int l : lens) n += l;
    return n;
  }
  int Rows() const { return int(lens.size()); }
  int RowLen(int r) const { return r >= 0 && r < int(lens.size()) ? lens[size_t(r)] : 0; }
  bool Open() const { return true; }
  bool Holds(bool) const { return false; }
  bool current = true;  // (as GridEnv)
  uint32_t pressed = 0;
  bool Current(uint32_t) const { return current; }
  bool Pressed(uint32_t) const { return pressed != 0; }
};
template <class T>
struct ArenaSim {
  ArenaSt s;
  ArenaEnv env;
  Mixin m;
  uint64_t frame = 3000;
  bool done = false;
  int accepts = 0, scrolled = 0;
  uint32_t last = 0, player = 0;  // (as GridSim)
  uint32_t Tick() {
    ++frame;
    done = false;
    env.pressed = player;
    const uint32_t bits = gc::ArenaStep<T>(s, env, kW, frame, done);
    m.Fill(player | bits);
    last = m.Word();
    // the move sub_823BC968 (the jump's start set inside it while +56 holds the press), the accept, the scroll (+96)
    if (last & gc::kPressAccept) {
      ++accepts;
    } else if (last) {
      if (s.jump_pending && frame <= s.jump_until) env.row = s.jump_row, env.col = s.jump_col;
      if (last & gc::kPressRight) ++env.col;
      if (last & gc::kPressLeft) --env.col;
      if ((last & gc::kPressDown) && env.row == env.Rows() - 1) ++env.scroll, ++scrolled;
      if ((last & gc::kPressUp) && env.row == 0) --env.scroll, ++scrolled;
    }
    return bits;
  }
};

template <class T>
static void ArenaCases() {
  // 1. A hover on row 1 column 3 from column 0: the cursor next to it (column 2) and RIGHT, in the press tick.
  {
    ArenaSim<T> a;
    a.env.row = 1, a.env.col = 0;
    a.s.ask.Aim(ma::RowCol(1, 3), ma::Src::kOs);
    const uint32_t bits = a.Tick();
    CHECK(bits == gc::kPressRight && a.s.jump_col == 2, "arena hover: RIGHT from column %d (press %X)", a.s.jump_col, bits);
    CHECK(a.env.row == 1 && a.env.col == 3, "arena hover landed (%d / %d)", a.env.row, a.env.col);
    a.Tick();
    CHECK(a.done && a.accepts == 0 && a.last == 0, "arena hover: spent, no accept");
  }
  // 2. A hover on column 0 from column 3: from its right neighbour with LEFT.
  {
    ArenaSim<T> a;
    a.env.row = 2, a.env.col = 3;
    a.s.ask.Aim(ma::RowCol(2, 0), ma::Src::kOs);
    CHECK(a.Tick() == gc::kPressLeft && a.env.col == 0, "arena hover to column 0: LEFT (column %d)", a.env.col);
  }
  // 3. A click on the tile the cursor is on: the accept as press-word bit 16.
  {
    ArenaSim<T> a;
    a.env.row = 0, a.env.col = 4;
    a.s.ask.Click(ma::RowCol(0, 4), ma::Src::kOs);
    a.Tick();
    CHECK(a.accepts == 1 && a.last == gc::kPressAccept, "arena click: press word %X (want 16)", a.last);
  }
  // 4. The wheel: onto the bottom row first, then one DOWN per notch scrolls.
  {
    ArenaSim<T> a;
    a.s.wheel.Set(2, ma::Src::kOs);
    for (int i = 0; i < 8; ++i) a.Tick();
    CHECK(a.env.row == 3 && a.scrolled == 2 && a.env.scroll == 2 && a.s.wheel.Load().n == 0,
          "wheel: row %d, %d scrolls (scroll %d)", a.env.row, a.scrolled, a.env.scroll);
  }
  // 5. A column past the row's end: dropped, nothing pressed.
  {
    ArenaSim<T> a;
    a.s.ask.Click(ma::RowCol(1, 4), ma::Src::kOs);
    a.Tick();
    CHECK(a.last == 0 && a.s.ask.Load().target < 0 && a.done, "arena: column 4 of a 4-tile row dropped");
  }
  // 6. The hover sweep along row 0: the cursor on each tile in the tick the pointer reaches it.
  {
    ArenaSim<T> a;
    int behind = 0;
    for (int c = 1; c <= 4; ++c) {
      a.s.ask.Aim(ma::RowCol(0, c), ma::Src::kOs);
      a.Tick();
      behind += a.env.col != c;
    }
    CHECK(behind == 0, "arena sweep: the cursor was behind the pointer in %d of 4 ticks", behind);
  }
  // 7. The player's own press in the same tick wins: the tile ask and the wheel are dropped, nothing pressed (our hook in
  //    sub_823BC968 would otherwise pin the cursor on our target and eat the player's UP).
  {
    ArenaSim<T> a;
    a.env.row = 1, a.env.col = 0;
    a.s.ask.Click(ma::RowCol(1, 3), ma::Src::kOs);
    a.s.wheel.Set(1, ma::Src::kOs);
    a.player = gc::kPressUp;
    const uint32_t bits = a.Tick();
    CHECK(bits == 0 && !a.s.jump_pending && a.s.ask.Load().target < 0 && a.s.wheel.Load().n == 0 && a.done,
          "arena player press: ours %X (want none, ask and wheel dropped)", bits);
  }
  // 8. A tab change (another grid has the tiles): the click armed on the old grid is dropped; the wheel's arm on the new grid
  //    does not pick the old tab's tile.
  {
    ArenaSim<T> a;
    a.env.row = 0, a.env.col = 0;
    a.s.ask.Click(ma::RowCol(2, 2), ma::Src::kOs);
    a.env.current = false;
    const uint32_t bits = a.Tick();
    CHECK(bits == 0 && a.done && a.s.ask.Load().target < 0, "arena grid changed: press %X (want none, click dropped)", bits);
    a.env.current = true;
    a.s.wheel.Set(1, ma::Src::kOs);
    for (int i = 0; i < 6; ++i) a.Tick();
    CHECK(a.accepts == 0, "arena grid changed: the old tab's click was picked on the new grid (%d accepts)", a.accepts);
  }
}

// S114 SELECT2 review: which superstar grid the mouse's pad drives (src\mouse_menu.h OnGridFrame). The game's rule is the grid
// mixin's pad mask (gc::PadDrives); `side_test` = S76's rule it replaced: W + 232 == the first participant whose controller +60
// is the mouse's pad, and with none seated any grid, for pad 0 only.
static bool SideTest(int side, uint32_t w_side, int pad) { return side >= 0 ? w_side == uint32_t(side) : pad == 0; }
static void DriveCases(bool side_test) {
  const auto drives = [&](uint32_t mask, uint32_t w_side, int side, int pad) {
    return side_test ? SideTest(side, w_side, pad) : gc::PadDrives(mask, pad);
  };
  // 1. The COM's pick through the handed-over grid: the COM's panel (participant 1) opened with its grid bound to every pad
  //    (sub_8285F610 +48 with the COM's controller -1: mask -1) while the mouse's pad 0 still sits on player 1's participant 0.
  CHECK(drives(0xFFFFFFFFu, 1, 0, 0), "COM grid bound to every pad, pad 0 on participant 0: the mouse drives it (side test wrong)");
  // 2. The same pad on two participants (the first one found is 0): the grid of participant 1, bound to pad 0.
  CHECK(drives(0x1u, 1, 0, 0), "participant 1's grid bound to pad 0, pad 0 also on participant 0: driven (side test wrong)");
  // 3. The keyboard as player 2 (pad 1), seated nowhere, a grid bound to every pad.
  CHECK(drives(0xFFFFFFFFu, 1, -1, 1), "pad 1 seated nowhere, a grid bound to every pad: driven (side test wrong)");
  // 4. Pad 0 seated nowhere, a grid bound to pad 1 only: the game fills it from pad 1 alone.
  CHECK(!drives(0x2u, 1, -1, 0), "pad 0 seated nowhere, a grid bound to pad 1: not driven (side test wrong)");
  // 5. Two players: the mouse's pad 0 on participant 0, player 2's grid (participant 1, pad 1).
  CHECK(!drives(0x2u, 1, 0, 0), "player 2's grid (pad 1), the mouse's pad 0 on participant 0: not driven (both right)");
  // 6. Player 1's own grid.
  CHECK(drives(0x1u, 0, 0, 0), "player 1's own grid (pad 0, participant 0): driven (both right)");
  CHECK(!gc::PadDrives(0xFFFFFFFFu, -1) && !gc::PadDrives(0xFFFFFFFFu, 32), "no pad / out-of-range pad drives nothing");
}

int main(int argc, char** argv) {
  std::string plant;
  if (argc >= 3 && std::strcmp(argv[1], "--plant") == 0) plant = argv[2];
  if (plant.empty()) {
    GridCases<gc::Traits>();
    ArenaCases<gc::Traits>();
    DriveCases(false);
  } else if (plant == "side_test") {
    DriveCases(true);
  } else if (plant == "pad_accept") {
    GridCases<PadAcceptTraits>();
    ArenaCases<PadAcceptTraits>();
  } else if (plant == "pad_pace") {
    GridCases<PadPaceTraits>();
    ArenaCases<PadPaceTraits>();
  } else {
    std::printf("unknown plant %s\n", plant.c_str());
    return 2;
  }
  std::printf("mouse_grid_unit: %d failed%s%s\n", g_fail, plant.empty() ? "" : " (plant ",
              plant.empty() ? "" : (plant + ")").c_str());
  return g_fail ? 1 : 0;  // a planted twin is caught when this is 1 (the proof runs it as expect-fail)
}
