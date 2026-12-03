// wwe2k14 - S114 STORYMISS unit: the three Create-a-Story pages the ROUTECHECK runs 005 / 010 found dead (docs\research\s114\STORYMISS.md),
// run through the core's own hit test (mouse_mixin_page_rules.h CellAt / DrawnCellBox / Aim / Next) on planted guest words and
// planted drawn boxes. Host only: no game, no SDK.
//   pwsh -NoProfile -File tools\input_scripts\build_mouse_story_miss_unit.ps1 ; .\out\tools\mouse_story_miss_unit.exe
//   --plant pair_labels: the moment-type tiles' cells back on the labels only (the old rule's children 6 / 5): must FAIL.
//   --plant list_top: the moment list's scroll top read one word off (O+64508, the cursor in the window): must FAIL.
//   --plant grid_rows_only: the calendar's column word ignored (the old row-only rule): must FAIL.
//   --plant grid_drawn_only: the calendar without its placed boxes (Cells::placed_record): must FAIL (S114 STORYMISS review: the
//     draw sub_82A82070 hides every child of the week groups and the highlight sub_82A7FE40 shows child c for the cursor's cell
//     alone, so the other shows are never drawn).
//   --plant pick_main: the month carousel's row back in the main State (Rule::side off): must FAIL (S114 CALENDAR2: its mixin
//     fills in the same tick as the planner's, after it, and took the State: no cell on the grid).
// The pages:
//   - moment type (12271 pair 0x8205C648, sub_82A7B0B0): column c = the tile picture, child 1 + c of the record of child 16 of
//     element 1980's record, joined with its label (child 5 + c); column 0 = the left tile (SCENE).
//   - moment list (12271 holder 0x8205C7B8, sub_82A7CCC8 -> sub_82A79700): on-screen row w = entry top + w of the table O+440
//     (stride 32, type word 1..4), top = the scroller word O+64512; its label = child [O+67964] (type 1) / [O+67968] of the record of
//     child [entry+8] of the record R = child 4 of child 22 of child 0 of record [O+288].
//   - calendar (12282 planner 0x8205CAF8, sub_82A7FE40 / sub_82A80FB8): cell (c, w) = child T[c][0] = c of group 62 + w; c < 3, and
//     c = 3 (the PPV) on week 3 only; the walk moves the week first (the post-move clamps column 3 to 2 off week 3).
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;

static int g_fail = 0;
static const char* g_plant = "";
#define CHECK(c, ...)                    \
  do {                                   \
    if (!(c)) {                          \
      std::printf("FAIL: " __VA_ARGS__); \
      std::printf("\n");                 \
      ++g_fail;                          \
    }                                    \
  } while (0)

// The test Env: guest words, and the boxes the recorder would hold (by element INDEX of the layout).
struct Env {
  std::map<uint32_t, uint32_t> w;
  std::map<int32_t, mr::Box> drawn;
  // The SDK Env's fallback (src\mouse_mixin_page.h IndexBox): an element not drawn takes mouse_layout::PlacedBox's box under the
  // record [page + Cells::placed_record], here `placed` under record `placed_key`.
  std::map<int32_t, mr::Box> placed;
  int32_t placed_key = -1;
  uint32_t Rd(uint32_t a) const {
    auto i = w.find(a);
    return i == w.end() ? 0 : i->second;
  }
  uint64_t Frame() const { return 100; }
  bool Scripted() const { return false; }
  bool ScriptBusy() const { return false; }
  mr::Box IndexBox(const mr::Rule& r, uint32_t page, int32_t index, int nth = 0) const {
    if (!r.cells.settled || index < 0 || nth != 0) return {};
    auto i = drawn.find(index);
    if (i != drawn.end()) return i->second;
    if (!r.cells.placed_record || int32_t(Rd(page + r.cells.placed_record)) != placed_key) return {};
    auto p = placed.find(index);
    return p == placed.end() ? mr::Box{} : p->second;
  }
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element, int nth = 0) {
    if (!r.cells.settled || element < 0) return {};
    const uint32_t X = mr::LayoutOf(*this, r, page);
    const int32_t i = X ? mr::LayoutIndex(*this, X, element, r.cells.remap) : -1;
    return i < 0 ? mr::Box{} : IndexBox(r, page, i, nth);
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) { return mr::DrawnCellBox(*this, r, page, col, row); }
  mr::Box TabBox(const mr::Rule&, uint32_t, uint32_t, bool) const { return {}; }
};

static const mr::Rule* Row(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return &mr::kRules[i];
  return nullptr;
}
static mr::Box B(float x0, float y0, float x1, float y1) { return mr::Box{x0, y0, x1, y1, true}; }

// A planted story layout X of page O (the groups unit's shape): records (124 B), elements (192 B), groups (16 B).
struct Lay {
  Env& e;
  uint32_t O, X = 0x41000000u, recs = 0x42000000u, elems = 0x43000000u, groups = 0x44000000u;
  Lay(Env& env, uint32_t page) : e(env), O(page) {
    e.w[O + 280] = X;
    e.w[X + 4] = recs, e.w[X + 8] = elems, e.w[X + 12] = groups, e.w[X + 20] = 300, e.w[X + 24] = 4000, e.w[X + 28] = 80;
  }
  uint32_t el(uint32_t i) const { return elems + 192u * i; }
  uint32_t rec(uint32_t k) const { return recs + 124u * k; }
  void node(uint32_t k, uint32_t first_el, uint32_t count) { e.w[rec(k) + 100] = el(first_el), e.w[rec(k) + 76] = count; }
};

static void PadTable(Env& e) {  // pad slot 0's direction masks (up, right, down, left), as the game's table holds them
  e.w[mr::kPadTable + 0] = mr::kUp, e.w[mr::kPadTable + 4] = mr::kRight, e.w[mr::kPadTable + 8] = mr::kDown,
  e.w[mr::kPadTable + 12] = mr::kLeft;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  const bool plant_pair = std::strcmp(g_plant, "pair_labels") == 0;
  const bool plant_top = std::strcmp(g_plant, "list_top") == 0;
  const bool plant_grid = std::strcmp(g_plant, "grid_rows_only") == 0;
  const bool plant_drawn = std::strcmp(g_plant, "grid_drawn_only") == 0;
  const bool plant_pick = std::strcmp(g_plant, "pick_main") == 0;

  const mr::Rule* pair = Row("story_scene_pair");
  const mr::Rule* list = Row("story_c_moment_list");
  const mr::Rule* grid = Row("story_f_planner_grid");
  CHECK(pair, "row story_scene_pair is missing");
  CHECK(list, "row story_c_moment_list is missing");
  CHECK(grid, "row story_f_planner_grid is missing");
  if (list)
    CHECK(list->page_vt == 0x8205C7B8 && list->page_off == 28 && list->row.cur == mr::kMRow && list->col.cur == 0 &&
            list->cells.layout_off == 280 && list->cells.settled && list->cells.group < 0 && list->adapter,
        "moment list row: holder 0x8205C7B8, mixin at +28, the mixin row, an element adapter");
  int seen = 0;
  for (int i = 0; i < mr::kRuleCount; ++i) seen += mr::kRules[i].page_vt == 0x8205C7B8;
  CHECK(seen == 1, "0x8205C7B8 has %d rows (want 1)", seen);

  // ---- 1. Moment type (the pair): the run's points (624, 450) / (976, 450) are on the tile pictures; the labels sit below them.
  if (pair) {
    Env e;
    const uint32_t O = 0x40000000u, M = O + 28;
    Lay L(e, O);
    e.w[O] = 0x8205C648;
    e.w[L.el(1980) + 140] = L.rec(11), L.node(11, 200, 40);
    e.w[L.el(216) + 140] = L.rec(45), L.node(45, 1300, 7);  // child 16 -> record 45: children 1300..1306
    e.w[M + 36] = 0, e.w[M + 40] = 2;                        // column 0 (SCENE), 2 columns
    // the drawn boxes (q layout 9 --el 1980: pictures 472..776 / 826..1130 x 414..574, labels at y 584)
    e.drawn[1301] = B(472, 414, 776, 574), e.drawn[1302] = B(826, 414, 1130, 574);
    e.drawn[1305] = B(560, 576, 688, 592), e.drawn[1306] = B(914, 576, 1042, 592);
    mr::Rule r = *pair;
    if (plant_pair) r.cells.first = 6, r.cells.col_step = -1, r.adapter = nullptr, r.cells.group = -1;
    const mr::Cell scene = mr::CellAt(e, r, M, 624, 450), match = mr::CellAt(e, r, M, 976, 450);
    CHECK(scene.ok && scene.col == 0, "moment type: (624, 450) = column 0 (SCENE), got ok %d col %d", scene.ok, scene.col);
    CHECK(match.ok && match.col == 1, "moment type: (976, 450) = column 1 (MATCH), got ok %d col %d", match.ok, match.col);
    const mr::Cell label = mr::CellAt(e, r, M, 980, 584);
    CHECK(label.ok && label.col == 1, "moment type: the MATCH label (980, 584) = column 1 too");
    CHECK(!mr::CellAt(e, r, M, 800, 450).ok, "moment type: the gap between the tiles is no cell");
  }

  // ---- 2. Moment list (the holder): rows on screen = entries top .. top + window - 1; row w = entry top + w.
  if (list) {
    Env e;
    const uint32_t O = 0x50000000u, M = O + 28;
    Lay L(e, O);
    e.w[O] = 0x8205C7B8;
    e.w[O + 288] = 20, L.node(20, 400, 3);                      // record [O+288] = 20: child 0 = element 400
    e.w[L.el(400) + 140] = L.rec(21), L.node(21, 500, 30);      // child 0 -> record 21: child 22 = element 522
    e.w[L.el(522) + 140] = L.rec(22), L.node(22, 600, 10);      // child 22 -> record 22: child 4 = element 604
    e.w[L.el(604) + 140] = L.rec(23), L.node(23, 700, 40);      // child 4 -> R = record 23: the entries' elements 700 + c
    e.w[O + 67956] = 0, e.w[O + 67960] = 1, e.w[O + 67964] = 2, e.w[O + 67968] = 3;  // the ctor's part numbers
    // entries (stride 32 at O+440): an unused slot, then 5 used ones (type, child at +8); entry k's element 700 + 2k
    const uint32_t T = O + 440;
    e.w[T] = 0;
    const uint32_t types[5] = {1, 1, 2, 1, 4};
    for (uint32_t k = 0; k < 5; ++k) {
      e.w[T + 32 * (k + 1)] = types[k], e.w[T + 32 * (k + 1) + 8] = 2 * k;
      e.w[L.el(700 + 2 * k) + 140] = L.rec(30 + k), L.node(30 + k, 1000 + 10 * k, 4);  // parts 1000 + 10k + 0..3
    }
    e.w[M + 20] = 3, e.w[M + 24] = 5, e.w[M + 32] = 1;          // the mixin: row 3 of 5, row-on
    e.w[O + 64508] = 1, e.w[O + 64512] = 2, e.w[O + 64516] = 2;  // the scroller: cursor 1 in a window of 2 from top 2
    if (plant_top) e.w[O + 64508] = 2, e.w[O + 64512] = 1;
    // drawn: entry 2 (type 2) label = part 3 = element 1023; entry 3 (type 1) label = part 2 = element 1032
    e.drawn[1023] = B(150, 170, 220, 185), e.drawn[1032] = B(150, 194, 220, 209);
    e.drawn[1002] = B(150, 122, 220, 137);  // entry 0, scrolled out above the window: drawn, not a row
    const mr::Cell top = mr::CellAt(e, *list, M, 160, 178), next = mr::CellAt(e, *list, M, 160, 200);
    CHECK(top.ok && top.row == 0 && next.ok && next.row == 1, "moment list: the two rows in the window (ok %d row %d, ok %d row %d)",
          top.ok, top.row, next.ok, next.row);
    CHECK(!mr::CellAt(e, *list, M, 160, 128).ok, "moment list: a row scrolled out of the window is no cell");
    const mr::Cell aim = mr::Aim(e, *list, M, top);
    CHECK(aim.ok && aim.row == 2, "moment list: on-screen row 0 = entry 2 (the mixin row value), got %d", aim.row);
    PadTable(e);
    bool arrived = false;
    const uint32_t bits = mr::Next(e, *list, M, mr::Want{true, true, -1, aim.row}, arrived);
    CHECK(bits == mr::kUp && !arrived, "moment list: row 3 -> entry 2 = one UP");
    // the empty list: only ADD (type 4)
    for (uint32_t k = 0; k < 5; ++k) e.w[T + 32 * (k + 1)] = 0;
    e.w[T + 32] = 4, e.w[T + 40] = 0, e.w[M + 20] = 0, e.w[M + 24] = 1, e.w[O + 64508] = 0, e.w[O + 64512] = 0, e.w[O + 64516] = 17;
    e.drawn.clear(), e.drawn[1003] = B(150, 160, 200, 180);
    const mr::Cell add = mr::CellAt(e, *list, M, 170, 170);
    CHECK(add.ok && add.row == 0, "moment list: ADD alone = row 0");
  }

  // ---- 3. Calendar (the planner): week rows 0..3, show columns 0..2 (+ 3 = the PPV on week 3), cell = child c of group 62 + week.
  if (grid) {
    Env e;
    const uint32_t O = 0x60000000u, M = O + 28;
    Lay L(e, O);
    e.w[O] = 0x8205CAF8;
    e.w[0x83628AC0] = 0, e.w[0x83628AC0 + 28] = 1, e.w[0x83628AC0 + 56] = 2, e.w[0x83628AC0 + 84] = 3;
    e.w[O + 288] = 259, e.placed_key = 259;  // the page record (sub_82A7FD28 +7C): the layout places the week groups under it
    for (uint32_t wk = 0; wk < 4; ++wk) {
      e.w[L.groups + 16 * (62 + wk)] = 4, e.w[L.groups + 16 * (62 + wk) + 4] = L.el(2000 + 10 * wk);
      const float y0 = 181 + 96.0f * float(wk);
      e.placed[int32_t(2000 + 10 * wk)] = B(168, y0, 296, y0 + 86);      // MON
      e.placed[int32_t(2000 + 10 * wk + 1)] = B(576, y0, 704, y0 + 86);  // THU
      e.placed[int32_t(2000 + 10 * wk + 2)] = B(712, y0, 840, y0 + 86);  // FRI
      e.placed[int32_t(2000 + 10 * wk + 3)] = B(984, y0, 1112, y0 + 86); // SUN
    }
    // The game draws child c (calender_02) for the cursor's cell only (sub_82A82070 hides every child of group 62 + week,
    // sub_82A7FE40 shows T[c][0] for [O+48] / [O+64]): the cursor is on week 0, MON.
    e.drawn[2000] = e.placed[2000];
    e.w[M + 20] = 0, e.w[M + 24] = 4, e.w[M + 28] = 1, e.w[M + 32] = 1;  // week 0 of 4, wrap, row-on
    e.w[M + 36] = 0, e.w[M + 40] = 5, e.w[M + 48] = 0;                  // column 0, the generic move's column off (sub_82A7FF70)
    e.w[O + 64] = 0;
    mr::Rule r = *grid;
    if (plant_grid) r.col = mr::kNoAxis;
    if (plant_drawn) r.cells.placed_record = 0;
    const mr::Cell mon = mr::CellAt(e, r, M, 230, 200);
    CHECK(mon.ok && mon.col == 0 && mon.row == 0, "calendar: the cursor's own cell (MON week 1, drawn) = col 0 row 0");
    const mr::Cell thu = mr::CellAt(e, r, M, 640, 200);
    CHECK(thu.ok && thu.col == 1 && thu.row == 0, "calendar: (640, 200) = THU week 1 (col 1 row 0), got ok %d %d,%d", thu.ok, thu.col,
          thu.row);
    const mr::Cell ppv = mr::CellAt(e, r, M, 1040, 520);
    CHECK(ppv.ok && ppv.col == 3 && ppv.row == 3, "calendar: the week-4 PPV = col 3 row 3");
    CHECK(!mr::CellAt(e, r, M, 1040, 200).ok, "calendar: SUN of week 1 (no PPV) is no cell");
    PadTable(e);
    bool arrived = false;
    uint32_t bits = mr::Next(e, r, M, mr::Want{true, true, 3, 3}, arrived);
    CHECK(bits == mr::kUp && !arrived, "calendar: to the PPV from (0, 0): the week first (UP: the short way round), got 0x%X", bits);
    e.w[M + 20] = 3;
    bits = mr::Next(e, r, M, mr::Want{true, true, 3, 3}, arrived);
    CHECK(bits == mr::kRight && !arrived, "calendar: then RIGHT along week 4 (column count 4 there)");
    e.w[M + 20] = 1, e.w[M + 36] = 2;
    bits = mr::Next(e, r, M, mr::Want{true, true, 3, 1}, arrived);
    CHECK(arrived && bits == 0, "calendar: column 3 off week 4 is unreachable (nothing pressed)");
  }

  // ---- 4. Calendar with its month strip (S114 CALENDAR2): the planner ctor sub_82A812B0 builds the month carousel inline at P+496
  // (sub_82A806C8, its mixin at P+524), and sub_82A80B28 turns both mixins on together (+17C / +190 in state 1; +94 then +EC in
  // states 0 / 3), so the two fill in the same tick. The carousel is a SIDE row (Rule::side): the main State keeps the planner and a
  // hover on the grid aims its cell. ROUTECHECK pass 3: no hover line on the grid; the carousel's fill came last and took the State.
  if (grid) {
    const mr::Rule* pick = Row("story_f_show_pick");
    CHECK(pick, "row story_f_show_pick is missing");
    static mr::Rule table[mr::kRuleCount];
    for (int i = 0; i < mr::kRuleCount; ++i) {
      table[i] = mr::kRules[i];
      if (plant_pick && std::strcmp(table[i].name, "story_f_show_pick") == 0) table[i].side = false;
    }
    Env e;
    const uint32_t P = 0x70000000u, M = P + 28, C = P + 496, CM = C + 28;
    Lay L(e, P);
    e.w[P] = 0x8205CAF8, e.w[C] = 0x8205C990;
    e.w[0x83628AC0] = 0, e.w[0x83628AC0 + 28] = 1, e.w[0x83628AC0 + 56] = 2, e.w[0x83628AC0 + 84] = 3;
    e.w[P + 288] = 259, e.placed_key = 259;
    for (uint32_t wk = 0; wk < 4; ++wk) {
      e.w[L.groups + 16 * (62 + wk)] = 4, e.w[L.groups + 16 * (62 + wk) + 4] = L.el(2000 + 10 * wk);
      const float y0 = 181 + 96.0f * float(wk);
      e.placed[int32_t(2000 + 10 * wk)] = B(168, y0, 296, y0 + 86);
      e.placed[int32_t(2000 + 10 * wk + 1)] = B(576, y0, 704, y0 + 86);
      e.placed[int32_t(2000 + 10 * wk + 2)] = B(712, y0, 840, y0 + 86);
      e.placed[int32_t(2000 + 10 * wk + 3)] = B(984, y0, 1112, y0 + 86);
    }
    e.drawn[2000] = e.placed[2000];
    e.w[M + 20] = 0, e.w[M + 24] = 4, e.w[M + 28] = 1, e.w[M + 32] = 1, e.w[M + 36] = 0, e.w[M + 40] = 5;
    e.w[C + 428] = 3, e.w[CM + 36] = 57, e.w[CM + 40] = 120;  // the carousel's labels written, month 57 of 120
    mr::State s, s2;
    s.table = table, s.table_count = mr::kRuleCount;
    s2.table = table, s2.table_count = mr::kRuleCount, s2.side = true;
    // One tick: the planner's fill, then the carousel's (the run's order: d002 hovered story_f_show_pick on this screen), each fill
    // noted in both States as the SDK's OnFill does (mouse_mixin_page.h).
    const auto tick = [&] {
      mr::NoteFill(s, e, M), mr::NoteFill(s2, e, M);
      mr::NoteFill(s, e, CM), mr::NoteFill(s2, e, CM);
    };
    tick();
    const int ri = s.rule.load(), si = s2.rule.load();
    CHECK(ri >= 0 && std::strcmp(table[ri].name, "story_f_planner_grid") == 0 && s.obj.load() == M,
          "calendar + strip: the main State holds the planner, got %s", ri >= 0 ? table[ri].name : "none");
    CHECK(si >= 0 && std::strcmp(table[si].name, "story_f_show_pick") == 0 && s2.obj.load() == CM,
          "calendar + strip: the side State holds the month carousel, got %s", si >= 0 ? table[si].name : "none");
    CHECK(mr::Hover(s, e, 590, 300), "calendar + strip: the hover is the page's");
    mr::Want w = mr::Unpack(s.want.load());
    CHECK(w.valid && !w.click && w.col == 1 && w.row == 1, "calendar + strip: (590, 300) = THU week 2 (col 1 row 1), got valid %d %d,%d",
          w.valid, w.col, w.row);
    tick();
    CHECK(mr::Unpack(s.want.load()).valid, "calendar + strip: the aim survives the next tick's fills");
    CHECK(!mr::Click(s2, e, 830, 300), "calendar + strip: a click on the grid is not the carousel's");
    CHECK(mr::Click(s, e, 830, 300), "calendar + strip: a click on the grid is the planner's");
    w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.click && w.col == 2 && w.row == 1, "calendar + strip: (830, 300) = FRI week 2 (col 2 row 1), got %d %d,%d", w.valid,
          w.col, w.row);
  }

  std::printf(g_fail ? "mouse_story_miss_unit: %d FAILED\n" : "mouse_story_miss_unit: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
