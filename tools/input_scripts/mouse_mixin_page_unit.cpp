// S111 MOUSEMIXIN: unit for src/mouse_mixin_page_rules.h (the generic mixin-page mouse: hover-select / click / LB-RB over rule tables).
// Pure: planted guest words in a map, planted rects, no game, no SDK. The cursor moves by the game's own move rule (the unit applies
// each pressed bit the way sub_823BC968 does), so the walks are checked end to end through the real Hover / Click / Step.
//   mouse_mixin_page_unit                 run every case (exit 0 = all pass)
//   mouse_mixin_page_unit --plant NAME    NAME = long_way (wrap ignored: the long way round) | item_row_major (item = row x 10 +
//                                         column) | tab_twice (an indicator click presses twice) | nearest_when_outside (a point
//                                         outside every cell picks cell (0, 0)) | scroll_ignored (the scrolled-list adapter answers
//                                         "cursor value = row", not scroll + row) | gate_ignored (the arena row's state gate is
//                                         not read: the host's mixin is a "list" in every state) | layout_direct (the layout is
//                                         read at page + layout_off, not through layout_via) | label_only (a row's pointer box is
//                                         its drawn label, not its band) | box_column (S111 FIXSTORY: the message box's list read
//                                         as the column axis, the YES / NO kinds' reading): the checks must SEE the plant, so it
//                                         exits 1 (prove: expect-fail)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;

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

static std::string g_plant;
static std::map<uint32_t, uint32_t> g_mem;
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }

// The unit's rects: cell (col, row) of any rule with a rect source (cells.first >= 0) is a 40 x 20 box at (100 + 50 col, 10 + 24 row)
// (one column when the rule has no column axis); the LB indicator is (200..240, 0..8), the RB (300..340, 0..8).
// The review's race (S111 MOUSEMIXIN review): when set, the first read of `race_at` stores `race_want` into `race_state->want`, as a
// UI-thread hover landing between the step's load of the ask and its exchange.
static mr::State* g_race_state = nullptr;
static uint32_t g_race_at = 0;
static uint64_t g_race_want = 0;
struct UnitEnv {
  uint64_t frame = 100;
  bool scripted = false, busy = false;  // the event being delivered is a script's; a script runs
  uint32_t Rd(uint32_t a) const {
    if (g_race_state && a == g_race_at) {
      g_race_state->want = g_race_want;
      g_race_state = nullptr;
    }
    return rd(a);
  }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return scripted; }
  bool ScriptBusy() const { return busy; }
  mr::Box CellBox(const mr::Rule& r, uint32_t, uint32_t, int col, int row) const {
    if (r.cells.first < 0) return {};
    const float cx = r.col.cur ? 100.f + 50.f * float(col) : 100.f, cy = 10.f + 24.f * float(row);
    return mr::Box{cx, cy, cx + 40, cy + 20, true};
  }
  mr::Box TabBox(const mr::Rule& r, uint32_t, uint32_t, bool rb) const {
    if ((rb ? r.cells.rb_element : r.cells.lb_element) < 0) return {};
    return rb ? mr::Box{300, 0, 340, 8, true} : mr::Box{200, 0, 240, 8, true};
  }
};

static void PlantPadTable() {
  put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
}
// The game's move (sub_823BC968) for the pressed direction bits of the mixin at `obj`: an axis moves only while its on word is set
// (row +32, column +48: sub_823BC968 +C / +120).
static void GameMove(const mr::Rule& r, uint32_t obj, uint32_t bits) {
  const auto step = [&](const mr::Axis& a, int d) {
    if (!a.cur) return;
    if (a.cur == mr::kMRow && !rd(obj + 32)) return;
    if (a.cur == mr::kMCol && !rd(obj + 48)) return;
    const int n = int(rd(obj + a.count_off)), wrap = int(rd(obj + a.wrap_off));
    int v = int(rd(obj + a.cur)) + d;
    if (v < 0) v = wrap ? n - 1 : 0;
    if (v >= n) v = wrap ? 0 : n - 1;
    put(obj + a.cur, uint32_t(v));
  };
  if (bits & mr::kUp) step(r.row, -1);
  if (bits & mr::kDown) step(r.row, +1);
  if (bits & mr::kLeft) step(r.col, -1);
  if (bits & mr::kRight) step(r.col, +1);
}

static int RuleIndex(const mr::Rule* t, int n, const char* name) {
  for (int i = 0; i < n; ++i)
    if (std::strcmp(t[i].name, name) == 0) return i;
  return -1;
}

// Plant a page whose filled object is `obj` (page vtable at obj - page_off, the mixin's counts and cursor).
static void PlantPage(const mr::Rule& r, uint32_t obj, int rows, int cols, int wrap_row, int cur_row, int cur_col) {
  put(obj - r.page_off, r.page_vt);
  put(obj + mr::kMPadSlot, 0);
  put(obj + mr::kMRow, uint32_t(cur_row)), put(obj + mr::kMRows, uint32_t(rows)), put(obj + mr::kMRowWrap, uint32_t(wrap_row));
  put(obj + mr::kMCol, uint32_t(cur_col)), put(obj + mr::kMCols, uint32_t(cols)), put(obj + mr::kMColWrap, 0);
  put(obj + 32, 1), put(obj + 48, 1);  // both axes on (the mixin ctor sub_823BE530's defaults)
}

// The seam's odd adapter (S111 SEAM): a scrolled list. The cursor is the ABSOLUTE item (the mixin's row word, 70 items); six rows are
// on screen, from the scroll word; a pointed row r means the cursor value scroll + r. Everything else is the Rule's default answer.
static uint32_t g_scroll_word = 0;
struct ScrollEnv : UnitEnv {
  uint32_t obj_scroll = 0;
  int Shown(const mr::Rule&, uint32_t, bool) const { return 6; }
  int Target(const mr::Rule&, uint32_t obj, int, int row, bool col_axis) const {
    if (col_axis) return 0;
    return g_plant == "scroll_ignored" ? row : row + int(rd(obj + g_scroll_word));
  }
};

struct Walk {
  int fills = 0, presses = 0, accepts = 0, lbs = 0, rbs = 0;
  uint32_t bits[16] = {};
  bool done = false;
};
// Fill the page until the action is done: each fill is the game's own, then our step; the game's move applies the pressed bits.
template <class E>
static Walk RunFills(mr::State& s, E& e, uint32_t obj, int max_fills) {
  Walk w;
  for (int f = 0; f < max_fills && !w.done; ++f) {
    e.frame++;
    put(obj + 56, 0);  // the tick clears the press word before the fills (sub_823BD358 +24); the player pressed nothing
    const int ri = mr::NoteFill(s, e, obj);
    const mr::StepResult st = mr::Step(s, e, obj);
    if (w.fills < 16) w.bits[w.fills] = st.bits;
    ++w.fills;
    if (st.bits & (mr::kUp | mr::kDown | mr::kLeft | mr::kRight)) ++w.presses;
    if (st.bits & mr::kAccept) ++w.accepts;
    if (st.bits & mr::kLb) w.lbs += g_plant == "tab_twice" ? 2 : 1;
    if (st.bits & mr::kRb) ++w.rbs;
    if (ri >= 0) GameMove(s.table[ri], obj, st.bits);
    if (g_scroll_word) {  // the scrolled list keeps the cursor inside its six-row window
      const uint32_t cur = rd(obj + mr::kMRow), sc = rd(obj + g_scroll_word);
      if (cur < sc) put(obj + g_scroll_word, cur);
      if (cur > sc + 5) put(obj + g_scroll_word, cur - 5);
    }
    w.done = st.done;
  }
  return w;
}

static mr::Cell CellAtUnderTest(UnitEnv& e, const mr::Rule& r, uint32_t obj, float x, float y) {
  mr::Cell c = mr::CellAt(e, r, obj, x, y);
  if (g_plant == "nearest_when_outside" && !c.ok) return mr::Cell{0, 0, true};
  return c;
}
static int FindUnderTest(UnitEnv& e, uint32_t obj, const mr::Rule* t, int n) {
  static mr::Rule copy[32];
  if (g_plant == "gate_ignored" && n <= 32) {
    for (int i = 0; i < n; ++i) copy[i] = t[i], copy[i].gate_states = 0;
    return mr::Find(e, obj, mr::Hook::MixinFill, copy, n);
  }
  return mr::Find(e, obj, mr::Hook::MixinFill, t, n);
}
static uint32_t LayoutUnderTest(UnitEnv& e, const mr::Rule& r, uint32_t page) {
  if (g_plant == "layout_direct") return rd(page + r.cells.layout_off);
  return mr::LayoutOf(e, r, page);
}
static int ItemUnderTest(const mr::Rule& r, int col, int row) {
  if (g_plant == "item_row_major" && r.item_stride) return row * int(r.item_stride) + col;
  return mr::Item(r, col, row);
}
// The drawn boxes of a layout's elements (the recorder's answer, ui_box_recorder_core.h Find), planted by element number; BandEnv's
// CellBox is the SDK Env's: DrawnCellBox over them.
static std::map<int, mr::Box> g_drawn;
struct BandEnv : UnitEnv {
  mr::Box ElementBox(const mr::Rule&, uint32_t, int32_t element) const {
    const auto it = g_drawn.find(element);
    return it == g_drawn.end() ? mr::Box{} : it->second;
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const {
    mr::Rule rr = r;
    if (g_plant == "label_only") rr.cells.band_first = -1;
    return mr::DrawnCellBox(*this, rr, page, col, row);
  }
};
static int DeltaUnderTest(int cur, int target, int count, bool wrap) {
  if (g_plant == "long_way") return target - cur;
  return mr::Delta(cur, target, count, wrap);
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  PlantPadTable();
  const mr::Rule* T = mr::kRules;
  const int N = mr::kRuleCount;

  // ---- The shipped tables: the rows exist, keys are unique, the settled element numbers are the note's, and no row claims a settled rect.
  for (int i = 0; i < N; ++i)
    for (int j = i + 1; j < N; ++j)
      CHECK(!(T[i].hook == T[j].hook && T[i].page_vt == T[j].page_vt), "duplicate key %s / %s", T[i].name, T[j].name);
  for (const char* n : {"finisher_edit", "finisher_editor", "moveset_categories", "arena_categories", "entrance_first_a", "entrance_first_b",
                        "message_box_list"})
    CHECK(RuleIndex(T, N, n) >= 0, "table row %s is missing", n);
  // S111 SEAM: the entrance_part row was dead (its widget is a pointer, its press word at another offset: it could never match).
  CHECK(RuleIndex(T, N, "entrance_part") < 0, "the dead entrance_part row is back");
  // The part page as a unit-only plain rule (six fixed rows, fixed d-pad bits): what the walk and the cells do for a count-less page.
  const mr::Rule EP{"entrance_part_unit", mr::Hook::InMatchFill, 0x821B5D30, 0, mr::Axis{36, 0, 6, 0, false}, mr::kNoAxis, 0, false,
                    mr::Cells{0, 594, 1, 0, -1, -1, false}, "unit-only"};
  const mr::Rule& MS = T[RuleIndex(T, N, "moveset_categories")];
  CHECK(EP.cells.first == 594 && EP.row.fixed == 6 && EP.row.cur == 36 && EP.hook == mr::Hook::InMatchFill, "entrance part row");
  CHECK(MS.cells.first == 776 && MS.cells.layout_off == 636 && MS.cells.layout_via == 0 && MS.row.cur == mr::kMRow && MS.page_off == 28 &&
            MS.gate_states == 0,
        "moveset row");
  // S111 FIXMIXIN: a rule is settled only when its element rule is [C] (its boxes then come from the game's draws): the moveset
  // CATEGORIES (776 + k, ROWRULE), the arena category list (333 + k, sub_8338A308) and the message box's list rows (138 + k,
  // sub_82920A40; S111 FIXSTORY). The rest stay off.
  for (int i = 0; i < N; ++i) {
    const bool on = std::strcmp(T[i].name, "moveset_categories") == 0 || std::strcmp(T[i].name, "arena_categories") == 0 ||
                    std::strcmp(T[i].name, "message_box_list") == 0;
    CHECK(T[i].cells.settled == on, "%s: settled %d", T[i].name, int(T[i].cells.settled));
  }
  {
    const mr::Rule& MB = T[RuleIndex(T, N, "message_box_list")];
    CHECK(MB.page_vt == 0x82047548 && MB.page_off == 28 && MB.row.cur == mr::kMRow && MB.row.count_off == mr::kMRows && MB.col.cur == 0 &&
              MB.cells.layout_off == 1960 && MB.cells.layout_via == 0 && MB.cells.first == 138 && MB.cells.row_step == 1 &&
              MB.cells.band_first == -1 && MB.gate_states == 0 && MB.pad_table,
          "message box row: the box class, its mixin's row words, labels 138 + k of [box + 1960]");
  }
  // The finisher EDIT list shows the ten rows of ONE page (column = the page of ten): the column is not a pointer target.
  CHECK(T[RuleIndex(T, N, "finisher_edit")].col.cur == 0, "finisher_edit: the page column is a hover axis");

  // ---- A two-field grid (unit-only: the finisher EDIT row with both axes on screen): a pointer over cell (3, 2) = item 23, through
  // the real Hover; the walk is 2 x RIGHT then 3 x DOWN.
  {
    mr::Rule fin[1] = {T[RuleIndex(T, N, "finisher_edit")]};
    fin[0].col = mr::kMixinCol;                         // the unit's grid has both axes on screen
    fin[0].cells.first = 0, fin[0].cells.col_step = 1;  // the unit's boxes
    const uint32_t obj = 0x40000000u + 28;
    PlantPage(fin[0], obj, 10, 8, 0, 0, 0);
    UnitEnv e;
    mr::State s;
    s.table = fin, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    // "cell (3, 2)" = row 3 of column (page) 2: item = column x 10 + row = 23 (sub_82276930)
    const mr::Cell c = CellAtUnderTest(e, fin[0], obj, 100.f + 100.f + 5, 10.f + 72.f + 5);
    CHECK(c.ok && c.col == 2 && c.row == 3, "cell under the pointer: ok %d col %d row %d", c.ok, c.col, c.row);
    CHECK(ItemUnderTest(fin[0], c.col, c.row) == 23, "item %d, want 23", ItemUnderTest(fin[0], c.col, c.row));
    CHECK(mr::Hover(s, e, 205, 87), "hover taken");
    const mr::Want t = mr::Unpack(s.want.load());
    CHECK(t.valid && !t.click && t.col == 2 && t.row == 3, "target (%d, %d)", t.col, t.row);
    const Walk w = RunFills(s, e, obj, 20);
    CHECK(w.presses == 5 && w.accepts == 0 && w.done, "hover walk: %d presses, %d accepts", w.presses, w.accepts);
    CHECK(w.bits[0] == mr::kRight && w.bits[1] == mr::kRight && w.bits[2] == mr::kDown && w.bits[3] == mr::kDown && w.bits[4] == mr::kDown,
          "steps %x %x %x %x %x", w.bits[0], w.bits[1], w.bits[2], w.bits[3], w.bits[4]);
    CHECK(rd(obj + mr::kMCol) == 2 && rd(obj + mr::kMRow) == 3, "cursor ends at (%u, %u)", rd(obj + mr::kMCol), rd(obj + mr::kMRow));
    // A click on column 1, row 4 walks there (1 left, 1 down) and presses accept once.
    CHECK(mr::Click(s, e, 100.f + 50 + 5, 10.f + 96 + 5), "click taken");
    const Walk k = RunFills(s, e, obj, 20);
    CHECK(k.presses == 2 && k.accepts == 1 && k.done, "click walk: %d presses, %d accepts", k.presses, k.accepts);
    CHECK(rd(obj + mr::kMCol) == 1 && rd(obj + mr::kMRow) == 4, "click cursor (%u, %u)", rd(obj + mr::kMCol), rd(obj + mr::kMRow));
    CHECK(DeltaUnderTest(0, 3, 8, false) == 3, "no wrap: direct");
  }

  // ---- Moveset CATEGORIES: 14 rows, wrap on: row 1 -> 12 is 3 x UP the short way; 12 -> 1 is 3 x DOWN.
  {
    CHECK(DeltaUnderTest(1, 12, 14, true) == -3, "wrap 1 -> 12: %d, want -3", DeltaUnderTest(1, 12, 14, true));
    CHECK(DeltaUnderTest(12, 1, 14, true) == 3, "wrap 12 -> 1: %d, want 3", DeltaUnderTest(12, 1, 14, true));
    CHECK(DeltaUnderTest(2, 9, 14, true) == 7, "wrap tie goes forward: %d", DeltaUnderTest(2, 9, 14, true));
    CHECK(DeltaUnderTest(1, 12, 14, false) == 11, "clamp: direct");
    mr::Rule ms[1] = {MS};
    const uint32_t obj = 0x40100000u + 28;
    PlantPage(ms[0], obj, 14, 0, 1, 1, 0);
    UnitEnv e;
    mr::State s;
    s.table = ms, s.table_count = 1;
    CHECK(mr::Find(e, obj, mr::Hook::MixinFill, ms, 1) == 0, "the page is found by its own vtable");
    mr::NoteFill(s, e, obj);
    CHECK(mr::Hover(s, e, 105, 10.f + 24 * 12 + 5), "hover taken");
    const Walk w = RunFills(s, e, obj, 20);
    CHECK(w.presses == 3 && w.bits[0] == mr::kUp && w.bits[1] == mr::kUp && w.bits[2] == mr::kUp, "short way: %d presses, bits %x %x %x",
          w.presses, w.bits[0], w.bits[1], w.bits[2]);
    CHECK(rd(obj + mr::kMRow) == 12 && w.accepts == 0, "cursor on row 12: %u", rd(obj + mr::kMRow));
    // A click on row 1 from row 12: three DOWN (12 -> 13 -> 0 -> 1), then accept.
    CHECK(mr::Click(s, e, 105, 10.f + 24 * 1 + 5), "click taken");
    const Walk k = RunFills(s, e, obj, 20);
    CHECK(k.presses == 3 && k.bits[0] == mr::kDown && k.accepts == 1, "click short way: %d presses, %d accepts", k.presses, k.accepts);
    // A click on the row the cursor is on presses accept at once.
    CHECK(mr::Click(s, e, 105, 10.f + 24 * 1 + 5), "click on the cursor row");
    const Walk z = RunFills(s, e, obj, 5);
    CHECK(z.presses == 0 && z.accepts == 1 && z.fills == 1, "accept at once: %d presses, %d accepts, %d fills", z.presses, z.accepts, z.fills);
  }

  // ---- S111 FIXMIXIN: the arena category list. The editor host H's own mixin is at H+28; the rule holds only in the list states of
  // the post-move's dispatch table (12-15, 18, 22, 25, 30); the rows are elements 333 + k of the layout [[H+884]+32].
  {
    const mr::Rule& AR = T[RuleIndex(T, N, "arena_categories")];
    CHECK(AR.page_vt == 0x821B7CF8 && AR.page_off == 28 && AR.row.cur == mr::kMRow && AR.col.cur == 0 && AR.cells.first == 333 &&
              AR.cells.row_step == 1 && AR.cells.layout_off == 32 && AR.cells.layout_via == 884 && AR.gate_off == 264,
          "arena row");
    const uint32_t H = 0x41100000u, obj = H + 28, L = 0x41200000u, X = 0x41300000u;
    PlantPage(AR, obj, 9, 0, 1, 0, 0);
    put(H + 884, L), put(L + 32, X), put(H + 32, 0x41400000u);  // H+32 is another word: the layout is the list object's
    UnitEnv e;
    CHECK(LayoutUnderTest(e, AR, H) == X, "arena layout %08x, want [[H+884]+32] = %08x", LayoutUnderTest(e, AR, H), X);
    put(0x41500000u + 636, 0x41600000u);
    CHECK(LayoutUnderTest(e, MS, 0x41500000u) == 0x41600000u, "moveset layout = [page+636]");
    const int ai = RuleIndex(T, N, "arena_categories");
    for (uint32_t st : {12u, 13u, 14u, 15u, 18u, 22u, 25u, 30u}) {
      put(H + 264, st);
      CHECK(FindUnderTest(e, obj, T, N) == ai, "state %u: the list has the row", st);
    }
    for (uint32_t st : {1u, 11u, 16u, 17u, 20u, 24u, 26u, 33u, 35u, 64u, 0xFFFFFFFFu}) {
      put(H + 264, st);
      CHECK(FindUnderTest(e, obj, T, N) < 0, "state %u: another list has the row, the rule must not hold", st);
    }
    // A click on row 3 in a list state: 3 x DOWN (9 rows, wrap on, the short way), then accept.
    put(H + 264, 12);
    mr::State s;
    mr::NoteFill(s, e, obj);
    CHECK(s.rule.load() == ai, "the arena list is noted: rule %d", s.rule.load());
    CHECK(mr::Click(s, e, 105, 10.f + 24 * 3 + 5), "arena click taken");
    const Walk k = RunFills(s, e, obj, 20);
    CHECK(rd(obj + mr::kMRow) == 3 && k.presses == 3 && k.accepts == 1 && k.done, "arena click: row %u, %d presses, %d accepts",
          rd(obj + mr::kMRow), k.presses, k.accepts);
    // The state moves to another list while a hover is armed: the step presses nothing, the next fill forgets the page.
    CHECK(mr::Hover(s, e, 105, 10.f + 24 * 7 + 5), "arena hover taken");
    put(H + 264, 16);
    put(obj + 56, 0);
    const mr::StepResult st = mr::Step(s, e, obj);
    CHECK(st.bits == 0 && st.done, "state 16: the step pressed %x", st.bits);
    mr::NoteFill(s, e, obj);
    CHECK(!mr::Up(s, e) && s.obj.load() == 0, "state 16: the page is still served");
  }

  // ---- S111 FIXMIXIN review (Jarrod: a row takes the mouse across the WHOLE row it takes up): the pointer box of a row is its band
  // element, down to the next row's top. Planted draws in the moveset's own geometry (MnLayHD p23/7000 record 80, screen pixels):
  // label 776 + k = its measured string from x 24, band 759 + k = x 0..512, 24 high at the label's y; rows 11.. sit 4 px lower
  // (the beta|_red line 382..386 between rows 10 and 11).
  {
    g_drawn.clear();
    const auto top = [](int k) { return k < 11 ? 118.f + 24.f * float(k) : 122.f + 24.f * float(k); };
    for (int k = 0; k < 14; ++k) {
      g_drawn[776 + k] = mr::Box{24, top(k) + 3, 24 + 90.f + 4.f * float(k), top(k) + 19, true};
      g_drawn[759 + k] = mr::Box{0, top(k), 512, top(k) + 24, true};
    }
    CHECK(MS.cells.band_first == 759 && T[RuleIndex(T, N, "arena_categories")].cells.band_first == 323, "band elements 759 / 323");
    const uint32_t obj = 0x41700000u + 28;
    PlantPage(MS, obj, 14, 0, 1, 0, 0);
    BandEnv e;
    const auto at = [&](float x, float y) { return mr::CellAt(e, MS, obj, x, y); };
    mr::Cell c = at(480, top(3) + 12);  // row 3's empty right side (its label ends at x 126)
    CHECK(c.ok && c.row == 3, "the right side of row 3: ok %d row %d", int(c.ok), c.row);
    c = at(240, 384);  // between rows 10 (358..382) and 11 (386..410): the row step gives it to row 10
    CHECK(c.ok && c.row == 10, "between rows 10 and 11: ok %d row %d", int(c.ok), c.row);
    c = at(240, 387);
    CHECK(c.ok && c.row == 11, "the top of row 11: ok %d row %d", int(c.ok), c.row);
    c = at(240, top(4) + 23.5f);  // the bottom of row 4, abutting row 5
    CHECK(c.ok && c.row == 4, "the bottom of row 4: ok %d row %d", int(c.ok), c.row);
    // A row whose label the game did not draw is no target, whatever its band.
    g_drawn.erase(776 + 5);
    c = at(480, top(5) + 12);
    CHECK(!c.ok, "row 5's label is not drawn, yet row %d is a target", c.row);
    // A band not drawn leaves the label's own box (its right side is then nothing).
    g_drawn.erase(759 + 6);
    CHECK(at(40, top(6) + 10).row == 6 && !at(480, top(6) + 12).ok, "row 6 without its band: the label only");
    // A band that does not hold its label's middle (a wrong band number) is not that row's: the label's own box.
    g_drawn[759 + 7] = mr::Box{0, top(9), 512, top(9) + 24, true};
    CHECK(!at(480, top(7) + 12).ok && at(480, top(9) + 12).row == 9, "row 7's band is row 9's place");
    // A hover on the right side of row 8 walks there (the stepper's real Hover / Step on these boxes).
    mr::State s;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Hover(s, e, 500, top(8) + 2), "band hover taken");
    const Walk w = RunFills(s, e, obj, 20);
    CHECK(rd(obj + mr::kMRow) == 8 && w.presses == 6 && w.accepts == 0, "band hover: row %u, %d presses", rd(obj + mr::kMRow), w.presses);
  }

  // ---- Entrance part page: the pointer over element 596 (the third of 594..599) is row 2; outside every row is none.
  {
    mr::Rule ep[1] = {EP};
    const uint32_t obj = 0x40200000u;
    put(obj + ep[0].row.cur, 0);
    UnitEnv e;
    CHECK(ep[0].cells.first + 2 * ep[0].cells.row_step == 596, "row 2 is element 596");
    CHECK(mr::Count(e, obj, ep[0].row) == 6, "six rows: %d", mr::Count(e, obj, ep[0].row));
    const mr::Cell in = CellAtUnderTest(e, ep[0], obj, 110, 10.f + 48.f + 5);
    CHECK(in.ok && in.row == 2 && in.col == 0, "part page row: ok %d row %d", in.ok, in.row);
    CHECK(!CellAtUnderTest(e, ep[0], obj, 5, 500).ok, "outside gives none");
    mr::Want w{true, false, -1, 2};
    int downs = 0;
    for (int f = 0; f < 8; ++f) {
      bool arrived = false;
      const uint32_t bits = mr::Next(e, ep[0], obj, w, arrived);
      if (arrived) break;
      downs += bits == mr::kDown;  // the widget's fixed d-pad bits (no pad table)
      put(obj + ep[0].row.cur, rd(obj + ep[0].row.cur) + 1);
    }
    CHECK(downs == 2, "the part page walk: %d downs", downs);
  }

  // ---- Outside: a hover over nothing drops the target and presses nothing; a hover fixes its target once; a pending click wins.
  {
    mr::Rule ms[1] = {MS};
    const uint32_t obj = 0x40300000u + 28;
    PlantPage(ms[0], obj, 14, 0, 1, 4, 0);
    UnitEnv e;
    mr::State s;
    s.table = ms, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Hover(s, e, 5, 900) && !mr::Unpack(s.want.load()).valid, "outside: no target");
    CHECK(!mr::Click(s, e, 5, 900), "a click outside is not taken");
    const Walk w = RunFills(s, e, obj, 4);
    CHECK(w.presses == 0 && w.accepts == 0, "outside presses nothing: %d / %d", w.presses, w.accepts);
    CHECK(mr::Hover(s, e, 105, 10.f + 24 * 7 + 5), "hover accepted");
    put(obj + mr::kMRow, 9);  // the cursor moves on by itself: the target stays row 7
    CHECK(mr::Unpack(s.want.load()).row == 7, "a hover fixes the target once");
    s.want = mr::Pack(mr::Want{true, true, -1, 3}, 5), s.click_frame = e.frame;  // a click armed this frame
    CHECK(!mr::Hover(s, e, 105, 10.f + 24 * 7 + 5) && mr::Unpack(s.want.load()).row == 3, "a pending click wins over a hover");
    // The page stops filling (another page has the input): the state forgets it, nothing is pressed.
    put(obj - 28, 0);
    mr::NoteFill(s, e, obj);
    CHECK(!mr::Up(s, e) && !mr::Hover(s, e, 105, 10), "a page that is gone is not served");
  }

  // ---- LB / RB indicators on a tabbed page (a unit-only row with indicator elements): one click = one press, then nothing.
  {
    mr::Rule tr[1] = {MS};
    tr[0].cells.lb_element = 1000, tr[0].cells.rb_element = 1001;
    const uint32_t obj = 0x40400000u + 28;
    PlantPage(tr[0], obj, 14, 0, 1, 0, 0);
    UnitEnv e;
    mr::State s;
    s.table = tr, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 210, 3), "the LB indicator click is taken");
    const Walk w = RunFills(s, e, obj, 5);
    CHECK(w.lbs == 1 && w.rbs == 0 && w.presses == 0 && w.accepts == 0, "one LB press: LB %d RB %d", w.lbs, w.rbs);
    CHECK(mr::Click(s, e, 310, 3), "the RB indicator click is taken");
    const Walk r = RunFills(s, e, obj, 5);
    CHECK(r.rbs == 1 && r.lbs == 0, "one RB press: LB %d RB %d", r.lbs, r.rbs);
    // Both clicks before a fill: one per tick, LB first.
    mr::Click(s, e, 210, 3), mr::Click(s, e, 310, 3);
    const Walk b = RunFills(s, e, obj, 6);
    CHECK(b.lbs == 1 && b.rbs == 1 && b.bits[0] == mr::kLb && b.bits[1] == mr::kRb, "one each, LB first: %x %x", b.bits[0], b.bits[1]);
    // The shipped moveset row has no indicator elements: a click at the same spot is not a tab press.
    mr::Rule plain[1] = {MS};
    mr::State s2;
    s2.table = plain, s2.table_count = 1;
    mr::NoteFill(s2, e, obj);
    CHECK(!mr::Click(s2, e, 210, 3) && s2.tabs.load() == 0, "no indicator element: no tab press");
  }

  // ---- S111 SEAM: a scrolled list through one odd adapter. Hovering / clicking a visible row reaches scroll + row by the game's own
  // presses, far below the six rows on screen. The planted twin (scroll ignored) walks to the wrong item.
  {
    mr::Rule sl[1] = {MS};
    const uint32_t obj = 0x40E00000u + 28;
    g_scroll_word = 200;
    PlantPage(sl[0], obj, 70, 0, 0, 4, 0);
    put(obj + g_scroll_word, 4);  // items 4..9 on screen, the cursor on the top one
    ScrollEnv e;
    mr::State s;
    s.table = sl, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 105, 10.f + 24 * 5 + 5), "(scroll) click taken");
    CHECK(mr::Unpack(s.want.load()).row == 9, "(scroll) row 5 of the window aims at item 9: %d", mr::Unpack(s.want.load()).row);
    const Walk k = RunFills(s, e, obj, 40);
    CHECK(rd(obj + mr::kMRow) == 9 && k.presses == 5 && k.accepts == 1 && k.done, "(scroll) item %u, %d presses, %d accepts (want 9, 5, 1)",
          rd(obj + mr::kMRow), k.presses, k.accepts);
    // The window far down: scroll 40, cursor on the top row: row 3 is item 43, past the 6 rows and the first 40 items.
    put(obj + mr::kMRow, 40), put(obj + g_scroll_word, 40);
    CHECK(mr::Hover(s, e, 105, 10.f + 24 * 3 + 5), "(scroll) hover taken");
    const Walk m = RunFills(s, e, obj, 40);
    CHECK(rd(obj + mr::kMRow) == 43 && m.presses == 3 && m.accepts == 0, "(scroll) item %u, %d presses (want 43, 3)", rd(obj + mr::kMRow),
          m.presses);
    // An item past the count is not reachable: the count is read through the same seam (70 items: row 5 of a window at 68 = 73).
    put(obj + mr::kMRow, 68), put(obj + g_scroll_word, 68);
    CHECK(mr::Click(s, e, 105, 10.f + 24 * 5 + 5), "(scroll) click past the end taken");
    const Walk z = RunFills(s, e, obj, 40);
    CHECK(z.accepts == 0 && z.done, "(scroll) a target past the count pressed accept: %d", z.accepts);
    g_scroll_word = 0;
  }
  {
    // S111 SEAM review: the seam's Target is read ONCE, when the pointer aims (a hover / click fixes its target), never again at a
    // fill: the walk's own presses scroll the window under the pointed row (the arena part list's cursor rides one row, so every
    // press scrolls). 8 items, wrap on, window 0..5, cursor 0: a click on row 5 (item 5) is 3 x UP the short way (0 -> 7 -> 6 -> 5);
    // the first UP wraps to 7 and scrolls the window to 2..7, where row 5 would mean item 7.
    mr::Rule sl[1] = {MS};
    const uint32_t obj = 0x40F00000u + 28;
    g_scroll_word = 200;
    PlantPage(sl[0], obj, 8, 0, 1, 0, 0);
    put(obj + g_scroll_word, 0);
    ScrollEnv e;
    mr::State s;
    s.table = sl, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 105, 10.f + 24 * 5 + 5), "(scroll wrap) click taken");
    const Walk k = RunFills(s, e, obj, 20);
    CHECK(rd(obj + mr::kMRow) == 5 && k.presses == 3 && k.accepts == 1 && k.done,
          "(scroll wrap) accepted on item %u after %d presses, %d accepts (want 5, 3, 1: the target moved with the window)",
          rd(obj + mr::kMRow), k.presses, k.accepts);
    g_scroll_word = 0;
  }
  {
    // S111 SEAM review: an Env method of the exact shape is SEEN for each remaining question (the requires-check falls back to the
    // Rule's answer silently when a shape does not match, so each one is asked here once).
    struct AxisEnv : UnitEnv {
      int Cursor(const mr::Rule&, uint32_t obj, bool) const { return int(rd(obj + 200)); }
      int Count(const mr::Rule&, uint32_t, bool) const { return 6; }
      int Shown(const mr::Rule&, uint32_t, bool) const { return 3; }
      int Element(const mr::Rule&, int, int row) const { return 5000 + row; }
    };
    const mr::Rule& r = MS;
    const uint32_t obj = 0x41000000u + 28;
    PlantPage(r, obj, 14, 0, 0, 0, 0);
    put(obj + 200, 2);
    AxisEnv e;
    UnitEnv plain;
    bool arrived = false, unreachable = false;
    CHECK(mr::Next(e, r, obj, mr::Want{true, false, -1, 4}, arrived, unreachable) == mr::kDown && !arrived && !unreachable,
          "(seam) Cursor 2 -> 4 is DOWN");
    mr::Next(e, r, obj, mr::Want{true, false, -1, 2}, arrived, unreachable);
    CHECK(arrived && !unreachable, "(seam) the Env's Cursor was not asked (row word 0, Cursor 2)");
    mr::Next(e, r, obj, mr::Want{true, false, -1, 7}, arrived, unreachable);
    CHECK(unreachable, "(seam) the Env's Count (6) was not asked: row 7 of the word's 14 walked");
    CHECK(mr::CellAt(e, r, obj, 105, 10.f + 24 * 2 + 5).ok && !mr::CellAt(e, r, obj, 105, 10.f + 24 * 3 + 5).ok,
          "(seam) the Env's Shown (3) was not asked");
    CHECK(mr::AskElement(e, r, 0, 4) == 5004 && mr::AskElement(plain, r, 0, 4) == 780, "(seam) Element %d / default %d",
          mr::AskElement(e, r, 0, 4), mr::AskElement(plain, r, 0, 4));
  }

  // ---- S111 MOUSEMIXIN review cases.
  {
    // (a) A click whose row is gone when the fill comes (the count shrank): no accept on whatever row the cursor is on.
    mr::Rule ms[1] = {MS};
    const uint32_t obj = 0x40500000u + 28;
    PlantPage(ms[0], obj, 14, 0, 0, 2, 0);
    UnitEnv e;
    mr::State s;
    s.table = ms, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 105, 10.f + 24 * 9 + 5), "(a) click taken");
    put(obj + mr::kMRows, 5);
    const Walk k = RunFills(s, e, obj, 30);
    CHECK(k.accepts == 0 && k.done, "(a) a target out of range pressed accept: %d accepts, %d presses", k.accepts, k.presses);
  }
  {
    // (b) The column axis is off (mixin+48 = 0): the game never moves it, so a cell in another column is not reachable: nothing
    // pressed, at once; a cell in the cursor's column still walks the row and accepts.
    mr::Rule g[1] = {T[RuleIndex(T, N, "finisher_edit")]};
    g[0].col = mr::kMixinCol, g[0].cells.first = 0, g[0].cells.col_step = 1;
    const uint32_t obj = 0x40600000u + 28;
    PlantPage(g[0], obj, 10, 8, 0, 0, 0);
    put(obj + 48, 0);
    UnitEnv e;
    mr::State s;
    s.table = g, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 100.f + 100 + 5, 10.f + 72 + 5), "(b) click taken");
    const Walk k = RunFills(s, e, obj, 40);
    CHECK(k.presses == 0 && k.accepts == 0 && k.fills == 1, "(b) an axis that is off: %d presses, %d accepts, %d fills", k.presses,
          k.accepts, k.fills);
    CHECK(mr::Click(s, e, 100.f + 5, 10.f + 72 + 5), "(b) click in the cursor's column");
    const Walk m = RunFills(s, e, obj, 40);
    CHECK(m.presses == 3 && m.accepts == 1, "(b) same column: %d presses, %d accepts", m.presses, m.accepts);
  }
  {
    // (c) A click whose page stopped filling before it was walked (its press expired) does not hold every later hover off.
    mr::Rule ms[1] = {MS};
    const uint32_t obj = 0x40700000u + 28;
    PlantPage(ms[0], obj, 14, 0, 1, 4, 0);
    UnitEnv e;
    mr::State s;
    s.table = ms, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 105, 10.f + 24 * 7 + 5), "(c) click taken");
    CHECK(!mr::Hover(s, e, 105, 10.f + 24 * 2 + 5), "(c) a fresh click wins over a hover");
    e.frame += 200;
    mr::NoteFill(s, e, obj);  // the page has the input again, the click's press long expired
    CHECK(mr::Hover(s, e, 105, 10.f + 24 * 2 + 5) && !mr::Unpack(s.want.load()).click && mr::Unpack(s.want.load()).row == 2,
          "(c) a stale click held the hover off");
  }
  {
    // (d) The player presses the pad while the mouse walks: the controller wins (nothing pressed, the ask dropped).
    mr::Rule ms[1] = {MS};
    const uint32_t obj = 0x40800000u + 28;
    PlantPage(ms[0], obj, 14, 0, 0, 4, 0);
    UnitEnv e;
    mr::State s;
    s.table = ms, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Hover(s, e, 105, 10.f + 24 * 9 + 5), "(d) hover taken");
    put(obj + 56, mr::kUp);  // the game's own fill put the player's UP in the press word
    const mr::StepResult st = mr::Step(s, e, obj);
    CHECK(st.bits == 0 && st.done && !mr::Unpack(s.want.load()).valid, "(d) the mouse pressed %x over the player's press", st.bits);
  }
  {
    // (e) Another page of the same kind takes the input: what was armed for the first one is dropped.
    mr::Rule ms[1] = {MS};
    const uint32_t a = 0x40900000u + 28, b = 0x40A00000u + 28;
    PlantPage(ms[0], a, 14, 0, 0, 0, 0), PlantPage(ms[0], b, 14, 0, 0, 0, 0);
    UnitEnv e;
    mr::State s;
    s.table = ms, s.table_count = 1;
    mr::NoteFill(s, e, a);
    s.tabs = mr::kRb;
    s.want = mr::Pack(mr::Want{true, true, -1, 5}, 9);
    mr::NoteFill(s, e, b);
    CHECK(s.tabs.load() == 0 && !mr::Unpack(s.want.load()).valid, "(e) the old page's ask moved to the new page");
  }
  {
    // (f) A pointer sweeping back and forth re-aims many times: each new aim gets its own press budget, so the last one arrives.
    mr::Rule ms[1] = {MS};
    const uint32_t obj = 0x40B00000u + 28;
    PlantPage(ms[0], obj, 14, 0, 0, 0, 0);
    UnitEnv e;
    mr::State s;
    s.table = ms, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    int dropped = 0;
    for (int i = 0; i < 8; ++i) {
      mr::Hover(s, e, 105, 10.f + 24 * 13 + 5), RunFills(s, e, obj, 2);
      dropped += !mr::Unpack(s.want.load()).valid;  // not at row 13 yet: the aim must still stand
      mr::Hover(s, e, 105, 10.f + 5), RunFills(s, e, obj, 1);
    }
    mr::Hover(s, e, 105, 10.f + 24 * 13 + 5);
    RunFills(s, e, obj, 30);
    CHECK(dropped == 0 && rd(obj + mr::kMRow) == 13, "(f) %d aims dropped before they arrived; row %u", dropped, rd(obj + mr::kMRow));
  }
  {
    // (g) The UI thread re-aims between the step's load and its exchange: the old click's accept is not pressed, the new aim walks.
    mr::Rule ms[1] = {MS};
    const uint32_t obj = 0x40C00000u + 28;
    PlantPage(ms[0], obj, 14, 0, 0, 3, 0);
    UnitEnv e;
    mr::State s;
    s.table = ms, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 105, 10.f + 24 * 3 + 5), "(g) click taken");
    g_race_state = &s, g_race_at = obj + mr::kMRow, g_race_want = mr::Pack(mr::Want{true, false, -1, 8}, 77);
    const mr::StepResult st = mr::Step(s, e, obj);
    g_race_state = nullptr;
    CHECK(st.bits == 0 && !st.done, "(g) a superseded click: bits %x, done %d", st.bits, st.done);
    const Walk k = RunFills(s, e, obj, 20);
    CHECK(rd(obj + mr::kMRow) == 8 && k.accepts == 0, "(g) the new aim: row %u, %d accepts", rd(obj + mr::kMRow), k.accepts);
  }
  {
    // (h) What the OS mouse armed before a script started is dropped while it runs; what the script's own events arm walks.
    mr::Rule ms[1] = {MS};
    const uint32_t obj = 0x40D00000u + 28;
    PlantPage(ms[0], obj, 14, 0, 0, 2, 0);
    UnitEnv e;
    mr::State s;
    s.table = ms, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Hover(s, e, 105, 10.f + 24 * 6 + 5), "(h) OS hover taken");
    e.busy = true;
    const Walk k = RunFills(s, e, obj, 10);
    CHECK(k.presses == 0 && !mr::Unpack(s.want.load()).valid, "(h) an OS leftover walked during a script: %d presses", k.presses);
    e.scripted = true;
    CHECK(mr::Hover(s, e, 105, 10.f + 24 * 6 + 5), "(h) scripted hover taken");
    const Walk m = RunFills(s, e, obj, 10);
    CHECK(m.presses == 4 && rd(obj + mr::kMRow) == 6, "(h) the script's hover: %d presses, row %u", m.presses, rd(obj + mr::kMRow));
  }

  {
    // (i) S111 FIXSTORY: the game's message box as a list (kinds 4 / 5): the box object (vtable 0x82047548) with its mixin at +28, the
    // rows = its row count, wrap on, no columns (sub_8291FEF8). A hover on row 1 (TUTORIAL) is one DOWN; a click on row 0 (SKIP
    // TUTORIAL) walks back and presses A once. A box whose kind leaves the rows 0 (YES / NO, text) has no cell: nothing is aimed.
    mr::Rule mb[1] = {T[RuleIndex(T, N, "message_box_list")]};
    if (g_plant == "box_column") mb[0].col = mr::kMixinCol, mb[0].row = mr::kNoAxis;
    const uint32_t obj = 0x40E00000u + 28;
    PlantPage(mb[0], obj, 2, 0, 1, 0, 0);
    put(obj - 28, 0x82047548);
    UnitEnv e;
    mr::State s;
    s.table = mb, s.table_count = 1;
    CHECK(mr::NoteFill(s, e, obj) == 0, "(i) the box's mixin is not found by the box's vtable at mixin - 28");
    CHECK(mr::Hover(s, e, 105, 10.f + 24 * 1 + 5) && mr::Unpack(s.want.load()).row == 1, "(i) a hover on row 1 (TUTORIAL) is not aimed");
    const Walk h = RunFills(s, e, obj, 10);
    CHECK(rd(obj + mr::kMRow) == 1 && h.presses == 1 && h.accepts == 0, "(i) hover: row %u, %d presses, %d accepts", rd(obj + mr::kMRow),
          h.presses, h.accepts);
    CHECK(mr::Click(s, e, 105, 10.f + 5), "(i) a click on row 0 (SKIP TUTORIAL) is not taken");
    const Walk c = RunFills(s, e, obj, 10);
    CHECK(rd(obj + mr::kMRow) == 0 && c.presses == 1 && c.accepts == 1, "(i) click: row %u, %d presses, %d accepts", rd(obj + mr::kMRow),
          c.presses, c.accepts);
    put(obj + mr::kMRows, 0);  // a YES / NO or text box: sub_8291FEF8 leaves the rows 0
    CHECK(mr::Hover(s, e, 105, 10.f + 5) && !mr::Unpack(s.want.load()).valid, "(i) a box with no rows aimed a cell");
    CHECK(!mr::Click(s, e, 105, 10.f + 5), "(i) a box with no rows took a click");
  }

  if (g_fail) {
    std::printf("mouse_mixin_page_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_mixin_page_unit: all passed\n");
  return 0;
}
