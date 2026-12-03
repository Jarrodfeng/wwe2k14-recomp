// S114 MOUSECORE3: unit for the core additions of src/mouse_mixin_page_rules.h this lane made and the two Paint Tool rows they carry:
//   (1) Cells::layout_global WITH layout_via: X = [[[layout_global] + layout_via] + layout_off] (LayoutOf);
//   (2) the Paint Tool's tools panel (logo_tools_panel: 4 x 3, row 3 = ACCEPT, walked row first) and LT side menu (logo_side_menu,
//       6 rows) of src/mouse_rules/logo.inc, whose layout PTLI is [[[0x839BFC8C] + 8] + 44];
//   (3) Cells::arrows_to_edge: a page arrow of a grid that turns its page only on the column wrap (Create a Logo's grid, post-move
//       sub_833D08A0) walks the column to that edge, then presses once.
// Pure: planted guest words, planted boxes keyed by (layout, element), no game, no SDK. The pages' reactions model the game's code
// named at each (the generic move sub_823BC968, the tools panel's slot 16 sub_833C9970, the grid's post-move sub_833D08A0).
//   mouse_mixin_core3_unit                 run every case (exit 0 = all pass)
//   mouse_mixin_core3_unit --plant NAME    NAME = via_ignored (LayoutOf reads [[global] + off] when both are set, the S114 MOUSECORE
//                                          form) | col_first (Cells::row_first not read: the column walked first) | edge_off
//                                          (Cells::arrows_to_edge not read: one press, the S114 MOUSECORE2 form) | rows_missing (the
//                                          two Paint Tool rows not in kRules): the checks must SEE the plant, so it exits 1
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>

#define WWE2K14_MOUSE_RULES_HOST 1  // a family header's SDK code is left out of the host unit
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

// A rule as the old core read it, under the plant.
static mr::Rule Planted(const mr::Rule& r) {
  mr::Rule p = r;
  if (g_plant == "via_ignored" && p.cells.layout_global) p.cells.layout_via = 0;
  if (g_plant == "col_first") p.cells.row_first = false;
  if (g_plant == "edge_off") p.cells.arrows_to_edge = false;
  return p;
}
// kRules as the stepper sees it (planted).
static mr::Rule g_rules[mr::kRuleCount];
static void PlantTable() {
  for (int i = 0; i < mr::kRuleCount; ++i) g_rules[i] = Planted(mr::kRules[i]);
}

// The boxes the game drew, by (layout X, element number): a rule that reads the wrong layout finds none.
static std::map<std::pair<uint32_t, int32_t>, mr::Box> g_drawn;
struct Env {
  uint64_t frame = 100;
  bool scripted = false, busy = false;
  uint32_t Rd(uint32_t a) const { return rd(a); }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return scripted; }
  bool ScriptBusy() const { return busy; }
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element) const {
    const auto it = g_drawn.find({mr::LayoutOf(*this, r, page), element});
    return it == g_drawn.end() ? mr::Box{} : it->second;
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const { return mr::DrawnCellBox(*this, r, page, col, row); }
  mr::Box TabBox(const mr::Rule& r, uint32_t page, uint32_t, bool rb) const { return ElementBox(r, page, mr::TabElement(*this, r, page, rb)); }
  mr::Box ArrowBox(const mr::Rule& r, uint32_t page, uint32_t, bool right) const {
    return ElementBox(r, page, right ? r.cells.right_element : r.cells.left_element);
  }
};

static void PlantPadTable() {
  put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
}
// A mixin with rows x cols (both wrapping, both on), the cursor at (col, row).
static void PlantMixin(uint32_t obj, uint32_t page_off, uint32_t vt, int rows, int cols, int row, int col) {
  put(obj - page_off, vt);
  put(obj + mr::kMPadSlot, 0);
  put(obj + mr::kMRow, uint32_t(row)), put(obj + mr::kMRows, uint32_t(rows)), put(obj + mr::kMRowWrap, 1), put(obj + mr::kMRowOn, 1);
  put(obj + mr::kMCol, uint32_t(col)), put(obj + mr::kMCols, uint32_t(cols)), put(obj + mr::kMColWrap, 1), put(obj + mr::kMColOn, 1);
}

// The game after each fill: the generic move sub_823BC968 on the press word (each axis wraps by its wrap word), then the page's
// own reaction. Tools: the tools panel's slot 16 sub_833C9970 (on row 3 the column goes back to the one it held, +288). Grid: the
// logo grid's post-move sub_833D08A0 (a column wrap 0 -> last or last -> 0 turns the page: (page + 1) mod 2).
enum class Page { Plain, Tools, Grid };
static Page g_page = Page::Plain;
static int g_tools_held_col = 0, g_grid_page = 0;
static void PageReacts(uint32_t obj) {
  const uint32_t press = rd(obj + mr::kMPressWord);
  const auto step = [&](uint32_t cur, uint32_t cnt, uint32_t wrap, int d) {
    const int n = int(rd(obj + cnt));
    int v = int(rd(obj + cur)) + d;
    if (v < 0) v = rd(obj + wrap) ? n - 1 : 0;
    if (v >= n) v = rd(obj + wrap) ? 0 : n - 1;
    put(obj + cur, uint32_t(v));
  };
  const int col_before = int(rd(obj + mr::kMCol));
  if (press & mr::kUp) step(mr::kMRow, mr::kMRows, mr::kMRowWrap, -1);
  if (press & mr::kDown) step(mr::kMRow, mr::kMRows, mr::kMRowWrap, +1);
  if (press & mr::kLeft) step(mr::kMCol, mr::kMCols, mr::kMColWrap, -1);
  if (press & mr::kRight) step(mr::kMCol, mr::kMCols, mr::kMColWrap, +1);
  if (g_page == Page::Tools) {
    if (int(rd(obj + mr::kMRow)) == 3) put(obj + mr::kMCol, uint32_t(g_tools_held_col));
    g_tools_held_col = int(rd(obj + mr::kMCol));
  }
  const int col = int(rd(obj + mr::kMCol)), last = int(rd(obj + mr::kMCols)) - 1;
  if (g_page == Page::Grid && ((col_before == 0 && col == last) || (col_before == last && col == 0)) && col != col_before)
    g_grid_page = (g_grid_page + 1) % 2;
}

struct Walk {
  int fills = 0, presses = 0, accepts = 0, lefts = 0, rights = 0;
  bool done = false;
};
// Fill the page until the action is done: the tick clears +56 / +60, our step runs, its bits go into +56, the page reacts.
static Walk RunFills(mr::State& s, Env& e, uint32_t obj, int max_fills) {
  Walk w;
  for (int f = 0; f < max_fills && !w.done; ++f) {
    e.frame++;
    put(obj + mr::kMPressWord, 0), put(obj + mr::kMHeldWord, 0);
    mr::NoteFill(s, e, obj);
    const mr::StepResult st = mr::Step(s, e, obj);
    put(obj + mr::kMPressWord, st.bits), put(obj + mr::kMHeldWord, st.held);
    ++w.fills;
    const uint32_t b = st.bits | st.held;
    if (b & (mr::kUp | mr::kDown | mr::kLeft | mr::kRight)) ++w.presses;
    if (b & mr::kLeft) ++w.lefts;
    if (b & mr::kRight) ++w.rights;
    if (st.bits & mr::kAccept) ++w.accepts;
    PageReacts(obj);
    w.done = st.done;
  }
  return w;
}

static int RuleIndex(const char* name) {
  if (g_plant == "rows_missing") return -1;
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}
static mr::Box BoxAt(float x, float y, float w, float h) { return mr::Box{x, y, x + w, y + h, true}; }

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  PlantPadTable();
  PlantTable();
  Env env;

  // The paint manager global 0x839BFC8C -> manager M; [M + 8] = the paint page P (obj_get_word8); [P + 44] = PTLI X. The manager's
  // own +44 holds another word (Y): the S114 MOUSECORE LayoutOf, which ignored layout_via beside layout_global, read it.
  const uint32_t G = 0x839BFC8C, M = 0x40000000, P = 0x41000000, X = 0x42000000, Y = 0x43000000;
  put(G, M), put(M + 8, P), put(P + 44, X), put(M + 44, Y);

  // ---- (1) LayoutOf with layout_global AND layout_via; the global-only and via-only forms read as before.
  {
    const uint32_t page = 0x44000000;
    put(page + 8, P);
    mr::Rule r{};
    r.cells.layout_off = 44, r.cells.layout_via = 8, r.cells.layout_global = G;
    CHECK(mr::LayoutOf(env, Planted(r), page) == X, "(layout) global + via: %08X (want %08X)", mr::LayoutOf(env, Planted(r), page), X);
    mr::Rule g = r;
    g.cells.layout_via = 0;
    CHECK(mr::LayoutOf(env, g, page) == Y, "(layout) global only: %08X (want [[G]+44] %08X)", mr::LayoutOf(env, g, page), Y);
    mr::Rule v = r;
    v.cells.layout_global = 0;
    CHECK(mr::LayoutOf(env, v, page) == X, "(layout) via only: %08X (want [[page+8]+44])", mr::LayoutOf(env, v, page));
    put(M + 8, 0);
    CHECK(mr::LayoutOf(env, r, page) == 0, "(layout) global + via with no paint page: %08X (want 0)", mr::LayoutOf(env, r, page));
    put(M + 8, P);
  }

  // ---- (2) the Paint Tool rows (PAINTMENUS): their facts, then a click / hover walk on each with the game's moves.
  const int ti = RuleIndex("logo_tools_panel"), si = RuleIndex("logo_side_menu");
  CHECK(ti >= 0 && si >= 0, "(paint rows) logo_tools_panel %d / logo_side_menu %d not in kRules", ti, si);
  if (ti >= 0 && si >= 0) {
    const mr::Rule& T = mr::kRules[ti];
    const mr::Rule& S = mr::kRules[si];
    CHECK(T.page_vt == 0x821BC1D0 && T.page_off == 28 && T.row.cur == mr::kMRow && T.col.cur == mr::kMCol && T.pad_table &&
              T.cells.layout_global == G && T.cells.layout_via == 8 && T.cells.layout_off == 44 && T.cells.settled && T.cells.row_first,
          "(tools) the row's facts");
    CHECK(mr::AskElement(env, T, 0u, 0, 0) == 150 && mr::AskElement(env, T, 0u, 1, 0) == 151 && mr::AskElement(env, T, 0u, 2, 2) == 158 &&
              mr::AskElement(env, T, 0u, 0, 3) == 149 && mr::AskElement(env, T, 0u, 2, 3) == 149,
          "(tools) cells: tool 3 row + col = PTLI 150 + it (sub_833C9970, table 0x821B9D34), row 3 = ACCEPT 149");
    CHECK(S.page_vt == 0x821BCA48 && S.page_off == 0 && S.row.cur == mr::kMRow && !S.col.cur && S.cells.first == 205 &&
              S.cells.row_step == 1 && S.cells.layout_global == G && S.cells.layout_via == 8 && S.cells.layout_off == 44 && S.cells.settled,
          "(side menu) the row's facts");

    // Tools panel: tools 150..158 in a 3 x 3 grid, ACCEPT 149 under it (drawn boxes of PTLI X).
    g_drawn.clear();
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c) g_drawn[{X, 150 + 3 * r + c}] = BoxAt(100.f + 60.f * c, 100.f + 40.f * r, 50, 30);
    g_drawn[{X, 149}] = BoxAt(100, 220, 170, 30);
    const uint32_t tobj = 0x45000000u + 28;
    PlantMixin(tobj, 28, 0x821BC1D0, 4, 3, 0, 2);
    g_page = Page::Tools, g_tools_held_col = 2;
    mr::State s;
    s.table = g_rules, s.table_count = mr::kRuleCount;
    mr::NoteFill(s, env, tobj);
    CHECK(s.rule.load() == ti, "(tools) the filled panel's rule %d (want %d)", s.rule.load(), ti);
    // ACCEPT from tool 2 (row 0, column 2): one UP (the wrap: 0 -> 3), the column stays, then the accept.
    CHECK(mr::Click(s, env, 120, 235), "(tools) the ACCEPT click not taken");
    const Walk a = RunFills(s, env, tobj, 20);
    CHECK(a.accepts == 1 && rd(tobj + mr::kMRow) == 3 && a.done, "(tools) ACCEPT: %d accepts, row %u, %d presses", a.accepts,
          rd(tobj + mr::kMRow), a.presses);
    // From ACCEPT to tool 3 (row 1, column 0): the row first (on row 3 the game holds the column: sub_833C9970), then the column.
    CHECK(mr::Click(s, env, 105, 145), "(tools) the tool click not taken");
    const Walk b = RunFills(s, env, tobj, 30);
    CHECK(b.accepts == 1 && rd(tobj + mr::kMRow) == 1 && rd(tobj + mr::kMCol) == 0 && b.done,
          "(tools) ACCEPT -> tool 3: %d accepts at row %u col %u, %d presses", b.accepts, rd(tobj + mr::kMRow), rd(tobj + mr::kMCol),
          b.presses);

    // Side menu: rows 205..210 (drawn boxes of PTLI X); the object is its own mixin.
    g_drawn.clear();
    for (int r = 0; r < 6; ++r) g_drawn[{X, 205 + r}] = BoxAt(900, 100.f + 30.f * r, 200, 26);
    const uint32_t mobj = 0x46000000u;
    PlantMixin(mobj, 0, 0x821BCA48, 6, 0, 0, 0);
    put(mobj + mr::kMColOn, 0);
    g_page = Page::Plain;
    mr::State m;
    m.table = g_rules, m.table_count = mr::kRuleCount;
    mr::NoteFill(m, env, mobj);
    CHECK(m.rule.load() == si, "(side menu) the filled menu's rule %d (want %d)", m.rule.load(), si);
    CHECK(mr::Hover(m, env, 950, 100.f + 30.f * 4 + 5), "(side menu) hover on row 4 not taken");
    const Walk h = RunFills(m, env, mobj, 10);
    CHECK(rd(mobj + mr::kMRow) == 4 && h.accepts == 0 && h.done, "(side menu) hover: row %u (want 4)", rd(mobj + mr::kMRow));
  }

  // ---- (3) arrows_to_edge: Create a Logo's grid shape (2 rows x 5 columns, both wrapping; the post-move turns the page on the column
  // wrap). From column 2 the RIGHT arrow walks to column 4 and presses RIGHT once more (the wrap turns the page); LEFT the other way.
  {
    mr::Rule gr[1] = {};
    gr[0].name = "grid", gr[0].hook = mr::Hook::MixinFill, gr[0].page_vt = 0x821BCBF8, gr[0].page_off = 28;
    gr[0].row = mr::kMixinRow, gr[0].col = mr::kMixinCol, gr[0].pad_table = true, gr[0].edge_paging = true;
    gr[0].cells.layout_off = 44, gr[0].cells.layout_via = 308, gr[0].cells.first = 9, gr[0].cells.row_step = 5, gr[0].cells.col_step = 1;
    gr[0].cells.settled = true, gr[0].cells.left_element = 103, gr[0].cells.right_element = 104, gr[0].cells.arrows_to_edge = true;
    gr[0] = Planted(gr[0]);
    const uint32_t obj = 0x47000000u + 28;
    PlantMixin(obj, 28, 0x821BCBF8, 2, 5, 1, 2);
    put(obj - 28 + 308, P);
    g_drawn.clear();
    g_drawn[{X, 103}] = BoxAt(40, 300, 30, 40), g_drawn[{X, 104}] = BoxAt(1200, 300, 30, 40);
    g_page = Page::Grid, g_grid_page = 0;
    mr::State s;
    s.table = gr, s.table_count = 1;
    mr::NoteFill(s, env, obj);
    CHECK(mr::Click(s, env, 1210, 310), "(edge arrows) the right arrow click not taken");
    const Walk r = RunFills(s, env, obj, 20);
    CHECK(g_grid_page == 1 && r.rights == 3 && r.lefts == 0 && r.accepts == 0 && rd(obj + mr::kMCol) == 0 && rd(obj + mr::kMRow) == 1 && r.done,
          "(edge arrows) right from column 2: page %d, %d rights, column %u row %u (want page 1, 3 rights, column 0 row 1)", g_grid_page,
          r.rights, rd(obj + mr::kMCol), rd(obj + mr::kMRow));
    // At the edge already (column 0 after the turn): the LEFT arrow is one press, the page turns back.
    CHECK(mr::Click(s, env, 50, 310), "(edge arrows) the left arrow click not taken");
    const Walk l = RunFills(s, env, obj, 20);
    CHECK(g_grid_page == 0 && l.lefts == 1 && l.rights == 0 && rd(obj + mr::kMCol) == 4 && l.done,
          "(edge arrows) left from column 0: page %d, %d lefts, column %u (want page 0, 1 left, column 4)", g_grid_page, l.lefts,
          rd(obj + mr::kMCol));
    // A held_walk rule keeps the one held press (the S114 MOUSECORE2 arrow): the edge walk is not taken there.
    mr::Rule gh[1] = {gr[0]};
    gh[0].held_walk = true;
    mr::State s2;
    s2.table = gh, s2.table_count = 1;
    mr::NoteFill(s2, env, obj);
    mr::Click(s2, env, 1210, 310);
    CHECK(!mr::Unpack(s2.want.load()).valid && (s2.tabs.load() & mr::kTabRight), "(edge arrows) a held_walk rule: one held RIGHT");
  }

  if (g_fail) {
    std::printf("mouse_mixin_core3_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_mixin_core3_unit: all passed\n");
  return 0;
}
