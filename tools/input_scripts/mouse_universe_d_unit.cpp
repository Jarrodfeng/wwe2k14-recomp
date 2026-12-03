// S114 UNIVLISTS: unit for the universe_d rows of the WWE Universe CHAMPIONSHIPS list (universe_championships, the title tab of the
// three-tab container) and the rivalry history list (universe_rivalry_history): src\mouse_rules\universe_d.h / universe_d.inc.
// Pure: planted guest words and planted drawn boxes, no game, no SDK. The generic walk is the core's (mouse_mixin_page_unit); this
// unit checks the family's own facts: the rows are in kRules and found by their page, the window numbering (screen row k = the
// window top + k), the rows' elements, a row past the count is no cell, the boxes, and one walk step each.
//   mouse_universe_d_unit    (exit 0 = all pass)
#include <cstdio>
#include <cstring>
#include <map>
#include <utility>

#define WWE2K14_MOUSE_RULES_HOST 1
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

static std::map<uint32_t, uint32_t> g_mem;
static std::map<int32_t, mr::Box> g_boxes;  // drawn boxes by element INDEX of the rule's layout (the first draw)
static std::map<std::pair<int32_t, int>, mr::Box> g_draws;  // S114 ROWBOX: draw n > 0 of an element INDEX in the frame
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }
struct Env {
  uint32_t Rd(uint32_t a) const {
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
  mr::Box IndexBox(const mr::Rule& r, uint32_t, int32_t index, int nth = 0) const {
    if (!r.cells.settled || nth < 0) return {};
    if (nth > 0) {
      auto d = g_draws.find({index, nth});
      return d == g_draws.end() ? mr::Box{} : d->second;
    }
    auto it = g_boxes.find(index);
    return it == g_boxes.end() ? mr::Box{} : it->second;
  }
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element, int nth = 0) const {
    const uint32_t X = mr::LayoutOf(*this, r, page);
    const int32_t i = X ? mr::LayoutIndex(*this, X, element, r.cells.remap) : -1;
    return i < 0 ? mr::Box{} : IndexBox(r, page, i, nth);
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const {
    return mr::DrawnCellBox(*this, r, page, col, row);
  }
};

static int RuleIndex(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}
// The pad table row of slot 0: up, right, down, left (0x8200F510).
static void PlantPad(uint32_t obj) {
  put(obj + mr::kMPadSlot, 0);
  put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
}

int main() {
  Env e;
  // ---- The CHAMPIONSHIPS list.
  const int ci = RuleIndex("universe_championships");
  CHECK(ci >= 0, "universe_championships row missing");
  if (ci >= 0) {
    const mr::Rule& C = mr::kRules[ci];
    CHECK(C.page_vt == 0x82044AC0u && C.page_off == 28 && C.row.cur == mr::kMRow && C.row.count_off == mr::kMRows &&
              C.row.wrap_off == mr::kMRowWrap && C.row.on_off == mr::kMRowOn && C.col.cur == 0 && C.pad_table &&
              C.cells.settled && C.cells.layout_off == 1656 && C.cells.first == 35 && C.cells.row_step == 24 &&
              C.cells.band_first == 50 && C.gate_off == 0 && C.adapter && !C.whole_screen && !C.edge_paging &&
              C.cells.remap == mr::kRemapKey,
          "universe_championships row words");
    const uint32_t page = 0x46000000u, obj = page + 28;
    g_mem.clear(), g_boxes.clear();
    put(page, 0x82044AC0u);
    CHECK(mr::Find(e, obj) == ci, "championships not found by its page (%d)", mr::Find(e, obj));
    put(0x47000000u, 0x82042C30u);  // the container page is not this row's
    CHECK(mr::Find(e, 0x47000000u + 28) != ci, "championships found on the container");
    // 9 titles, window top 3: screen row 2 = title 5.
    put(page + 1652, 9), put(page + 1660, 3);
    CHECK(mr::AskShown(e, C, obj, false) == 4, "championships shown %d, want 4", mr::AskShown(e, C, obj, false));
    CHECK(mr::AskTarget(e, C, obj, 0, 2, false) == 5, "championships target %d, want 5", mr::AskTarget(e, C, obj, 0, 2, false));
    CHECK(mr::AskElement(e, C, page, 0, 0) == 35 && mr::AskElement(e, C, page, 0, 3) == 107, "championships elements %d / %d",
          mr::AskElement(e, C, page, 0, 0), mr::AskElement(e, C, page, 0, 3));
    CHECK(mr::AskElement(e, C, page, 0, 4) == -1 && mr::AskElement(e, C, page, 1, 0) == -1, "championships: a cell past the window");
    // 2 titles: screen rows 2 and 3 hold no title.
    put(page + 1652, 2), put(page + 1660, 0);
    CHECK(mr::AskElement(e, C, page, 0, 1) == 59 && mr::AskElement(e, C, page, 0, 2) == -1, "championships: a row past the count");
    // The band: row 1's plate 59 (468,246..928,278) inside its band 74 (464,242..1116,370) takes the whole row.
    put(page + 1652, 9), put(page + 1660, 3);
    const uint32_t X = 0x58000000u;
    put(page + 1656, X), put(X + mr::kLayElems, 0x59000000u), put(X + mr::kLayElemCount, 1036);
    g_boxes[59] = mr::Box{468, 246, 928, 278, true};
    g_boxes[74] = mr::Box{464, 242, 1116, 370, true};
    const mr::Cell at = mr::CellAt(e, C, obj, 1100, 360);
    CHECK(at.ok && at.row == 1, "championships CellAt row %d ok %d, want 1 (the band)", at.row, int(at.ok));
    // S114 UNIVLISTS review: the draw's numbers go through the getter sub_823BF6B8 (sub_8226ECA8), so with the id remap on
    // ([X+40], [X+48]) they are keys: plates / bands keyed to themselves still give the row (kRemapRefuse would give no box).
    const uint32_t M = 0x5C000000u, R = 0x5D000000u;
    put(X + mr::kLayById, 1), put(X + mr::kLayRemap, M), put(M, R), put(M + 8, 2);
    put(R, 59), put(R + 4, 59), put(R + 8, 74), put(R + 12, 74);
    const mr::Cell at_key = mr::CellAt(e, C, obj, 1100, 360);
    CHECK(at_key.ok && at_key.row == 1, "championships CellAt with the id remap: row %d ok %d, want 1", at_key.row, int(at_key.ok));
    put(X + mr::kLayById, 0), put(X + mr::kLayRemap, 0);
    // One walk step: cursor row 3 (the top), target screen row 1 = title 4: DOWN.
    PlantPad(obj);
    put(obj + mr::kMRow, 3), put(obj + mr::kMRows, 9), put(obj + mr::kMRowWrap, 1), put(obj + mr::kMRowOn, 1);
    bool arrived = false;
    mr::Want w;
    w.valid = true, w.row = 4;
    CHECK(mr::Next(e, C, obj, w, arrived) == mr::kDown && !arrived, "championships walk: DOWN");
    put(obj + mr::kMRow, 4);
    CHECK(mr::Next(e, C, obj, w, arrived) == 0 && arrived, "championships walk: arrived");
  }
  // ---- The rivalry history list.
  const int hi = RuleIndex("universe_rivalry_history");
  CHECK(hi >= 0, "universe_rivalry_history row missing");
  if (hi >= 0) {
    const mr::Rule& H = mr::kRules[hi];
    CHECK(H.page_vt == 0x82044480u && H.page_off == 28 && H.row.cur == mr::kMRow && H.row.count_off == mr::kMRows &&
              H.row.wrap_off == mr::kMRowWrap && H.row.on_off == mr::kMRowOn && H.col.cur == 0 && H.pad_table &&
              H.cells.settled && H.cells.layout_off == 37048 && H.cells.first == 500 && H.cells.row_step == 1 &&
              H.cells.band_first == -1 && H.gate_off == 0 && H.adapter && !H.whole_screen && !H.accept_elsewhere &&
              H.cells.remap == mr::kRemapKey,
          "universe_rivalry_history row words");
    const uint32_t page = 0x48000000u, obj = page + 28;
    g_mem.clear(), g_boxes.clear();
    put(page, 0x82044480u);
    CHECK(mr::Find(e, obj) == hi, "rivalry history not found by its page (%d)", mr::Find(e, obj));
    // 14 entries, list helper window top 4: screen row 6 = entry 10.
    put(page + 284, 14), put(page + 35424 + 4, 4);
    CHECK(mr::AskShown(e, H, obj, false) == 9, "rivalry history shown %d, want 9", mr::AskShown(e, H, obj, false));
    CHECK(mr::AskTarget(e, H, obj, 0, 6, false) == 10, "rivalry history target %d, want 10", mr::AskTarget(e, H, obj, 0, 6, false));
    CHECK(mr::AskElement(e, H, page, 0, 0) == 500 && mr::AskElement(e, H, page, 0, 8) == 508, "rivalry history elements %d / %d",
          mr::AskElement(e, H, page, 0, 0), mr::AskElement(e, H, page, 0, 8));
    CHECK(mr::AskElement(e, H, page, 0, 9) == -1 && mr::AskElement(e, H, page, 1, 0) == -1, "rivalry history: a cell past the window");
    // Window top 8 of 14: rows 6.. hold no entry.
    put(page + 35424 + 4, 8);
    CHECK(mr::AskElement(e, H, page, 0, 5) == 505 && mr::AskElement(e, H, page, 0, 6) == -1, "rivalry history: a row past the count");
    // The cell is the date text's drawn box (row 2: 502 at y 372).
    put(page + 35424 + 4, 4);
    const uint32_t X = 0x5A000000u;
    put(page + 37048, X), put(X + mr::kLayElems, 0x5B000000u), put(X + mr::kLayElemCount, 649);
    g_boxes[502] = mr::Box{508, 362, 606, 382, true};
    const mr::Cell at = mr::CellAt(e, H, obj, 550, 370);
    CHECK(at.ok && at.row == 2, "rivalry history CellAt row %d ok %d, want 2", at.row, int(at.ok));
    // One walk step: cursor entry 7, target screen row 1 = entry 5: UP (no wrap).
    PlantPad(obj);
    put(obj + mr::kMRow, 7), put(obj + mr::kMRows, 14), put(obj + mr::kMRowWrap, 0), put(obj + mr::kMRowOn, 1);
    bool arrived = false;
    mr::Want w;
    w.valid = true, w.row = 5;
    CHECK(mr::Next(e, H, obj, w, arrived) == mr::kUp && !arrived, "rivalry history walk: UP");
    put(obj + mr::kMRow, 5);
    CHECK(mr::Next(e, H, obj, w, arrived) == 0 && arrived, "rivalry history walk: arrived");
  }
  // ---- S114 ROWBOX: the PLAY MATCHES card list (one record per match; row k = the n-th draw of the card background 364).
  const int mi = RuleIndex("universe_match_cards");
  CHECK(mi >= 0, "universe_match_cards row missing");
  if (mi >= 0) {
    const mr::Rule& M = mr::kRules[mi];
    CHECK(M.page_vt == 0x82040800u && M.page_off == 28 && M.row.cur == mr::kMRow && M.row.count_off == mr::kMRows &&
              M.col.cur == 0 && M.pad_table && M.cells.settled && M.cells.layout_off == 20 && M.cells.layout_via == 5900 &&
              M.cells.first == 364 && M.cells.band_first == -1 && M.cells.remap == mr::kRemapKey && M.adapter &&
              M.adapter->draw && M.gate_off == 0 && !M.whole_screen,
          "universe_match_cards row words");
    const uint32_t page = 0x4A000000u, obj = page + 28, W = 0x4B000000u, X = 0x5E000000u, E = 0x4C000000u;
    g_mem.clear(), g_boxes.clear(), g_draws.clear();
    put(page, 0x82040800u);
    CHECK(mr::Find(e, obj) == mi, "match cards not found by its page (%d)", mr::Find(e, obj));
    put(page + 5900, W), put(W + 20, X), put(X + mr::kLayElems, 0x5F000000u), put(X + mr::kLayElemCount, 1109);
    // 6 matches, window top 2. Match 1's entry word is empty and match 4's entry byte +3 is 0: neither is drawn.
    put(W + 116, 6), put(W + 112, 2);
    for (uint32_t i = 0; i < 6; ++i) put(W + 24 + 4 * i, E + 0x100u * i), put(E + 0x100u * i, 0x00020001u);
    put(W + 24 + 4, 0);
    put(E + 0x400u, 0x00020000u);
    CHECK(mr::AskShown(e, M, obj, false) == 3, "match cards shown %d, want 3", mr::AskShown(e, M, obj, false));
    CHECK(mr::AskTarget(e, M, obj, 0, 1, false) == 3, "match cards target %d, want 3", mr::AskTarget(e, M, obj, 0, 1, false));
    CHECK(mr::AskElement(e, M, page, 0, 0) == 364 && mr::AskElement(e, M, page, 0, 1) == 364 &&
              mr::AskElement(e, M, page, 0, 2) == -1 && mr::AskElement(e, M, page, 0, 3) == -1 && mr::AskElement(e, M, page, 1, 0) == -1,
          "match cards elements %d / %d / %d", mr::AskElement(e, M, page, 0, 0), mr::AskElement(e, M, page, 0, 1),
          mr::AskElement(e, M, page, 0, 2));
    CHECK(mr::AskDraw(e, M, page, 0, 0) == 1 && mr::AskDraw(e, M, page, 0, 1) == 2 && mr::AskDraw(e, M, page, 0, 2) == -1,
          "match cards draws %d / %d / %d, want 1 / 2 / -1", mr::AskDraw(e, M, page, 0, 0), mr::AskDraw(e, M, page, 0, 1),
          mr::AskDraw(e, M, page, 0, 2));
    // The frame's draws of 364 (sub_828BB2D0 places match i at y(347 + i) - 54 x top; 326 x 48 at x 396, screen x2): match 0
    // (draw 0, above the window), match 2 (draw 1, row 0), match 3 (draw 2, row 1), match 5 (draw 3, below the window).
    g_boxes[364] = mr::Box{466, 104, 1118, 200, true};
    g_draws[{364, 1}] = mr::Box{466, 320, 1118, 416, true};
    g_draws[{364, 2}] = mr::Box{466, 428, 1118, 524, true};
    g_draws[{364, 3}] = mr::Box{466, 644, 1118, 740, true};
    const mr::Cell r1 = mr::CellAt(e, M, obj, 800, 470);
    CHECK(r1.ok && r1.row == 1, "match cards CellAt (800, 470) row %d ok %d, want 1", r1.row, int(r1.ok));
    const mr::Cell r0 = mr::CellAt(e, M, obj, 800, 360);
    CHECK(r0.ok && r0.row == 0, "match cards CellAt (800, 360) row %d ok %d, want 0", r0.row, int(r0.ok));
    CHECK(!mr::CellAt(e, M, obj, 800, 150).ok, "match cards: the draw above the window is no row");
    CHECK(!mr::CellAt(e, M, obj, 800, 580).ok, "match cards: the undrawn match 4 is no row");
    // One walk step: cursor match 2, target screen row 1 = match 3: DOWN (no wrap).
    PlantPad(obj);
    put(obj + mr::kMRow, 2), put(obj + mr::kMRows, 6), put(obj + mr::kMRowWrap, 0), put(obj + mr::kMRowOn, 1);
    bool arrived = false;
    mr::Want w;
    w.valid = true, w.row = 3;
    CHECK(mr::Next(e, M, obj, w, arrived) == mr::kDown && !arrived, "match cards walk: DOWN");
    put(obj + mr::kMRow, 3);
    CHECK(mr::Next(e, M, obj, w, arrived) == 0 && arrived, "match cards walk: arrived");
  }
  // ---- S114 ROWBOX: the calendar history list (record 108 drawn per entry; row k = draw k of its background 296).
  const int ki = RuleIndex("universe_calendar_history");
  CHECK(ki >= 0, "universe_calendar_history row missing");
  if (ki >= 0) {
    const mr::Rule& K = mr::kRules[ki];
    CHECK(K.page_vt == 0x82042638u && K.page_off == 28 && K.row.cur == mr::kMRow && K.col.cur == 0 && K.pad_table &&
              K.cells.settled && K.cells.layout_off == 288 && K.cells.layout_via == 0 && K.cells.first == 296 &&
              K.cells.band_first == -1 && K.cells.remap == mr::kRemapKey && K.adapter && K.adapter->draw && K.gate_off == 0,
          "universe_calendar_history row words");
    const uint32_t page = 0x4D000000u, obj = page + 28, X = 0x60000000u;
    g_mem.clear(), g_boxes.clear(), g_draws.clear();
    put(page, 0x82042638u);
    CHECK(mr::Find(e, obj) == ki, "calendar history not found by its page (%d)", mr::Find(e, obj));
    put(page + 288, X), put(X + mr::kLayElems, 0x61000000u), put(X + mr::kLayElemCount, 1109);
    // 5 entries, window top 2: rows 0..2 = entries 2..4.
    put(page + 11188, 5), put(page + 4180, 2);
    CHECK(mr::AskShown(e, K, obj, false) == 3, "calendar history shown %d, want 3", mr::AskShown(e, K, obj, false));
    CHECK(mr::AskTarget(e, K, obj, 0, 2, false) == 4, "calendar history target %d, want 4", mr::AskTarget(e, K, obj, 0, 2, false));
    CHECK(mr::AskElement(e, K, page, 0, 2) == 296 && mr::AskDraw(e, K, page, 0, 2) == 2, "calendar history row 2: element %d draw %d",
          mr::AskElement(e, K, page, 0, 2), mr::AskDraw(e, K, page, 0, 2));
    put(page + 4180, 3);
    CHECK(mr::AskElement(e, K, page, 0, 2) == -1 && mr::AskDraw(e, K, page, 0, 2) == -1, "calendar history: a row past the count");
    put(page + 4180, 2);
    // Draws of 296 this frame: entries 2 and 3 (the view ended before entry 4: no third draw).
    g_boxes[296] = mr::Box{466, 316, 1118, 412, true};
    g_draws[{296, 1}] = mr::Box{466, 424, 1118, 520, true};
    const mr::Cell r1 = mr::CellAt(e, K, obj, 800, 470);
    CHECK(r1.ok && r1.row == 1, "calendar history CellAt (800, 470) row %d ok %d, want 1", r1.row, int(r1.ok));
    CHECK(!mr::CellAt(e, K, obj, 800, 560).ok, "calendar history: a row not drawn is no row");
    // One walk step: cursor entry 4, target screen row 1 = entry 3: UP.
    PlantPad(obj);
    put(obj + mr::kMRow, 4), put(obj + mr::kMRows, 5), put(obj + mr::kMRowWrap, 0), put(obj + mr::kMRowOn, 1);
    bool arrived = false;
    mr::Want w;
    w.valid = true, w.row = 3;
    CHECK(mr::Next(e, K, obj, w, arrived) == mr::kUp && !arrived, "calendar history walk: UP");
  }
  if (g_fail) {
    std::printf("mouse_universe_d_unit: %d FAIL\n", g_fail);
    return 1;
  }
  std::printf("mouse_universe_d_unit: all pass\n");
  return 0;
}
