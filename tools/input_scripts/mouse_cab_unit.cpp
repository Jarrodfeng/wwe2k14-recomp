// S114 CABHELD: unit for the Create a Championship rows of src/mouse_rules/cab.inc / cab.h and the core's Rule::held_press
// (src/mouse_mixin_page_rules.h). Pure: planted guest words in a map, planted boxes, no game, no SDK. The pages react as the game's
// code does: the shared move sub_823BC968 moves the mixin's own axes on a PRESS (+56) direction and then, only when it moved one
// (its +80), calls the mixin's slot 24; the CAB held pages read their direction from the HELD word +60 in that slot 24
// (base picker sub_83339D10, value page sub_8333EAD8, word picker sub_83337088). So a hold alone moves nothing (MOUSECORE2's form).
//   mouse_cab_unit                 run every case (exit 0 = all pass)
//   mouse_cab_unit --plant NAME    NAME = held_only (the step's press bits dropped on the fills it holds: the MOUSECORE2 form) |
//                                  no_held_press (the rows' held_press read as false): the checks must SEE the plant, so it exits 1
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#define WWE2K14_MOUSE_RULES_HOST 1  // a family header's SDK code is left out of the host unit
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace cab = wwe2k14::mouse_cab;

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

static std::map<int, mr::Box> g_drawn;
struct Env {
  uint64_t frame = 100;
  uint32_t Rd(uint32_t a) const { return rd(a); }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return false; }
  bool ScriptBusy() const { return false; }
  mr::Box ElementBox(const mr::Rule&, uint32_t, int32_t element) const {
    const auto it = g_drawn.find(element);
    return it == g_drawn.end() ? mr::Box{} : it->second;
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const { return mr::DrawnCellBox(*this, r, page, col, row); }
  mr::Box TabBox(const mr::Rule& r, uint32_t page, uint32_t, bool rb) const { return ElementBox(r, page, mr::TabElement(*this, r, page, rb)); }
};

static void PlantPadTable() {
  put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
}
// The mixin's own words (sub_823BC968): pad slot 0, rows / cols, wraps, axes on.
static void PlantMixin(uint32_t obj, uint32_t page_vt, int rows, int cur) {
  put(obj - 28, page_vt);
  put(obj + mr::kMPadSlot, 0);
  put(obj + mr::kMRow, uint32_t(cur)), put(obj + mr::kMRows, uint32_t(rows)), put(obj + mr::kMRowWrap, 1), put(obj + mr::kMRowOn, 1);
  put(obj + mr::kMCol, 0), put(obj + mr::kMCols, 1), put(obj + mr::kMColWrap, 1), put(obj + mr::kMColOn, 1);
}

enum class Page { BasePicker, Value, PressRows, None };
static Page g_page = Page::None;
static int g_pages = 3;  // the base picker's page count (mixin +268)
// The game after our fill: the shared move on the press word, then slot 24 when an axis moved (its +80), reading the held word.
static void PageReacts(uint32_t obj) {
  const uint32_t press = rd(obj + mr::kMPressWord), held = rd(obj + mr::kMHeldWord);
  const uint32_t dirs = mr::kUp | mr::kDown | mr::kLeft | mr::kRight;
  bool moved = false;  // sub_823BC968's +80: a press direction on an axis that is on with a nonzero count
  if (press & (mr::kUp | mr::kDown)) {
    const int n = int(rd(obj + mr::kMRows));
    int v = int(rd(obj + mr::kMRow)) + ((press & mr::kUp) ? -1 : 1);
    v = v < 0 ? n - 1 : v >= n ? 0 : v;
    put(obj + mr::kMRow, uint32_t(v));
    moved = true;
  }
  if (press & (mr::kLeft | mr::kRight)) moved = true;  // cols 1, wrap: the column stays 0, +80 is set
  if (!moved || !(held & dirs)) return;
  switch (g_page) {
    case Page::BasePicker: {  // sub_83339D10: UP, else DOWN, else LEFT, else RIGHT; rows wrap, columns turn the page at the edges
      int row = int(rd(obj + 276)), col = int(rd(obj + 272)), pg = int(rd(obj + 264));
      if (held & mr::kUp) row = row - 1 < 0 ? 2 : row - 1;
      else if (held & mr::kDown) row = row + 1 >= 3 ? 0 : row + 1;
      else if (held & mr::kLeft) {
        if (--col < 0) col = pg > 0 ? (--pg, 2) : 0;
      } else if (held & mr::kRight) {
        if (++col >= 3) col = pg < g_pages - 1 ? (++pg, 0) : 2;
      }
      put(obj + 276, uint32_t(row)), put(obj + 272, uint32_t(col)), put(obj + 264, uint32_t(pg));
      break;
    }
    case Page::Value: {  // sub_8333EAD8: row 4, +-1 from the held LEFT / RIGHT, 0..255 (the slot-37 2-steps start at the 10th)
      if (rd(obj + mr::kMRow) != 4) break;
      const int d = (held & mr::kLeft) ? -1 : (held & mr::kRight) ? 1 : 0;
      int v = int(rd(obj + 476)) + d;
      put(obj + 476, uint32_t(v < 0 ? 0 : v > 255 ? 255 : v));
      break;
    }
    case Page::PressRows:
    case Page::None: break;
  }
}

struct Walk {
  int fills = 0, presses = 0, holds = 0, accepts = 0;
  bool done = false;
};
static Walk RunFills(mr::State& s, Env& e, uint32_t obj, int max_fills) {
  Walk w;
  for (int f = 0; f < max_fills && !w.done; ++f) {
    e.frame++;
    put(obj + mr::kMPressWord, 0), put(obj + mr::kMHeldWord, 0);  // the tick (sub_823BD358 +24 / +40)
    mr::NoteFill(s, e, obj);
    mr::StepResult st = mr::Step(s, e, obj);
    if (g_plant == "held_only" && st.held) st.bits &= ~(mr::kUp | mr::kDown | mr::kLeft | mr::kRight);
    mr::NoteHeld(s, obj, st.held, e.frame);
    put(obj + mr::kMPressWord, st.bits);
    put(obj + mr::kMHeldWord, rd(obj + mr::kMHeldWord) | mr::TakeHeld(s, obj, e.frame));
    ++w.fills;
    const uint32_t dirs = mr::kUp | mr::kDown | mr::kLeft | mr::kRight;
    if (st.bits & dirs) ++w.presses;
    if (st.held & dirs) ++w.holds;
    if (st.bits & mr::kAccept) ++w.accepts;
    PageReacts(obj);
    w.done = st.done;
  }
  return w;
}

static int RuleIndex(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}
static mr::Rule Planted(int i) {
  mr::Rule r = mr::kRules[i];
  if (g_plant == "no_held_press") r.held_press = false;
  return r;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  PlantPadTable();

  // ---- The rows' facts (CABHELD claims).
  const int bi = RuleIndex("cab_base_picker"), vi = RuleIndex("cab_value"), ei = RuleIndex("cab_edit_layers"),
            mi = RuleIndex("cab_move_layer"), ai = RuleIndex("cab_announcer_words");
  CHECK(bi >= 0 && vi >= 0 && ei >= 0 && mi >= 0 && ai >= 0, "a CABHELD row is missing (%d %d %d %d %d)", bi, vi, ei, mi, ai);
  if (bi < 0 || vi < 0 || ei < 0 || mi < 0 || ai < 0) return 1;
  {
    const mr::Rule& B = mr::kRules[bi];
    CHECK(B.page_vt == 0x821B4078 && B.page_off == 28 && B.row.cur == 276 && B.row.fixed == 3 && B.row.wrap_fixed && B.col.cur == 272 &&
              B.col.fixed == 3 && !B.col.wrap_fixed && B.cells.first == 334 && B.cells.row_step == 3 && B.cells.col_step == 1 &&
              B.cells.layout_global == cab::kLayoutHolder && B.held_walk && B.held_press && B.wheel_pages,
          "cab_base_picker facts");
    const mr::Rule& V = mr::kRules[vi];
    Env e0;
    const mr::Reader rd0 = mr::Reader::Of(e0);
    const int want[7] = {115, 116, 117, 118, 119, 121, 122};
    for (int k = 0; k < 7; ++k)
      CHECK(V.adapter && V.adapter->element && V.adapter->element(rd0, V, 0, 0, k) == want[k], "cab_value row %d element (want %d)", k, want[k]);
    CHECK(V.page_vt == 0x821B5690 && V.value.word == 504 && V.value.max == 255 && V.value.rows == (1ull << 4) && V.value.held && V.held_press &&
              !V.held_walk && V.value.left == 130 && V.value.right == 131,
          "cab_value facts");
    const mr::Rule& M = mr::kRules[mi];
    CHECK(M.page_vt == 0x821B5A38 && M.whole_screen && M.held_walk && M.held_press && !M.cells.settled, "cab_move_layer facts");
    const mr::Rule& A = mr::kRules[ai];
    CHECK(A.page_vt == 0x821B47C8 && A.cells.first == 1135 && A.held_walk && A.held_press && A.wheel_pages, "cab_announcer_words facts");
    CHECK(mr::kRules[ei].page_vt == 0x821B5900 && mr::kRules[ei].cells.first == 464 && mr::kRules[ei].cells.row_step == 5 &&
              mr::kRules[ei].adapter,
          "cab_edit_layers facts");
  }

  // ---- (1) The base picker: a click on cell (col 2, row 1) from (0, 0): every direction pressed AND held on one fill, then the accept.
  {
    mr::Rule t[1] = {Planted(bi)};
    g_drawn.clear();
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c) g_drawn[334 + 3 * r + c] = mr::Box{500.f + 110.f * c, 130.f + 100.f * r, 600.f + 110.f * c, 220.f + 100.f * r, true};
    const uint32_t obj = 0x51000000u + 28;
    PlantMixin(obj, 0x821B4078, 1, 0);
    put(obj + 276, 0), put(obj + 272, 0), put(obj + 264, 0), put(obj + 268, uint32_t(g_pages));
    g_page = Page::BasePicker;
    Env e;
    mr::State s;
    s.table = t, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 500.f + 220.f + 50.f, 130.f + 100.f + 45.f), "(base) click taken");
    const Walk w = RunFills(s, e, obj, 60);
    CHECK(rd(obj + 276) == 1 && rd(obj + 272) == 2 && w.accepts == 1 && w.done && w.holds == 3 && w.presses >= 3,
          "(base) row %u col %u, %d accepts, %d holds, %d presses (want 1, 2, 1 accept, 3 holds pressed too)", rd(obj + 276), rd(obj + 272),
          w.accepts, w.holds, w.presses);
    // A hover on (col 0, row 2): selects only (no accept).
    CHECK(mr::Hover(s, e, 520.f, 130.f + 200.f + 45.f), "(base) hover taken");
    const Walk h = RunFills(s, e, obj, 60);
    CHECK(rd(obj + 276) == 2 && rd(obj + 272) == 0 && h.accepts == 0, "(base) hover: row %u col %u, %d accepts", rd(obj + 276), rd(obj + 272),
          h.accepts);
    // The wheel turns the page: two notches down = RIGHT twice from column 0 (column 2), a third = the next page, column 0.
    CHECK(mr::Wheel(s, e, 3), "(base) wheel taken");
    RunFills(s, e, obj, 20);
    CHECK(rd(obj + 264) == 1 && rd(obj + 272) == 0, "(base) wheel: page %u col %u (want 1, 0)", rd(obj + 264), rd(obj + 272));
    g_page = Page::None;
  }

  // ---- (2) The value page: a click on row 4's right arrow (131) = one unit up; its left arrow (130) one down (S114 ARROWS: the pair
  // the highlight shows on row 4, sub_83348E90); a click on row 4's label selects it only; a click on CONTINUE (row 6, element 122)
  // walks there and accepts.
  {
    mr::Rule t[1] = {Planted(vi)};
    g_drawn.clear();
    const int el[7] = {115, 116, 117, 118, 119, 121, 122};
    for (int k = 0; k < 7; ++k) g_drawn[el[k]] = mr::Box{144.f, 100.f + 24.f * k, 400.f, 120.f + 24.f * k, true};
    g_drawn[130] = mr::Box{110.f, 196.f, 134.f, 220.f, true}, g_drawn[131] = mr::Box{410.f, 196.f, 434.f, 220.f, true};
    const uint32_t obj = 0x52000000u + 28;
    PlantMixin(obj, 0x821B5690, 7, 0);
    put(obj + 476, 10);
    g_page = Page::Value;
    Env e;
    mr::State s;
    s.table = t, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    const float y4 = 100.f + 24.f * 4 + 10.f;
    CHECK(mr::Click(s, e, 420.f, y4), "(value) right click taken");
    const Walk w = RunFills(s, e, obj, 80);
    CHECK(rd(obj + mr::kMRow) == 4 && rd(obj + 476) == 11 && w.accepts == 0 && w.done, "(value) row %u value %u, %d accepts (want 4, 11, 0)",
          rd(obj + mr::kMRow), rd(obj + 476), w.accepts);
    CHECK(mr::Click(s, e, 120.f, y4), "(value) left click taken");
    RunFills(s, e, obj, 80);
    CHECK(rd(obj + 476) == 10, "(value) left: value %u (want 10)", rd(obj + 476));
    CHECK(mr::Click(s, e, 270.f, y4), "(value) label click taken");
    const Walk t4 = RunFills(s, e, obj, 80);
    CHECK(rd(obj + 476) == 10 && t4.accepts == 0 && t4.holds == 0, "(value) a click on row 4's label: value %u, %d accepts, %d holds (want 10, 0, 0)",
          rd(obj + 476), t4.accepts, t4.holds);
    CHECK(mr::Click(s, e, 200.f, 100.f + 24.f * 6 + 10.f), "(value) continue click taken");
    const Walk c = RunFills(s, e, obj, 80);
    CHECK(rd(obj + mr::kMRow) == 6 && c.accepts == 1, "(value) continue: row %u, %d accepts", rd(obj + mr::kMRow), c.accepts);
    g_page = Page::None;
  }

  // ---- (3) EDIT LAYERS: on-screen row j is item top + j (the menu [page + 284], top at +116): a click on row 3 with top 5 = item 8.
  // As the game draws them (sub_8334A768 hides 880 + j and 899 + j, then shows 880 + j for a HEADER entry, else the layer box 899 + j,
  // group 22 + j, whose child 0 layer_waku01 = element 464 + 5j is the row's frame): layer rows draw only their frame, header row 1
  // draws only its text 881. A click on the header is no cell (the game's slot 24 skips header rows).
  {
    mr::Rule t[1] = {mr::kRules[ei]};
    g_drawn.clear();
    for (int j = 0; j < 18; ++j) {
      const mr::Box row{156.f, 110.f + 28.f * j, 540.f, 134.f + 28.f * j, true};
      g_drawn[j == 1 ? 880 + j : 464 + 5 * j] = row;
    }
    const uint32_t obj = 0x53000000u + 28, menu = 0x53100000u;
    PlantMixin(obj, 0x821B5900, 30, 5);
    put(obj - 28 + 284, menu), put(menu + 116, 5);
    g_page = Page::PressRows;
    Env e;
    mr::State s;
    s.table = t, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 200.f, 110.f + 28.f * 3 + 10.f), "(layers) click taken");
    const Walk w = RunFills(s, e, obj, 80);
    CHECK(rd(obj + mr::kMRow) == 8 && w.accepts == 1 && w.holds == 0, "(layers) cursor %u, %d accepts, %d holds (want 8, 1, 0)",
          rd(obj + mr::kMRow), w.accepts, w.holds);
    CHECK(!mr::Click(s, e, 200.f, 110.f + 28.f * 1 + 10.f), "(layers) a click on the header row 1 was taken");
    g_page = Page::None;
  }

  if (g_fail) std::printf("mouse_cab_unit: %d FAILED%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ", g_plant.empty() ? "" : (g_plant + ")").c_str());
  else std::printf("mouse_cab_unit: all pass\n");
  return g_fail ? 1 : 0;
}
