// wwe2k14 - S114 STORYEDIT2 unit: the story_f rows of kRules (src\mouse_rules\story_f.inc) and their adapters (story_f.h) on planted
// guest words. docs\research\s114\STORYEDIT2.md. Host only: no game, no SDK.
//   pwsh -NoProfile -File tools\input_scripts\build_mouse_story_f_unit.ps1 ; .\out\tools\mouse_story_f_unit.exe
//   --plant grid_column: the planner grid's week word planted one word off (mixin + 24, not + 20): must FAIL (S114 STORYMISS: the
//   column count is 4 on week 4 only).
//   --plant scene_wrap: the scene grid's column walked the short way over the wrap (kMixinCol): must FAIL (S114 STORYSCENE: the
//   board's edge columns 0 / 7 turn the calendar, so the walk goes directly).
//   --plant scene_drawn_only: the scene grid without its placed boxes: must FAIL (the draw shows the cursor's cell only).
//   --plant link_same_column: the link pop-up's cells taken in the cursor's own column (not the next one): must FAIL (S114
//   STORYSCENE: the grid draws each link to row [[S+404] + 8 j] of the column after the cursor's).
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace sf = wwe2k14::mouse_rules_story_f;

static int g_fail = 0;
#define CHECK(c, ...)                    \
  do {                                   \
    if (!(c)) {                          \
      std::printf("FAIL: " __VA_ARGS__); \
      std::printf("\n");                 \
      ++g_fail;                          \
    }                                    \
  } while (0)

static std::map<uint32_t, uint32_t> g_mem;
static uint32_t ReadMem(const void*, uint32_t a) {
  const auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static mr::Reader Rd() { return mr::Reader{nullptr, &ReadMem}; }

static const mr::Rule* Row(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return &mr::kRules[i];
  return nullptr;
}
static int RowsFor(uint32_t vt) {
  int n = 0;
  for (int i = 0; i < mr::kRuleCount; ++i) n += mr::kRules[i].page_vt == vt;
  return n;
}

// S114 STORYSCENE: a test Env for the core's own hit test and walk (CellAt / Next) on planted words and boxes (the STORYMISS unit's
// shape): `drawn` = the boxes the recorder would hold (by element INDEX), `placed` = mouse_layout::PlacedBox's under record
// `placed_key` (the SDK Env's IndexBox fallback: mr::PlacedKey = the page word Cells::placed_record, else Cells::placed_key).
struct SceneEnv {
  std::map<uint32_t, uint32_t> w;
  std::map<int32_t, mr::Box> drawn, placed;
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
    const int32_t key = mr::PlacedKey(*this, r, page);
    if (key < 0 || key != placed_key) return {};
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
static mr::Box B(float x0, float y0, float x1, float y1) { return mr::Box{x0, y0, x1, y1, true}; }
// --plant link_same_column: the link pop-up's group taken in the grid cursor's own column (the next one is right).
static int PlantLinkSameColumn(mr::Reader rd, const mr::Rule&, uint32_t page, int, int) {
  namespace sg = wwe2k14::mouse_rules_story_groups;
  int c = -1;
  const uint32_t o = sf::LinkGrid(rd, page, c);
  if (!o) return -1;
  const uint32_t X = sg::Layout(rd, o), e = sg::ElemPtr(rd, X, sf::kSceneColumnGroup + c);
  return e ? sg::NodeKey(rd, X, rd(e + sg::kElemRecord)) : -1;
}

int main(int argc, char** argv) {
  const char* plant = "";
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) plant = argv[i + 1];

  const mr::Rule* pick = Row("story_f_show_pick");
  const mr::Rule* grid = Row("story_f_planner_grid");
  const mr::Rule* sp = Row("story_f_scene_paged");
  const mr::Rule* mp = Row("story_f_menu_paged");
  const mr::Rule* fa = Row("story_f_flow_list_a");
  const mr::Rule* fb = Row("story_f_flow_list_b");
  const mr::Rule* fc = Row("story_f_flow_list_c");
  const mr::Rule* fd = Row("story_f_flow_list_d");
  CHECK(pick && grid && sp && mp && fa && fb && fc && fd, "a story_f row is missing");
  if (g_fail) return 1;

  // The rows: object vtable, the mixin at +28, the axis, the element rule, the adapter; one row per page vtable.
  CHECK(pick->page_vt == 0x8205C990 && pick->page_off == 28 && pick->row.cur == 0 && pick->col.cur == mr::kMCol &&
            pick->cells.layout_off == 280 && pick->cells.first == 30 && pick->cells.row_step == 0 && pick->cells.settled &&
            pick->cells.left_element == 29 && pick->cells.right_element == 31 && pick->adapter == &sf::kShowPick,
        "12282 show carousel: the current label 30, arrows 29 / 31, the carousel adapter");
  CHECK(grid->page_vt == 0x8205CAF8 && grid->page_off == 28 && grid->row.cur == mr::kMRow && grid->col.cur == mr::kMCol &&
            grid->col.count_off == 0 && grid->col.on_off == 0 && grid->cells.row_first && grid->cells.layout_off == 280 &&
            grid->cells.group == 62 && grid->cells.group_row_step == 1 && grid->cells.group_kind == mr::kGroupTable &&
            grid->cells.first >= 0 && grid->cells.settled && grid->adapter == &sf::kPlannerGrid,
        "12282 planner grid: weeks = group 62 + k, shows = the column O+64, the table child, the week walks first");
  namespace sc = wwe2k14::mouse_rules_story_c;
  CHECK(sp->page_vt == 0x8205A298 && mp->page_vt == 0x8205A6D0 && sp->adapter == &sc::kPaged && mp->adapter == &sc::kPaged &&
            sp->cells.first == 285 && mp->cells.first == 285 && sp->row.cur == mr::kMRow && mp->row.cur == mr::kMRow,
        "12248 / 12254: the 12313 paged list's cells (285 + j, kPaged)");
  const mr::Rule* flows[] = {fa, fb, fc, fd};
  const uint32_t flow_vt[] = {0x82059748, 0x820598B0, 0x82059A20, 0x82059B90};
  for (int i = 0; i < 4; ++i)
    CHECK(flows[i]->page_vt == flow_vt[i] && flows[i]->page_off == 28 && flows[i]->row.cur == mr::kMRow && flows[i]->col.cur == 0 &&
              flows[i]->cells.layout_off == 432 && flows[i]->cells.first == 57 && flows[i]->cells.row_step == 1 &&
              flows[i]->cells.settled && flows[i]->adapter == &sf::kFlowList,
          "12234 flow list %d: rows 57 + k of [O+432]", i);
  const uint32_t all_vt[] = {0x8205C990, 0x8205CAF8, 0x8205A298, 0x8205A6D0, 0x82059748, 0x820598B0, 0x82059A20, 0x82059B90};
  for (uint32_t vt : all_vt) CHECK(RowsFor(vt) == 1, "page vtable 0x%08X has %d rows (want 1)", vt, RowsFor(vt));

  const uint32_t O = 0x40000000, M = O + 28;

  // Show carousel: one cell (the current label) while the refresh writes label 1 ([O+428] >= 2); its target is the cursor itself
  // (a click = A, no walk; a hover moves nothing).
  g_mem[O + 428] = 3, g_mem[M + 36] = 57, g_mem[M + 40] = 120;
  CHECK(sf::PickShown(Rd(), *pick, M, true) == 1 && sf::PickShown(Rd(), *pick, M, false) == 0, "carousel: one cell");
  CHECK(sf::PickTarget(Rd(), *pick, M, 0, 0, true) == 57, "the cell = the current entry 57");
  g_mem[M + 36] = 119;
  CHECK(sf::PickTarget(Rd(), *pick, M, 0, 0, true) == 119, "the cell = the current entry 119");
  g_mem[O + 428] = 1;
  CHECK(sf::PickShown(Rd(), *pick, M, true) == 0, "label 1 not written: no cell");

  // Planner grid: the image table T (0x83628AC0, 7 words per column; first words 0, 1, 2, 3); cell (c, week) = child T[c][0].
  g_mem[0x83628AC0] = 0, g_mem[0x83628AC0 + 28] = 1, g_mem[0x83628AC0 + 56] = 2, g_mem[0x83628AC0 + 84] = 3;
  g_mem[0x83628AC0 + 112] = 0xC3F00000;  // the floats after the table
  CHECK(sf::GridElement(Rd(), *grid, O, 2, 0) == 2 && sf::GridElement(Rd(), *grid, O, 1, 3) == 1, "column c: child T[c][0] = c");
  CHECK(sf::GridElement(Rd(), *grid, O, 3, 3) == 3 && sf::GridElement(Rd(), *grid, O, 3, 1) == -1, "the PPV column on week 4 only");
  CHECK(sf::GridElement(Rd(), *grid, O, 4, 3) == -1, "column 4 (past the table): no cell");
  CHECK(sf::GridElement(Rd(), *grid, 0, 0, 0) == -1, "no page: no cell");
  const bool off = std::strcmp(plant, "grid_column") == 0;
  g_mem[M + 24] = 4, g_mem[M + 20] = 0, g_mem[M + (off ? 24 : 20)] = 3;
  CHECK(sf::GridCount(Rd(), *grid, M, true) == 4, "week 4: 4 shows (the PPV)");
  g_mem[M + 20] = 1, g_mem[M + 24] = 4;
  CHECK(sf::GridCount(Rd(), *grid, M, true) == 3 && sf::GridCount(Rd(), *grid, M, false) == 4, "week 2: 3 shows, 4 weeks");
  CHECK(sf::GridShown(Rd(), *grid, M, true) == 4 && sf::GridShown(Rd(), *grid, M, false) == 4, "4 x 4 cells tested");

  // Flow lists: the rows on screen are the mixin's count, ten at most.
  g_mem[M + 24] = 7;
  CHECK(sf::FlowShown(Rd(), *fa, M, false) == 7 && sf::FlowShown(Rd(), *fa, M, true) == 0, "7 rows shown");
  g_mem[M + 24] = 14;
  CHECK(sf::FlowShown(Rd(), *fa, M, false) == 10, "ten rows at most");

  // ---- 12271 scene grid (S114 STORYSCENE): rows O+48 (9), columns O+64 (8); cell (c, r) = child 125 + r of the record of element
  // 720 + c (record 178 + c, children from element 764 + 152 c: q layout slot 9 --el 720 / --el 889); the cursor's cell drawn, the
  // rest placed under record [O+288] = 267; the edge columns 0 / 7 and a column whose day word is 0 are no cell; modes 0 / 2 only.
  if (const mr::Rule* sg = Row("story_f_scene_grid"); !sg) {
    CHECK(false, "row story_f_scene_grid is missing");
  } else {
    CHECK(sg->page_vt == 0x8205C1A0 && sg->page_off == 28 && sg->row.cur == mr::kMRow && sg->col.cur == mr::kMCol &&
              sg->col.count_off == mr::kMCols && sg->col.wrap_off == 0 && !sg->col.wrap_fixed && sg->cells.layout_off == 280 &&
              sg->cells.first == 125 && sg->cells.row_step == 1 && sg->cells.col_step == 0 && sg->cells.group == 0 &&
              sg->cells.group_kind == mr::kGroupRecord && sg->cells.placed_record == 288 && sg->gate_off == 432 &&
              sg->adapter == &sf::kSceneGrid,
          "12271 scene grid: the row's fields");
    CHECK(RowsFor(0x8205C1A0) == 1, "page vtable 0x8205C1A0 has %d rows (want 1)", RowsFor(0x8205C1A0));
    SceneEnv e;
    const uint32_t SO = 0x60000000u, SM = SO + 28, X = 0x41000000u, recs = 0x42000000u, elems = 0x43000000u;
    e.w[SO] = 0x8205C1A0, e.w[SO + 280] = X, e.w[SO + 288] = 267, e.placed_key = 267, e.w[SO + 432] = 0;
    e.w[X + 4] = recs, e.w[X + 8] = elems, e.w[X + 20] = 283, e.w[X + 24] = 3240;
    const auto idx = [](uint32_t c, uint32_t r) { return int32_t(764 + 152 * c + 125 + r); };
    for (uint32_t c = 0; c < 8; ++c) {
      e.w[elems + 192 * (720 + c) + 140] = recs + 124 * (178 + c);        // element 720 + c -> record 178 + c
      e.w[recs + 124 * (178 + c) + 100] = elems + 192 * (764 + 152 * c);  // its 152 children from element 764 + 152 c
      e.w[recs + 124 * (178 + c) + 76] = 152;
      e.w[SO + 488 + 128 * c] = c == 4 ? 0 : 1;                            // column 4: a day the pad steps over
      for (uint32_t r = 0; r < 9; ++r) {                                   // _select0(r+1) of column 0 at 402,316..466,344, 32 a row
        const float x0 = 402 + 104.0f * float(c), y0 = 316 + 32.0f * float(r);
        e.placed[idx(c, r)] = B(x0, y0, x0 + 64, y0 + 28);
      }
    }
    e.w[SM + 20] = 0, e.w[SM + 24] = 9, e.w[SM + 28] = 1, e.w[SM + 32] = 1;  // row 0 of 9, wrap, on (the ctor sub_82A772A8)
    e.w[SM + 36] = 1, e.w[SM + 40] = 8, e.w[SM + 44] = 1, e.w[SM + 48] = 1;  // column 1 of 8, wrap, on
    e.drawn[idx(1, 0)] = e.placed[idx(1, 0)];                               // the cursor's frame, drawn
    mr::Rule r = *sg;
    if (std::strcmp(plant, "scene_wrap") == 0) r.col = mr::kMixinCol;
    if (std::strcmp(plant, "scene_drawn_only") == 0) r.cells.placed_record = 0;
    const auto at = [&](uint32_t c, uint32_t w) { return mr::CellAt(e, r, SM, 434 + 104.0f * float(c), 330 + 32.0f * float(w)); };
    const mr::Cell cur = at(1, 0), mid = at(3, 5), last = at(6, 8);
    CHECK(cur.ok && cur.col == 1 && cur.row == 0, "scene grid: the cursor's own cell (drawn) = col 1 row 0");
    CHECK(mid.ok && mid.col == 3 && mid.row == 5, "scene grid: col 3 row 5 (placed), got ok %d %d,%d", mid.ok, mid.col, mid.row);
    CHECK(last.ok && last.col == 6 && last.row == 8, "scene grid: col 6 row 8 (placed)");
    CHECK(!at(0, 2).ok && !at(7, 2).ok, "scene grid: the edge columns 0 / 7 are no cell");
    CHECK(!at(4, 2).ok, "scene grid: a column whose day word is 0 is no cell");
    const auto held = [&]() {
      const int i = mr::Find(e, SM);
      return i >= 0 && &mr::kRules[i] == sg;
    };
    CHECK(held(), "scene grid: the row holds in mode 0 (the board)");
    e.w[SO + 432] = 2;
    CHECK(held(), "scene grid: the row holds in mode 2 (a scene carried)");
    e.w[SO + 432] = 4;
    CHECK(!held(), "scene grid: not in mode 4 (the link pop-up 0x8205BD60 has the input)");
    e.w[SO + 432] = 0;
    e.w[mr::kPadTable + 0] = mr::kUp, e.w[mr::kPadTable + 4] = mr::kRight, e.w[mr::kPadTable + 8] = mr::kDown,
    e.w[mr::kPadTable + 12] = mr::kLeft;  // pad slot 0's direction masks (up, right, down, left)
    bool arrived = false;
    uint32_t bits = mr::Next(e, r, SM, mr::Want{true, true, 6, 3}, arrived);
    CHECK(bits == mr::kRight && !arrived, "scene grid: column 1 -> 6 = RIGHT (directly, never LEFT over the edge), got 0x%X", bits);
    e.w[SM + 36] = 6;
    bits = mr::Next(e, r, SM, mr::Want{true, true, 6, 3}, arrived);
    CHECK(bits == mr::kDown && !arrived, "scene grid: then DOWN to row 3, got 0x%X", bits);
  }

  // ---- 12271 link pop-up (S114 STORYSCENE): page S (0x8205BD60), rows S+48 of S+52, entries {row, 0} in the buffer [S+404]; the grid
  // O is found from [S+416] = O + 12 (R + 41) + 128 C; row j's cell = the grid cell (row [[S+404] + 8 j], column C + 1), its frame
  // placed under record 267 (Cells::placed_key) in the slot-9 layout [[0x839294B4] + 40].
  if (const mr::Rule* lk = Row("story_f_scene_link"); !lk) {
    CHECK(false, "row story_f_scene_link is missing");
  } else {
    CHECK(lk->page_vt == 0x8205BD60 && lk->page_off == 28 && lk->row.cur == mr::kMRow && lk->col.cur == 0 &&
              lk->cells.layout_global == 0x839294B4 && lk->cells.layout_off == 40 && lk->cells.group == 0 &&
              lk->cells.group_kind == mr::kGroupRecord && lk->cells.placed_record == 0 && lk->cells.placed_key == 267 &&
              lk->cells.settled && !lk->click_only && lk->adapter == &sf::kLinkPopup,
          "12271 link pop-up: the row's fields");
    CHECK(RowsFor(0x8205BD60) == 1, "page vtable 0x8205BD60 has %d rows (want 1)", RowsFor(0x8205BD60));
    SceneEnv e;
    const uint32_t GO = 0x60000000u, S = 0x61000000u, SM = S + 28, X = 0x41000000u, recs = 0x42000000u, elems = 0x43000000u;
    const uint32_t mgr = 0x45000000u, buf = 0x46000000u;
    e.w[0x839294B4] = mgr, e.w[mgr + 40] = X, e.placed_key = 267;
    e.w[X + 4] = recs, e.w[X + 8] = elems, e.w[X + 20] = 283, e.w[X + 24] = 3240;
    e.w[GO] = 0x8205C1A0, e.w[GO + 280] = X, e.w[GO + 28 + 20] = 2, e.w[GO + 28 + 36] = 3, e.w[GO + 28 + 40] = 8;  // cursor row 2, col 3
    const auto idx = [](uint32_t c, uint32_t r) { return int32_t(764 + 152 * c + 125 + r); };
    for (uint32_t c = 0; c < 8; ++c) {
      e.w[elems + 192 * (720 + c) + 140] = recs + 124 * (178 + c);
      e.w[recs + 124 * (178 + c) + 100] = elems + 192 * (764 + 152 * c);
      e.w[recs + 124 * (178 + c) + 76] = 152;
      for (uint32_t r = 0; r < 9; ++r) {
        const float x0 = 402 + 104.0f * float(c), y0 = 316 + 32.0f * float(r);
        e.placed[idx(c, r)] = B(x0, y0, x0 + 64, y0 + 28);
      }
    }
    e.w[S] = 0x8205BD60, e.w[S + 416] = GO + 12 * (2 + 41) + 128 * 3;          // the ctor's r4: the grid's cursor cell
    e.w[S + 404] = buf, e.w[buf] = 1, e.w[buf + 8] = 5, e.w[buf + 16] = 8;      // links to rows 1, 5, 8
    e.w[SM + 20] = 0, e.w[SM + 24] = 3, e.w[SM + 28] = 1, e.w[SM + 32] = 1;    // row 0 of 3, wrap, on (sub_82A70BA0)
    mr::Rule r = *lk;
    static constexpr mr::Adapter kSame{.element = &sf::LinkElement, .group = &PlantLinkSameColumn};
    if (std::strcmp(plant, "link_same_column") == 0) r.adapter = &kSame;
    const auto at = [&](uint32_t c, uint32_t w) { return mr::CellAt(e, r, SM, 434 + 104.0f * float(c), 330 + 32.0f * float(w)); };
    const mr::Cell l0 = at(4, 1), l1 = at(4, 5), l2 = at(4, 8);
    CHECK(l0.ok && l0.row == 0 && l1.ok && l1.row == 1 && l2.ok && l2.row == 2,
          "link pop-up: the cells (rows 1 / 5 / 8 of column 4) = rows 0 / 1 / 2, got %d:%d %d:%d %d:%d", l0.ok, l0.row, l1.ok, l1.row,
          l2.ok, l2.row);
    CHECK(!at(4, 2).ok, "link pop-up: a row with no link is no cell");
    CHECK(!at(3, 5).ok, "link pop-up: the cursor's own column is no cell");
    e.w[mr::kPadTable + 0] = mr::kUp, e.w[mr::kPadTable + 4] = mr::kRight, e.w[mr::kPadTable + 8] = mr::kDown,
    e.w[mr::kPadTable + 12] = mr::kLeft;
    bool arrived = false;
    const uint32_t bits = mr::Next(e, r, SM, mr::Want{true, true, -1, 1}, arrived);
    CHECK(bits == mr::kDown && !arrived, "link pop-up: row 0 -> 1 = DOWN, got 0x%X", bits);
    e.w[GO + 28 + 36] = 4;  // the grid's column no longer matches the cell address: no grid found
    CHECK(!at(4, 5).ok && !at(5, 5).ok, "link pop-up: no grid at [S+416]: no cell");
  }

  std::printf(g_fail ? "mouse_story_f_unit: %d FAILED\n" : "mouse_story_f_unit: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
