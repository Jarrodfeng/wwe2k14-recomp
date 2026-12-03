// S111 MOUSECAA: unit for src/mouse_caa.h (Create-an-Arena's part / layer list and stage picker: the row / tile under the
// pointer, the target fixed by a hover, the press steps) over planted guest words and a fake of the game's own step
// (sub_8337DBC8 + sub_8337E6B8 for the list). Pure: no game, no SDK (MOUSE_CAA_PURE).
//   mouse_caa_unit                 run every case (exit 0 = all pass)
//   mouse_caa_unit --plant NAME    a planted twin; the checks must SEE it, so it exits 1 (prove: expect-fail):
//     chase  the target is re-read from the row under the (still) pointer at every step, so the scrolling list is chased
//     jitter every pointer move re-aims (no "same row" test), so a small move inside one row chases the scrolling list
//     stale  the wheel keeps the notches an earlier wheel left after a hover / click replaced its step (a burst of old presses)
//     zero   the wheel step's drop empties the notch word whatever it holds (S114 ARMCORES review: a wheel turned after the step's
//            load is lost)
#define MOUSE_CAA_PURE
#include <cstdio>
#include <cstring>
#include <map>

#include "../../src/mouse_caa.h"

namespace mc = wwe2k14::mouse_caa;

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

struct Box {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool Contains(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

static std::map<uint32_t, uint32_t> g_mem;
static uint32_t Rd(uint32_t a) {
  const auto it = g_mem.find(a);
  return it == g_mem.end() ? 0 : it->second;
}

constexpr uint32_t M = 0x10000, S = M - 140;
constexpr int kCount = 40;  // the fake list's item count (items 1..39)

static void NewList(int item, int scroll, uint32_t mode = 0) {
  g_mem.clear();
  g_mem[M] = mc::kListVtable;
  g_mem[M + 216] = 2;  // the mixin takes input (sub_823BD358's gate)
  g_mem[S + mc::kSMode] = mode;
  g_mem[S + mc::kSItem] = uint32_t(item);
  g_mem[S + mc::kSScroll] = uint32_t(scroll);
  for (int i = 1; i < kCount; ++i) g_mem[S + mc::kSKinds + mc::kKindStride * uint32_t(i)] = (i % 11 == 0) ? 0 : 1;  // 11, 22, 33 skipped
  mc::State& s = mc::G();
  s.mixin = 0, s.kind = 0;
  s.ask.Clear();
  mc::NoteTickT(M, 100, Rd);
}
// sub_8337E6B8: the scroll follows the item (the cursor rides row 10).
static void Rescroll() {
  const int item = int(Rd(S + mc::kSItem));
  int scroll = item < 10 ? 0 : (kCount - item - 1 < 7 ? kCount - 18 : item - 10);
  g_mem[S + mc::kSScroll] = uint32_t(scroll);
}
// sub_8337DBC8: one step of the press word, skipping kind-0 rows, wrapping between 1 and count-1.
static void GameStep(uint32_t bits) {
  int item = int(Rd(S + mc::kSItem));
  const int dir = (bits & mc::kPressDown) ? 1 : (bits & mc::kPressUp) ? -1 : 0;
  if (!dir) return;
  do {
    item += dir;
    if (item >= kCount) item = 1;
    if (item < 1) item = kCount - 1;
  } while (Rd(S + mc::kSKinds + mc::kKindStride * uint32_t(item)) == 0);
  g_mem[S + mc::kSItem] = uint32_t(item);
  Rescroll();
}

// Row k's box: x 156..540, y 114 + 28k .. 142 + 28k (the layout's numbers, doubled).
static Box RowBox(int k) { return Box{156, 114.0f + 28 * k, 540, 142.0f + 28 * k}; }
static float RowY(int k) { return 128.0f + 28 * k; }
static Box NoTile(int, int) { return Box{}; }
static Box NoRow(int) { return Box{}; }

struct Walk {
  int presses = 0, accepts = 0, ticks = 0;
};
// Run the armed step until it says done (the fake game applies each press).
static Walk RunList(bool plant_chase, float chase_y = 0) {
  Walk w;
  bool done = false;
  while (!done && w.ticks < 300) {
    ++w.ticks;
    if (plant_chase) {  // the planted twin: re-aim at the row under the still pointer every tick
      const mc::Hit h = mc::Resolve(M, Rd, 200, chase_y, RowBox, NoTile);
      mc::Aim(h, false, false);
    }
    const uint32_t bits = mc::ListStepT(M, done, Rd);
    if (bits & mc::kPressAccept) ++w.accepts;
    if (bits & (mc::kPressUp | mc::kPressDown)) ++w.presses;
    GameStep(bits);
  }
  return w;
}

// ---- The part list as the game builds it (sub_8337CD28): kind 1 = a part category (its id at S+364 + 24 x item), kind 2 =
// that category's placed layers right below it, kind 0 = a header; rows past the count keep 255.
//   0 header | 1 cat 16 | 2, 3 layers | 4 cat 17 | 5 header | 6 cat 18 | 7, 8, 9 layers | 10..15 cats 19..24 | 16 cat 27 | 17, 18 layers
constexpr int kTreeCount = 19;
constexpr uint32_t kSCatOf = 364, kSGroup = 2248;
static uint32_t KindOf(int i) { return Rd(S + mc::kSKinds + mc::kKindStride * uint32_t(i)); }
static uint32_t CatOf(int i) { return Rd(S + kSCatOf + mc::kKindStride * uint32_t(i)); }
static void NewTree(int item, uint32_t mode, uint32_t group = 0) {
  g_mem.clear();
  g_mem[M] = mc::kListVtable;
  g_mem[M + 216] = 2;
  g_mem[S + mc::kSMode] = mode;
  g_mem[S + mc::kSItem] = uint32_t(item);
  g_mem[S + kSGroup] = group;
  const uint32_t kinds[kTreeCount] = {0, 1, 2, 2, 1, 0, 1, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 2, 2};
  const uint32_t cats[kTreeCount] = {0, 16, 0, 0, 17, 0, 18, 0, 0, 0, 19, 20, 21, 22, 23, 24, 27, 0, 0};
  for (int i = 0; i < 80; ++i) {
    g_mem[S + mc::kSKinds + mc::kKindStride * uint32_t(i)] = i < kTreeCount ? kinds[i] : 255;
    if (i < kTreeCount) g_mem[S + kSCatOf + mc::kKindStride * uint32_t(i)] = cats[i];
  }
  const int scroll = item < 10 ? 0 : (kTreeCount - item - 1 < 7 ? kTreeCount - 18 : item - 10);
  g_mem[S + mc::kSScroll] = uint32_t(scroll);
  mc::State& s = mc::G();
  s.mixin = 0, s.kind = 0;
  s.ask.Clear();
  mc::NoteTickT(M, 100, Rd);
}
static int ParentCat(int item) {
  for (int i = item - 1; i > 0; --i)
    if (KindOf(i) == 1) return int(CatOf(i));
  return 0;
}
static int GroupSize(uint32_t cat) {  // sub_8337D738: the kind-2 rows right below the category's row
  for (int i = 1; i < kTreeCount; ++i)
    if (KindOf(i) == 1 && CatOf(i) == cat) {
      int n = 0;
      while (i + 1 + n < kTreeCount && KindOf(i + 1 + n) == 2) ++n;
      return n;
    }
  return 0;
}
// sub_8337DBC8 on the tree, both modes, then sub_8337E6B8's scroll.
static void TreeStep(uint32_t bits) {
  const int dir = (bits & mc::kPressDown) ? 1 : (bits & mc::kPressUp) ? -1 : 0;
  if (!dir) return;
  const uint32_t mode = Rd(S + mc::kSMode), group = Rd(S + kSGroup);
  int item = int(Rd(S + mc::kSItem));
  if (item == kTreeCount - 1 && dir > 0) item = 1;
  else if (item == 1 && dir < 0) item = kTreeCount - 1;
  else item += dir;
  for (int n = 0; n < kTreeCount; ++n) {
    const uint32_t k = KindOf(item);
    if (mode == 0) {
      if (k == 0) { item += dir; continue; }
      if (k != 2) break;
      if (ParentCat(item) == 27) {  // the last category's layers: DOWN goes round to item 1, UP to the last other category
        if (dir > 0) item = 1;
        else for (int i = 1; i < kTreeCount; ++i) if (KindOf(i) == 1 && CatOf(i) != 27) item = i;
        continue;
      }
      item += dir;
    } else {
      if (k == 2) break;
      item -= GroupSize(group) * dir;  // out of the category's layers: round to its other end
    }
  }
  if (item >= 77) item = 1;
  g_mem[S + mc::kSItem] = uint32_t(item);
  const int scroll = item < 10 ? 0 : (kTreeCount - item - 1 < 7 ? kTreeCount - 18 : item - 10);
  g_mem[S + mc::kSScroll] = uint32_t(scroll);
}
static Walk RunTree() {
  Walk w;
  bool done = false;
  while (!done && w.ticks < 300) {
    ++w.ticks;
    const uint32_t bits = mc::ListStepT(M, done, Rd);
    if (bits & mc::kPressAccept) ++w.accepts;
    if (bits & (mc::kPressUp | mc::kPressDown)) ++w.presses;
    TreeStep(bits);
  }
  return w;
}

static void NewPicker(int row, int col, int rows = 4, int cols = 5, uint32_t category = 0) {
  g_mem.clear();
  g_mem[M] = mc::kPickVtable;
  g_mem[M + 216] = 2;
  g_mem[S + mc::kSCategory] = category;
  g_mem[S + mc::kSRows] = uint32_t(rows), g_mem[S + mc::kSCols] = uint32_t(cols);
  g_mem[S + mc::kSRow] = uint32_t(row), g_mem[S + mc::kSCol] = uint32_t(col);
  mc::State& s = mc::G();
  s.mixin = 0, s.kind = 0;
  s.ask.Clear();
  mc::NoteTickT(M, 100, Rd);
}
static Box TileBox(int r, int c) { return Box{164.0f + 192 * c, 138.0f + 120 * r, 348.0f + 192 * c, 250.0f + 120 * r}; }
static Walk RunTiles() {
  Walk w;
  bool done = false;
  while (!done && w.ticks < 300) {
    ++w.ticks;
    const uint32_t bits = mc::TileStepT(M, done, Rd);
    if (bits & mc::kPressAccept) ++w.accepts;
    int row = int(Rd(S + mc::kSRow)), col = int(Rd(S + mc::kSCol));
    if (bits & mc::kPressUp) --row, ++w.presses;
    if (bits & mc::kPressDown) ++row, ++w.presses;
    if (bits & mc::kPressLeft) --col, ++w.presses;
    if (bits & mc::kPressRight) ++col, ++w.presses;
    g_mem[S + mc::kSRow] = uint32_t(row), g_mem[S + mc::kSCol] = uint32_t(col);
  }
  return w;
}

int main(int argc, char** argv) {
  const bool chase = argc >= 3 && !std::strcmp(argv[1], "--plant") && !std::strcmp(argv[2], "chase");
  const bool jitter = argc >= 3 && !std::strcmp(argv[1], "--plant") && !std::strcmp(argv[2], "jitter");
  const bool stale = argc >= 3 && !std::strcmp(argv[1], "--plant") && !std::strcmp(argv[2], "stale");
  const bool zero = argc >= 3 && !std::strcmp(argv[1], "--plant") && !std::strcmp(argv[2], "zero");

  // ---- the row under the pointer
  NewList(5, 0);
  {
    const mc::Hit h = mc::Resolve(M, Rd, 200, RowY(7), RowBox, NoTile);
    CHECK(h.kind == mc::Kind::kList && h.item == 7, "pointer over row 7 (scroll 0) = item 7, got kind %u item %d", unsigned(h.kind), h.item);
  }
  g_mem[S + mc::kSScroll] = 3;
  {
    const mc::Hit h = mc::Resolve(M, Rd, 200, RowY(7), RowBox, NoTile);
    CHECK(h.kind == mc::Kind::kList && h.item == 10, "pointer over row 7 (scroll 3) = item 10, got %d", h.item);
    const mc::Hit out = mc::Resolve(M, Rd, 700, RowY(7), RowBox, NoTile);
    CHECK(out.kind == mc::Kind::kNone, "outside the rows gives none");
  }
  g_mem[S + mc::kSScroll] = 8;  // row 3 = item 11, a kind-0 row
  CHECK(mc::Resolve(M, Rd, 200, RowY(3), RowBox, NoTile).kind == mc::Kind::kNone, "a kind-0 row is not a target");
  g_mem[S + mc::kSMode] = 1;  // layer mode: only the cursor's own run of layers (kind 2) is a target
  CHECK(mc::Resolve(M, Rd, 200, RowY(3), RowBox, NoTile).kind == mc::Kind::kNone, "layer mode: a row that is not a layer is no target");
  g_mem[S + mc::kSMode] = 3;
  CHECK(mc::Resolve(M, Rd, 200, RowY(3), RowBox, NoTile).kind == mc::Kind::kNone, "mode 3 (the editor) takes no hover");

  // ---- the step counts, both ways
  NewList(5, 0);
  mc::Aim(mc::Hit{mc::Kind::kList, 9, 0, 0}, false, false);
  {
    const Walk w = RunList(false);
    CHECK(Rd(S + mc::kSItem) == 9 && w.presses == 4 && w.accepts == 0, "5 -> 9 = 4 downs, no accept (item %u presses %d accepts %d)",
          unsigned(Rd(S + mc::kSItem)), w.presses, w.accepts);
  }
  NewList(9, 0);
  mc::Aim(mc::Hit{mc::Kind::kList, 3, 0, 0}, false, false);
  {
    const Walk w = RunList(false);
    CHECK(Rd(S + mc::kSItem) == 3 && w.presses == 6, "9 -> 3 = 6 ups (item %u presses %d)", unsigned(Rd(S + mc::kSItem)), w.presses);
  }
  // a click walks, then accepts once; a click on the selection accepts at once
  NewList(5, 0);
  mc::Aim(mc::Hit{mc::Kind::kList, 8, 0, 0}, true, false);
  {
    const Walk w = RunList(false);
    CHECK(Rd(S + mc::kSItem) == 8 && w.presses == 3 && w.accepts == 1, "click 5 -> 8: 3 downs + 1 accept (%d, %d)", w.presses, w.accepts);
  }
  NewList(8, 0);
  mc::Aim(mc::Hit{mc::Kind::kList, 8, 0, 0}, true, false);
  {
    const Walk w = RunList(false);
    CHECK(w.presses == 0 && w.accepts == 1, "click on the selection = accept only (%d, %d)", w.presses, w.accepts);
  }
  // skipping: item 10 -> 12 passes the kind-0 row 11 in one press
  NewList(10, 0);
  mc::Aim(mc::Hit{mc::Kind::kList, 12, 0, 0}, false, false);
  CHECK(RunList(false).presses == 1 && Rd(S + mc::kSItem) == 12, "a kind-0 row is stepped over in one press");
  // a kind-0 target is never reached: stops on the flip, no accept, no endless walk
  NewList(9, 0);
  mc::Aim(mc::Hit{mc::Kind::kList, 11, 0, 0}, true, false);
  {
    const Walk w = RunList(false);
    CHECK(w.accepts == 0 && w.ticks < 20, "a kind-0 target stops (accepts %d ticks %d)", w.accepts, w.ticks);
  }

  // ---- a still pointer does not chase the scrolling list
  // hover row 14 at scroll 0 from item 5 (target item 14); the walk scrolls the list, the pointer stays on screen row 14
  NewList(5, 0);
  {
    const mc::Hit h = mc::Resolve(M, Rd, 200, RowY(14), RowBox, NoTile);
    mc::Aim(h, false, false);
    const Walk w = RunList(chase, RowY(14));
    CHECK(h.item == 14, "row 14 at scroll 0 = item 14");
    CHECK(Rd(S + mc::kSItem) == 14 && w.presses == 8,
          "a still pointer: the walk ends on the item hovered (14), not on the row under the moved list (item %u, %d presses)",
          unsigned(Rd(S + mc::kSItem)), w.presses);
  }

  // ---- a small move inside the hovered row does not re-aim (the list has scrolled under it); another row does
  NewList(15, 5);  // the cursor on screen row 10
  {
    int arms = 0;
    const auto arm = [&arms](uint32_t, mc::Kind) { ++arms; };
    const auto at = [&](float x, int k, bool click) {
      const mc::Hit h = mc::Resolve(M, Rd, x, RowY(k), RowBox, NoTile);
      if (jitter && !click) {  // the planted twin: every move re-aims
        if (mc::Aim(h, false, false)) ++arms;
        return;
      }
      mc::ArmT(h, click, false, arm);
    };
    at(200, 12, false);  // row 12 = item 17
    RunList(false);
    at(210, 12, false);  // a small move inside row 12: the list scrolled by 2, row 12 now shows item 19
    RunList(false);
    CHECK(Rd(S + mc::kSItem) == 17 && arms == 1, "a move inside the hovered row keeps the item (item %u, %d arms)",
          unsigned(Rd(S + mc::kSItem)), arms);
    at(200, 13, false);  // another row: what it shows now (scroll 7 + 13)
    RunList(false);
    CHECK(Rd(S + mc::kSItem) == 20 && arms == 2, "a move onto another row aims what it shows (item %u, %d arms)",
          unsigned(Rd(S + mc::kSItem)), arms);
    at(700, 13, false);  // off the rows, then back onto the same row: aimed again
    at(200, 13, false);
    CHECK(arms == 3, "leaving the rows forgets the hovered row (%d arms)", arms);
    RunList(false);      // (row 13 now = item 23)
    at(205, 13, true);  // a click on the hovered row: what it shows now, then the accept
    const Walk w = RunList(false);
    CHECK(arms == 4 && w.accepts == 1 && Rd(S + mc::kSItem) == 26, "a click aims what the row shows (item %u, %d arms, %d accepts)",
          unsigned(Rd(S + mc::kSItem)), arms, w.accepts);
  }

  // ---- a move onto a waiting click keeps it; another target replaces it; a click its step can no longer spend is dropped
  NewList(5, 0);
  mc::Aim(mc::Hit{mc::Kind::kList, 8, 0, 0}, true, true);
  mc::Aim(mc::Hit{mc::Kind::kList, 8, 0, 0}, false, true);
  CHECK(mc::G().ask.Load().select(), "a jitter move onto the clicked item keeps the click");
  mc::Aim(mc::Hit{mc::Kind::kList, 9, 0, 0}, false, true);
  CHECK(!mc::G().ask.Load().select() && mc::G().ask.Load().target == 9, "a move to another item drops the click");
  mc::Aim(mc::Hit{mc::Kind::kList, 8, 0, 0}, true, true);
  mc::Aim(mc::Hit{mc::Kind::kList, 8, 0, 0}, false, false);
  CHECK(!mc::G().ask.Load().select(), "a click whose step is no longer live (the press expiry) is not revived by a move");

  // ---- S114 ARMCORES: the target and its click are one word; the step spends only the word it read
  NewList(5, 0);
  mc::Aim(mc::Hit{mc::Kind::kList, 8, 0, 0}, true, false);
  RunList(false);
  CHECK(!mc::G().ask.Load().select(), "the click is spent on reaching its item");
  mc::Aim(mc::Hit{mc::Kind::kList, 8, 0, 0}, true, false);  // the same click again (the same value, a new serial)
  {
    const Walk w = RunList(false);
    CHECK(w.accepts == 1 && w.presses == 0, "the same click again accepts again (%d accepts, %d presses)", w.accepts, w.presses);
  }
  NewList(8, 0);
  mc::Aim(mc::Hit{mc::Kind::kList, 8, 0, 0}, true, false);
  {
    const wwe2k14::mouse_ask::Ask read = mc::G().ask.Load();  // the step's load
    mc::Aim(mc::Hit{mc::Kind::kList, 8, 0, 0}, true, false);  // an identical click lands before the step spends what it read
    bool done = false;
    CHECK(mc::Reached(mc::G(), read, done) == 0 && !done, "an identical click stored after the step's load is not spent with it");
    CHECK(RunList(false).accepts == 1, "that click is accepted at the next fill");
  }
  NewList(9, 0);
  mc::Aim(mc::Hit{mc::Kind::kList, 11, 0, 0}, true, false);  // a kind-0 target: the walk passes it (DOWN) and gives up
  RunList(false);
  mc::Aim(mc::Hit{mc::Kind::kList, 10, 0, 0}, false, false);  // a new ask the other way (UP)
  RunList(false);
  CHECK(Rd(S + mc::kSItem) == 10, "a new ask walks with its own memory, not the given-up walk's direction (item %u)", unsigned(Rd(S + mc::kSItem)));

  // ---- only what the game's step can land on is a target (sub_8337DBC8): no endless walk round the list
  NewTree(6, 0);  // parts mode: a layer row (kind 2) is stepped over
  CHECK(mc::Resolve(M, Rd, 200, RowY(8), RowBox, NoTile).kind == mc::Kind::kNone, "parts mode: a layer row (kind 2) is no target");
  CHECK(mc::Resolve(M, Rd, 200, RowY(10), RowBox, NoTile).item == 10, "parts mode: a category row is a target");
  NewTree(16, 0);  // the cursor on the last category (27); its layers 17, 18 below
  {
    const int k = 17 - int(Rd(S + mc::kSScroll));
    CHECK(mc::Resolve(M, Rd, 200, RowY(k), RowBox, NoTile).kind == mc::Kind::kNone,
          "the last category's layer is no target (DOWN onto it goes round to item 1)");
  }
  NewTree(16, 0);  // the walk itself: a press that sends the item the other way (the game's wrap) ends it
  mc::Aim(mc::Hit{mc::Kind::kList, 17, 0, 0}, false, false);
  {
    const Walk w = RunTree();
    CHECK(w.presses <= 1, "a wrap (DOWN gave item 1) ends the walk (%d presses, item %u)", w.presses, unsigned(Rd(S + mc::kSItem)));
  }
  NewTree(9, 1, 18);  // layers mode on category 18: the cursor goes round its layers 7..9 only
  CHECK(mc::Resolve(M, Rd, 200, RowY(12), RowBox, NoTile).kind == mc::Kind::kNone, "layers mode: another category's row is no target");
  CHECK(mc::Resolve(M, Rd, 200, RowY(3), RowBox, NoTile).kind == mc::Kind::kNone, "layers mode: another category's layer is no target");
  mc::Aim(mc::Resolve(M, Rd, 200, RowY(7), RowBox, NoTile), false, false);
  {
    const Walk w = RunTree();
    CHECK(Rd(S + mc::kSItem) == 7 && w.presses == 2, "layers mode: 9 -> 7 = 2 ups (item %u, %d presses)", unsigned(Rd(S + mc::kSItem)), w.presses);
  }
  NewTree(9, 1, 18);
  mc::Aim(mc::Hit{mc::Kind::kList, 12, 0, 0}, false, false);
  {
    const Walk w = RunTree();
    CHECK(w.presses <= 1, "layers mode: a walk out of the run ends at the game's wrap (%d presses, item %u)", w.presses, unsigned(Rd(S + mc::kSItem)));
  }
  NewList(38, 0);  // a target past the real end (count 40): DOWN from 39 goes round to 1, the walk ends there
  mc::Aim(mc::Hit{mc::Kind::kList, 45, 0, 0}, false, false);
  CHECK(RunList(false).presses <= 2, "a target past the end does not walk round the list");

  // ---- only a mixin that has the input is the live screen (sub_823BD358's gates +216 == 2, +212 >= [0x836F3AA4])
  NewList(5, 0);
  g_mem[M + 216] = 0;  // the part list after its accept (slot 5 cleared +216): the editor has the input
  mc::NoteTickT(M, 105, Rd);
  CHECK(!mc::IsLive(112), "a gated tick does not keep the screen live");
  {
    constexpr uint32_t M2 = 0x20000, S2 = M2 - 140;  // the stage picker opened over the (gated) part list
    g_mem[M2] = mc::kPickVtable, g_mem[M2 + 216] = 2, g_mem[S2 + mc::kSCategory] = 0;
    mc::NoteTickT(M2, 120, Rd);
    mc::NoteTickT(M, 120, Rd);
    CHECK(mc::G().mixin.load() == M2 && mc::G().kind.load() == uint32_t(mc::Kind::kTiles),
          "the gated part list's tick does not take the live screen from the picker (mixin %x)", unsigned(mc::G().mixin.load()));
  }

  // ---- the stage picker's tiles
  // ---- the stage picker's tiles
  NewPicker(0, 0);
  {
    const mc::Hit h = mc::Resolve(M, Rd, TileBox(2, 3).x0 + 10, TileBox(2, 3).y0 + 10, NoRow, TileBox);
    CHECK(h.kind == mc::Kind::kTiles && h.row == 2 && h.col == 3, "a tile at (2,3) gives row 2 col 3 (got %d, %d)", h.row, h.col);
    CHECK(mc::Resolve(M, Rd, 1270, 710, NoRow, TileBox).kind == mc::Kind::kNone, "outside the tiles gives none");
    CHECK(mc::Resolve(M, Rd, 170, 400, NoRow, TileBox).kind == mc::Kind::kTiles, "a tile of the last row hits");
    CHECK(mc::Resolve(M, Rd, 170 + 192 * 5, 150, NoRow, TileBox).kind == mc::Kind::kNone, "no sixth column");
    g_mem[S + mc::kSRows] = 2;  // a window of two rows
    CHECK(mc::Resolve(M, Rd, 170, 400, NoRow, TileBox).kind == mc::Kind::kNone, "a row past the shown count is not hit");
  }
  NewPicker(0, 0);
  mc::Aim(mc::Hit{mc::Kind::kTiles, 0, 2, 3}, false, false);
  {
    const Walk w = RunTiles();
    CHECK(Rd(S + mc::kSRow) == 2 && Rd(S + mc::kSCol) == 3 && w.presses == 5 && w.accepts == 0, "(0,0) -> (2,3): 5 presses, no accept (%d, %d)",
          w.presses, w.accepts);
  }
  NewPicker(3, 4);
  mc::Aim(mc::Hit{mc::Kind::kTiles, 0, 1, 0}, true, false);
  {
    const Walk w = RunTiles();
    CHECK(Rd(S + mc::kSRow) == 1 && Rd(S + mc::kSCol) == 0 && w.presses == 6 && w.accepts == 1,
          "(3,4) -> (1,0): 2 ups + 4 lefts, then one accept (%d presses, %d accepts)", w.presses, w.accepts);
  }

  // ---- which screen is live
  NewPicker(0, 0, 4, 5, 2);  // a category other than the stage grid
  CHECK(!mc::IsLive(101), "the picker's other categories are not covered");
  NewPicker(0, 0);
  CHECK(mc::IsLive(105) && !mc::IsLive(100 + mc::kLiveFrames + 1), "a screen is live while its tick is seen");
  g_mem[M] = 0x82039240;  // SELECT ARENA's grid vtable: not ours, the note stays put
  mc::NoteTickT(M, 500, Rd);
  CHECK(!mc::IsLive(501), "another vtable's tick is ignored (SELECT ARENA is unchanged)");

  // ---- the wheel: one native press per notch of THIS wheel (DECISIONS 2026-11-29 17:48 option A; S111 WIRE review); S114 ARMCORES
  // review: the notches are one mouse_ask CountCell word (WheelNotches), turned by the UI and spent / dropped by the step as read
  {
    namespace ma = wwe2k14::mouse_ask;
    constexpr int kAny = ma::CountCell::kNoLimit;
    const auto after = [stale](int32_t left, bool armed, int detents) {
      ma::CountCell c;
      if (left) c.Set(left, ma::Src::kOs);
      if (stale) c.Add(detents, ma::Src::kOs, -kAny, kAny);  // the twin: leftovers always kept
      else mc::WheelTurn(c, armed, detents, ma::Src::kOs);
      return c.Load().n;
    };
    CHECK(after(0, false, 1) == 1 && after(0, false, -2) == -2, "a first wheel presses its own notches");
    CHECK(after(2, true, 1) == 3 && after(2, true, -1) == 1, "a wheel while the last one still steps adds to (or turns back) its rest");
    CHECK(after(3, false, 1) == 1, "a wheel after a hover / click replaced the last one's step (or it expired) presses only its own notch (got %d)",
          after(3, false, 1));
    CHECK(after(-4, false, 2) == 2, "an old wheel's rest the other way is not subtracted from a new wheel (got %d)", after(-4, false, 2));
    ma::CountCell c;
    mc::WheelTurn(c, false, 2, ma::Src::kOs);
    CHECK(c.SpendOne() == 1 && c.SpendOne() == 1 && c.SpendOne() == 0, "each fill spends one notch, then the word is empty");
    mc::WheelTurn(c, false, 1, ma::Src::kOs);
    const ma::Count seen = c.Load();             // the step's load (its screen is gone: it will drop what it read)
    mc::WheelTurn(c, true, -3, ma::Src::kOs);    // the wheel turns before the drop (its step still armed: the rest is kept)
    if (zero) c.Clear();                         // the twin: the old `n = 0`
    else mc::WheelDrop(c, seen);
    CHECK(c.Load().n == -2, "a wheel turned after the step's load is not dropped with it (%d left, expected -2)", c.Load().n);
  }

  if (g_fail) {
    std::printf("mouse_caa_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_caa_unit: all pass\n");
  return 0;
}
