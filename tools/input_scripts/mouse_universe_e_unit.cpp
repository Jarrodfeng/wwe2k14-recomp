// S114 UNIVEDIT: unit for the universe_e rows (src\mouse_rules\universe_e.h / universe_e.inc): the WWE Universe show grid, EDIT TITLES,
// the CUSTOMIZE menu, RELATIONSHIPS, the roster main page, the superstar panel grid, the rivalry setup, the rivalries base, the logo
// grid and the show-selection panel. Pure: planted guest words, no game, no SDK. The generic walk is the core's (mouse_mixin_page_unit);
// this unit checks the family's own facts: each row is in kRules and found by its page (and only in its gate's state), each cell's
// element (the game's draw tables, docs\research\s114\UNIVEDIT.md), the adapters' window / column answers, and one walk step each for
// a grid and a shared-element row.
//   mouse_universe_e_unit    (exit 0 = all pass)
#include <cstdio>
#include <cstring>
#include <map>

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
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }
struct Env {
  uint32_t Rd(uint32_t a) const {
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
};
// S114 BANDHOOK: an Env that answers drawn boxes by element number (the rule's numbering), for DrawnCellBox's label / band.
static std::map<int32_t, mr::Box> g_boxes;
struct BoxEnv : Env {
  mr::Box ElementBox(const mr::Rule&, uint32_t, int32_t element) const {
    auto it = g_boxes.find(element);
    return it == g_boxes.end() ? mr::Box{} : it->second;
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
// A mixin grid's words (obj = page + 28): row / rows / wrap / on, column / columns / wrap / on.
static void PlantGrid(uint32_t obj, int row, int rows, int col, int cols, bool wrap) {
  put(obj + mr::kMRow, uint32_t(row)), put(obj + mr::kMRows, uint32_t(rows)), put(obj + mr::kMRowWrap, wrap), put(obj + mr::kMRowOn, 1);
  put(obj + mr::kMCol, uint32_t(col)), put(obj + mr::kMCols, uint32_t(cols)), put(obj + mr::kMColWrap, wrap), put(obj + mr::kMColOn, cols > 0);
}

// The row exists, sits at page + 28 and is found by its page vt (gated rows: only while the gate word is the state).
static const mr::Rule* Row(Env& e, const char* name, uint32_t vt, uint32_t page, uint32_t gate_off, uint32_t state) {
  const int i = RuleIndex(name);
  CHECK(i >= 0, "%s row missing", name);
  if (i < 0) return nullptr;
  const mr::Rule& R = mr::kRules[i];
  CHECK(R.page_vt == vt && R.page_off == 28 && R.pad_table && R.cells.settled && R.gate_off == gate_off, "%s row words", name);
  put(page, vt);
  if (gate_off) {
    put(page + gate_off, state + 1);
    CHECK(mr::Find(e, page + 28) != i, "%s found outside its gate state", name);
    put(page + gate_off, state);
  }
  CHECK(mr::Find(e, page + 28) == i, "%s not found by its page (%d)", name, mr::Find(e, page + 28));
  return &R;
}

int main() {
  Env e;
  // ---- The show grid: 4 x 3, cell (r, c) = 1155 + 18 r + 6 c (table 0x8204193C), lit only while page+244 == 2.
  {
    g_mem.clear();
    const uint32_t page = 0x40000000u, obj = page + 28;
    if (const mr::Rule* R = Row(e, "universe_show_grid", 0x82041B08u, page, 244, 2)) {
      CHECK(R->cells.layout_off == 300 && !R->adapter, "show grid cells");
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 1155 && mr::AskElement(e, *R, page, 1, 0) == 1161 &&
                mr::AskElement(e, *R, page, 0, 1) == 1173 && mr::AskElement(e, *R, page, 2, 3) == 1221,
            "show grid elements %d %d %d %d", mr::AskElement(e, *R, page, 0, 0), mr::AskElement(e, *R, page, 1, 0),
            mr::AskElement(e, *R, page, 0, 1), mr::AskElement(e, *R, page, 2, 3));
      PlantPad(obj), PlantGrid(obj, 0, 4, 0, 3, true);
      bool arrived = false;
      mr::Want w;
      w.valid = true, w.col = 1, w.row = 2;
      const uint32_t b = mr::Next(e, *R, obj, w, arrived);
      CHECK((b == mr::kRight || b == mr::kDown) && !arrived, "show grid walk: first press %u", b);
      put(obj + mr::kMRow, 2), put(obj + mr::kMCol, 1);
      CHECK(mr::Next(e, *R, obj, w, arrived) == 0 && arrived, "show grid walk: arrived");
    }
  }
  // ---- EDIT TITLES: the list helper at obj + 320 (top +324, window +328, count +332); visible row k = label 1079 + 8 k, plate 1073 + 8 k.
  {
    g_mem.clear();
    const uint32_t page = 0x41000000u, obj = page + 28;
    if (const mr::Rule* R = Row(e, "universe_edit_titles", 0x820418B8u, page, 0, 0)) {
      CHECK(R->cells.layout_off == 340 && R->cells.band_first == 1073 && R->adapter, "edit titles cells");
      put(obj + 320, 2), put(obj + 324, 5), put(obj + 328, 7), put(obj + 332, 20);
      CHECK(mr::AskCursor(e, *R, obj, false) == 7, "edit titles cursor %d, want 7", mr::AskCursor(e, *R, obj, false));
      CHECK(mr::AskShown(e, *R, obj, false) == 7 && mr::AskCount(e, *R, obj, false) == 20, "edit titles shown / count");
      CHECK(mr::AskTarget(e, *R, obj, 0, 3, false) == 8, "edit titles target %d, want 8", mr::AskTarget(e, *R, obj, 0, 3, false));
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 1079 && mr::AskElement(e, *R, page, 0, 6) == 1127, "edit titles elements");
    }
  }
  // ---- CUSTOMIZE: 7 rows, plates 72 + 7 k (slot 17), gate page+244 == 2.
  {
    g_mem.clear();
    const uint32_t page = 0x42000000u;
    if (const mr::Rule* R = Row(e, "universe_customize_menu", 0x82040998u, page, 244, 2)) {
      CHECK(R->cells.layout_off == 328 && R->col.cur == 0, "customize cells");
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 72 && mr::AskElement(e, *R, page, 0, 6) == 114, "customize elements");
    }
  }
  // ---- RELATIONSHIPS: 3 rows, plates 370 / 392 / 414, gate page+244 == 2.
  {
    g_mem.clear();
    const uint32_t page = 0x43000000u;
    if (const mr::Rule* R = Row(e, "universe_relationships", 0x82046458u, page, 244, 2)) {
      CHECK(R->cells.layout_off == 324, "relationships cells");
      CHECK(mr::AskElement(e, *R, page, 0, 1) == 392 && mr::AskElement(e, *R, page, 0, 2) == 414, "relationships elements");
    }
  }
  // ---- The roster main page: 5 x 2 from the draw's table; rows 0 / 3 / 4 keep the column; arrows 608 / 609.
  {
    g_mem.clear();
    const uint32_t page = 0x44000000u, obj = page + 28;
    if (const mr::Rule* R = Row(e, "universe_roster_main", 0x82042DB8u, page, 244, 2)) {
      CHECK(R->cells.layout_off == 564 && R->cells.left_element < 0 && R->value.left == 608 && R->value.right == 609 &&
                R->value.rows == (1ull << 3) && R->adapter,
            "roster main cells: row 3's arrows 608 / 609 as value arrows");
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 551 && mr::AskElement(e, *R, page, 1, 1) == 570 &&
                mr::AskElement(e, *R, page, 1, 2) == 598 && mr::AskElement(e, *R, page, 0, 3) == 605 &&
                mr::AskElement(e, *R, page, 1, 4) == 544 && mr::AskElement(e, *R, page, 2, 0) == -1,
            "roster main elements");
      PlantPad(obj), PlantGrid(obj, 1, 5, 1, 2, true);
      CHECK(mr::AskTarget(e, *R, obj, 0, 3, true) == 1 && mr::AskTarget(e, *R, obj, 0, 1, true) == 0, "roster main column targets");
      // From (col 1, row 1) to row 3's value cell: DOWN only, no LEFT (a LEFT there would step row 3's value).
      bool arrived = false;
      mr::Want w;
      w.valid = true, w.col = mr::AskTarget(e, *R, obj, 0, 3, true), w.row = 3;
      CHECK(mr::Next(e, *R, obj, w, arrived) == mr::kDown && !arrived, "roster main walk: DOWN");
      put(obj + mr::kMRow, 3);
      CHECK(mr::Next(e, *R, obj, w, arrived) == 0 && arrived, "roster main walk: arrived without a column press");
      // S114 UNIVEDIT review: the post-move sub_828D2968 turns the column OFF and resets it to 0 on rows 0 / 4 (+1DC..+1E0) and
      // steps row 3's value on LEFT / RIGHT (+E0..+154): the walk moves the row first (Cells::row_first), and rows 0 / 4 aim at
      // column 0 (where the game puts the cursor there).
      CHECK(R->cells.row_first, "roster main walks the row first");
      CHECK(mr::AskTarget(e, *R, obj, 1, 4, true) == 0 && mr::AskTarget(e, *R, obj, 1, 0, true) == 0,
            "roster main rows 0 / 4 aim at column 0 (%d %d)", mr::AskTarget(e, *R, obj, 1, 4, true), mr::AskTarget(e, *R, obj, 1, 0, true));
      bool unreachable = false;
      // From row 3 (column 0) to row 1's column 1: UP first, never RIGHT / LEFT on row 3 (it would step the value).
      PlantGrid(obj, 3, 5, 0, 2, true);
      w.col = 1, w.row = 1;
      CHECK(mr::Next(e, *R, obj, w, arrived, unreachable) == mr::kUp && !unreachable, "roster main walk off row 3: UP first");
      // From row 0 (column off, 0) to row 1's column 1: DOWN first (a column press on row 0 moves nothing: unreachable).
      PlantGrid(obj, 0, 5, 0, 2, true), put(obj + mr::kMColOn, 0);
      CHECK(mr::Next(e, *R, obj, w, arrived, unreachable) == mr::kDown && !unreachable, "roster main walk off row 0: DOWN first");
      // From row 1's column 1 to the accept row 4: on arrival the game has put the column at 0 and off: arrived, not unreachable.
      PlantGrid(obj, 1, 5, 1, 2, true);
      w.col = mr::AskTarget(e, *R, obj, 1, 4, true), w.row = 4;
      put(obj + mr::kMRow, 4), put(obj + mr::kMCol, 0), put(obj + mr::kMColOn, 0);
      CHECK(mr::Next(e, *R, obj, w, arrived, unreachable) == 0 && arrived && !unreachable, "roster main walk to row 4: arrived");
    }
  }
  // ---- The superstar panel grid: 4 x 3, plate 628 + 6 k of group 64 + k.
  {
    g_mem.clear();
    const uint32_t page = 0x45000000u;
    if (const mr::Rule* R = Row(e, "universe_superstar_panel", 0x82045FA0u, page, 0, 0)) {
      CHECK(R->cells.layout_off == 7024, "superstar panel cells");
      CHECK(mr::AskElement(e, *R, page, 1, 0) == 634 && mr::AskElement(e, *R, page, 0, 1) == 646 && mr::AskElement(e, *R, page, 2, 3) == 694,
            "superstar panel elements");
    }
  }
  // ---- The rivalry setup: rows 0 / 1 plates 594 / 603 with arrows 601 / 602, 610 / 611; S114 UNIVREST: row 2 = the participants panel 637,
  //      row 3 = the line 591 (the entries 0x83627D68 + 24 k the tick sub_828E63E0 lights), both taking A; no row 4.
  {
    g_mem.clear();
    const uint32_t page = 0x46000000u, obj = page + 28;
    if (const mr::Rule* R = Row(e, "universe_rivalry_setup", 0x82044270u, page, 0, 0)) {
      CHECK(R->cells.layout_off == 11000 && R->value.left == 601 && R->value.right == 602 && R->value.arrow_step == 9 &&
                R->value.rows == 0x3 && R->col.cur == 0,
            "rivalry setup cells: arrows 601 / 602 (row 1: 610 / 611)");
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 594 && mr::AskElement(e, *R, page, 0, 1) == 603 && mr::AskElement(e, *R, page, 0, 2) == 637 &&
                mr::AskElement(e, *R, page, 0, 3) == 591 && mr::AskElement(e, *R, page, 0, 4) == -1,
            "rivalry setup elements %d %d", mr::AskElement(e, *R, page, 0, 2), mr::AskElement(e, *R, page, 0, 3));
      CHECK(!mr::IsValueRow(*R, 2) && !mr::IsValueRow(*R, 3), "rivalry setup: rows 2 / 3 take A, no value press");
      // From row 0 to the participants row 2: DOWN (4 wrapping rows), then arrived.
      PlantPad(obj), PlantGrid(obj, 0, 4, 0, 0, true);
      bool arrived = false;
      mr::Want w;
      w.valid = true, w.row = 2;
      CHECK(mr::Next(e, *R, obj, w, arrived) == mr::kDown && !arrived, "rivalry setup walk to row 2: DOWN");
      put(obj + mr::kMRow, 2);
      CHECK(mr::Next(e, *R, obj, w, arrived) == 0 && arrived, "rivalry setup walk: arrived on row 2");
    }
  }
  // ---- The rivalries base: row 0 = 50, row 1 = 31.
  {
    g_mem.clear();
    const uint32_t page = 0x47000000u;
    if (const mr::Rule* R = Row(e, "universe_rivalries_base", 0x82040E08u, page, 244, 2)) {
      CHECK(R->cells.layout_off == 2736, "rivalries base cells");
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 50 && mr::AskElement(e, *R, page, 0, 1) == 31 && mr::AskElement(e, *R, page, 0, 2) == -1,
            "rivalries base elements");
    }
  }
  // ---- The logo grid: top obj+46424 (page+46452), window obj+46444, items page+46460; visible (v, c) = 757 + 18 v + 6 c.
  {
    g_mem.clear();
    const uint32_t page = 0x48000000u, obj = page + 28;
    if (const mr::Rule* R = Row(e, "universe_logo_grid", 0x82044F10u, page, 0, 0)) {
      CHECK(R->cells.layout_off == 328 && R->adapter, "logo grid cells");
      put(page + 46452, 3), put(page + 46472, 5), put(page + 46460, 20);
      CHECK(mr::AskShown(e, *R, obj, false) == 5 && mr::AskShown(e, *R, obj, true) == 3, "logo grid shown");
      CHECK(mr::AskTarget(e, *R, obj, 0, 2, false) == 5, "logo grid target %d, want 5", mr::AskTarget(e, *R, obj, 0, 2, false));
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 757 && mr::AskElement(e, *R, page, 0, 4) == 829, "logo grid elements");
      // Visible row 4 = row 7: items 18, 19, 20; the count is 20, so column 2 is no target.
      CHECK(mr::AskElement(e, *R, page, 1, 4) == 835 && mr::AskElement(e, *R, page, 2, 4) == -1, "logo grid: a cell past the items");
    }
  }
  // ---- The show-selection panel: 3 x 3 from the draw's table; row 2 = the accept, keeping the column.
  {
    g_mem.clear();
    const uint32_t page = 0x49000000u, obj = page + 28;
    if (const mr::Rule* R = Row(e, "universe_show_panel", 0x82044DB8u, page, 0, 0)) {
      CHECK(R->cells.layout_off == 364 && R->adapter, "show panel cells");
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 1112 && mr::AskElement(e, *R, page, 2, 1) == 1177 &&
                mr::AskElement(e, *R, page, 1, 2) == 1105,
            "show panel elements");
      PlantGrid(obj, 0, 3, 2, 3, true);
      CHECK(mr::AskTarget(e, *R, obj, 0, 2, true) == 2 && mr::AskTarget(e, *R, obj, 0, 1, true) == 0, "show panel column targets");
      // S114 UNIVEDIT review: the post-move sub_828EE390 turns the column OFF on row 2 (+B8) and gives it back on rows 0 / 1: from
      // row 2 to another column the walk moves the row first.
      PlantPad(obj), PlantGrid(obj, 2, 3, 0, 3, true), put(obj + mr::kMColOn, 0);
      bool arrived = false, unreachable = false;
      mr::Want w;
      w.valid = true, w.col = 2, w.row = 1;
      CHECK(R->cells.row_first && mr::Next(e, *R, obj, w, arrived, unreachable) == mr::kUp && !unreachable,
            "show panel walk off row 2: UP first");
    }
  }
  // ---- S114 UNIVREST: the Universe logo picker (page vt 0x82043968). The cursor is the grid helper at obj + 272 (column obj + 288 of
  //      obj + 276 = 3, row obj + 292 of obj + 280, wrap obj + 296); the grid object G = [obj + 264] holds the window top G + 37500 (5
  //      rows), the item count G + 37496 and the mode G + 37508; visible cell (v, c) = logo 758 + 18 v + 6 c (+ the mode) in plate
  //      757 + 18 v + 6 c of [G + 4].
  {
    g_mem.clear();
    const uint32_t page = 0x4A000000u, obj = page + 28, g = 0x4B000000u;
    if (const mr::Rule* R = Row(e, "universe_logo_picker", 0x82043968u, page, 0, 0)) {
      CHECK(R->cells.layout_via == 292 && R->cells.layout_off == 4 && R->cells.band_first == 757 && R->adapter, "logo picker cells");
      put(page + 292, g), put(g + 4, 0x4C000000u);
      CHECK(mr::LayoutOf(e, *R, page) == 0x4C000000u, "logo picker layout: [[page+292]+4]");
      // 20 logos = 7 rows (the last holds items 18, 19); the window shows rows 2..6; the cursor on row 6, column 0.
      PlantPad(obj), put(obj + mr::kMRowOn, 1), put(obj + mr::kMColOn, 1);
      put(obj + 276, 3), put(obj + 280, 7), put(obj + 284, 20), put(obj + 288, 0), put(obj + 292, 6), put(obj + 296, 1);
      put(g + 37496, 20), put(g + 37500, 2), put(g + 37508, 0), put(g + 37488, 0), put(g + 37492, 6);
      CHECK(mr::AskCursor(e, *R, obj, false) == 6 && mr::AskCursor(e, *R, obj, true) == 0, "logo picker cursor");
      CHECK(mr::AskCount(e, *R, obj, false) == 7 && mr::AskCount(e, *R, obj, true) == 3, "logo picker counts");
      CHECK(mr::AskShown(e, *R, obj, false) == 5 && mr::AskShown(e, *R, obj, true) == 3, "logo picker shown");
      CHECK(mr::AskTarget(e, *R, obj, 2, 3, false) == 5 && mr::AskTarget(e, *R, obj, 2, 3, true) == 2, "logo picker target %d, want 5",
            mr::AskTarget(e, *R, obj, 2, 3, false));
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 758 && mr::AskElement(e, *R, page, 1, 0) == 764 && mr::AskElement(e, *R, page, 1, 4) == 836,
            "logo picker elements %d %d %d", mr::AskElement(e, *R, page, 0, 0), mr::AskElement(e, *R, page, 1, 0),
            mr::AskElement(e, *R, page, 1, 4));
      // Visible row 4 = row 6: items 18, 19 and no 20 (the count): column 2 is no target.
      CHECK(mr::AskElement(e, *R, page, 2, 4) == -1, "logo picker: a cell past the items");
      // The custom mode (G + 37508 == 1) draws the second / third logo child: 1 while [0x8392DC3C] != 0, else 2.
      put(g + 37508, 1), put(0x8392DC3Cu, 0);
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 760, "logo picker mode 2 element %d", mr::AskElement(e, *R, page, 0, 0));
      put(0x8392DC3Cu, 1);
      CHECK(mr::AskElement(e, *R, page, 0, 0) == 759, "logo picker mode 1 element %d", mr::AskElement(e, *R, page, 0, 0));
      // S114 BANDHOOK: the cell's band is the plate 757 + 18 v + 6 c in every mode (Adapter::band), not the label's mode-shifted
      // neighbour (758 / 759 + ..., hidden by sub_828D8930): the drawn box of cell (0, 0) is the plate's, mode 0 and mode 1 alike.
      {
        BoxEnv be;
        g_boxes.clear();
        const mr::Box plate{956, 284, 1372, 468, true}, logo0{996, 292, 1332, 460, true}, logo1{1080, 292, 1248, 460, true};
        g_boxes[757] = plate, g_boxes[759] = logo1;
        const mr::Box b1 = mr::DrawnCellBox(be, *R, page, 0, 0);
        CHECK(b1.set && b1.x0 == plate.x0 && b1.x1 == plate.x1 && b1.y0 == plate.y0,
              "logo picker mode 1 cell box %.0f..%.0f, want the plate %.0f..%.0f", b1.x0, b1.x1, plate.x0, plate.x1);
        put(g + 37508, 0);
        g_boxes.erase(759), g_boxes[758] = logo0;
        const mr::Box b0 = mr::DrawnCellBox(be, *R, page, 0, 0);
        CHECK(b0.set && b0.x0 == plate.x0 && b0.x1 == plate.x1, "logo picker mode 0 cell box %.0f..%.0f, want the plate", b0.x0, b0.x1);
        put(g + 37508, 1);
        g_boxes.clear();
      }
      put(g + 37508, 0);
      // From the last row (column 0) to row 3's column 2: UP first (sub_828D9180 / sub_828D9220 wrap a LEFT / RIGHT on the last row
      // within its 2 items, so a column-first walk there never reaches column 2), then LEFT (the short way over the wrap) on row 3.
      bool arrived = false, unreachable = false;
      mr::Want w;
      w.valid = true, w.col = 2, w.row = 3;
      CHECK(mr::Next(e, *R, obj, w, arrived, unreachable) == mr::kUp && !unreachable, "logo picker walk off the last row: UP first");
      put(obj + 292, 3);
      const uint32_t b = mr::Next(e, *R, obj, w, arrived, unreachable);
      CHECK(b == mr::kLeft && !arrived, "logo picker walk on row 3: LEFT, got %u", b);
      put(obj + 288, 2);
      CHECK(mr::Next(e, *R, obj, w, arrived, unreachable) == 0 && arrived && !unreachable, "logo picker walk: arrived");
    }
  }
  if (g_fail) {
    std::printf("mouse_universe_e_unit: %d FAIL\n", g_fail);
    return 1;
  }
  std::printf("mouse_universe_e_unit: all pass\n");
  return 0;
}
