// S114 UNIVA2: unit for the universe_a rows of the WWE Universe calendar (universe_calendar) and the championship rankings'
// contender list (universe_rankings_contenders): src\mouse_rules\universe_a_pages.h / universe_a.inc. Pure: planted guest words and
// planted drawn boxes, no game, no SDK. The generic walk is the core's (mouse_mixin_page_unit); this unit checks the family's own
// facts: the rows are in kRules and found by their page (the rankings only in state 2), the cursor / target numbering across the
// months / the window, the day cell's look and its group child, the rankings' two element tables, and one walk step each.
//   mouse_universe_a2_unit    (exit 0 = all pass)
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
static std::map<int32_t, mr::Box> g_boxes;  // drawn boxes by element INDEX of the rule's layout
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }
struct Env {
  uint32_t Rd(uint32_t a) const {
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
  mr::Box IndexBox(const mr::Rule& r, uint32_t, int32_t index) const {
    if (!r.cells.settled) return {};
    auto it = g_boxes.find(index);
    return it == g_boxes.end() ? mr::Box{} : it->second;
  }
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element) const {
    const uint32_t X = mr::LayoutOf(*this, r, page);
    const int32_t i = X ? mr::LayoutIndex(*this, X, element, r.cells.remap) : -1;
    return i < 0 ? mr::Box{} : IndexBox(r, page, i);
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
  // ---- The calendar.
  const int ci = RuleIndex("universe_calendar");
  CHECK(ci >= 0, "universe_calendar row missing");
  if (ci >= 0) {
    const mr::Rule& C = mr::kRules[ci];
    CHECK(C.page_vt == 0x82041598u && C.page_off == 28 && C.row.cur && C.col.cur && C.pad_table && C.cells.settled &&
              C.cells.layout_off == 300 && C.cells.group == 4 && C.cells.group_row_step == 1 && C.cells.group_col_step == 0 &&
              C.cells.group_kind == mr::kGroupTable && !C.edge_paging && C.adapter,
          "universe_calendar row words");
    const uint32_t page = 0x40000000u, obj = page + 28;
    g_mem.clear(), g_boxes.clear();
    put(page, 0x82041598u);
    CHECK(mr::Find(e, obj) == ci, "universe_calendar not found by its page (%d)", mr::Find(e, obj));
    // Day 30 = month 1, week 0, Wednesday (30 mod 7 = 2): the year's week 4.
    put(obj + 292, 30);
    CHECK(mr::AskCursor(e, C, obj, true) == 2 && mr::AskCursor(e, C, obj, false) == 4, "calendar cursor %d / %d, want 2 / 4",
          mr::AskCursor(e, C, obj, true), mr::AskCursor(e, C, obj, false));
    CHECK(mr::AskCount(e, C, obj, true) == 7 && mr::AskCount(e, C, obj, false) == 48, "calendar counts");
    CHECK(mr::AskShown(e, C, obj, true) == 7 && mr::AskShown(e, C, obj, false) == 4, "calendar shown");
    // Cell (Saturday, week 2) of the month on screen = the year's week 1 x 4 + 2 = 6, weekday 5.
    CHECK(mr::AskTarget(e, C, obj, 5, 2, false) == 6 && mr::AskTarget(e, C, obj, 5, 2, true) == 5, "calendar target");
    // The layout: groups 4..7 of 70 children each, group g's child 0 = element 45 + 70 (g - 4) (USCH, q layout 20 --group 4).
    const uint32_t X = 0x51000000u, arr = 0x52000000u, groups = 0x53000000u;
    put(page + 300, X), put(X + mr::kLayElems, arr), put(X + mr::kLayGroups, groups), put(X + mr::kLayElemCount, 1191),
        put(X + mr::kLayGroupCount, 121);
    for (int g = 4; g < 8; ++g) {
      put(groups + 16u * uint32_t(g), 70);
      put(groups + 16u * uint32_t(g) + 4, arr + 192u * uint32_t(45 + 70 * (g - 4)));
    }
    auto hide = [&](int g, int c, uint32_t v) { put(arr + 192u * uint32_t(45 + 70 * (g - 4) + c) + 144, v); };
    // No look hidden: base03 (child d). base03 hidden, base02 shown: child 7 + d. All hidden: child d.
    CHECK(mr::AskElement(e, C, page, 3, 1) == 3, "calendar look: none hidden -> child %d", mr::AskElement(e, C, page, 3, 1));
    hide(5, 3, 1);
    CHECK(mr::AskElement(e, C, page, 3, 1) == 10, "calendar look: base03 hidden -> child %d, want 10", mr::AskElement(e, C, page, 3, 1));
    hide(5, 10, 1), hide(5, 17, 1);
    CHECK(mr::AskElement(e, C, page, 3, 1) == 3, "calendar look: all hidden -> child %d, want 3", mr::AskElement(e, C, page, 3, 1));
    CHECK(mr::AskElement(e, C, page, 7, 0) == -1 && mr::AskElement(e, C, page, 0, 4) == -1, "calendar: a cell past the grid");
    // Cell (Friday 4, week 3): group 7, child 4 + 7 shown -> element index 45 + 210 + 11 = 266; its drawn box is the cell.
    hide(7, 4, 1);
    g_boxes[45 + 210 + 11] = mr::Box{850, 544, 942, 628, true};
    const mr::Cell at = mr::CellAt(e, C, obj, 900, 600);
    CHECK(at.ok && at.col == 4 && at.row == 3, "calendar CellAt (%d, %d) ok %d, want (4, 3)", at.col, at.row, int(at.ok));
    // One walk step: from day 30 to the cell (Saturday, week 2) of the month on screen (day 28 + 14 + 5 = 47): RIGHT first.
    PlantPad(obj);
    bool arrived = false;
    mr::Want w;
    w.valid = true, w.col = 5, w.row = 6;
    CHECK(mr::Next(e, C, obj, w, arrived) == mr::kRight && !arrived, "calendar walk: RIGHT first");
    put(obj + 292, 33);  // Saturday of week 0: then DOWN (+7) twice
    CHECK(mr::Next(e, C, obj, w, arrived) == mr::kDown && !arrived, "calendar walk: then DOWN");
    put(obj + 292, 47);
    CHECK(mr::Next(e, C, obj, w, arrived) == 0 && arrived, "calendar walk: arrived on day 47");
  }
  // ---- The rankings' contender list.
  const int ri = RuleIndex("universe_rankings_contenders");
  CHECK(ri >= 0, "universe_rankings_contenders row missing");
  if (ri >= 0) {
    const mr::Rule& R = mr::kRules[ri];
    CHECK(R.page_vt == 0x82042AE0u && R.page_off == 28 && R.row.cur == mr::kMRow && R.row.count_off == mr::kMRows &&
              R.col.cur == 0 && R.pad_table && R.cells.settled && R.cells.layout_off == 308 && R.cells.first == 952 &&
              R.cells.band_first == 942 && R.cells.row_step == 1 && R.gate_off == 3228 && R.gate_states == (1ull << 2) && R.adapter,
          "universe_rankings_contenders row words");
    const uint32_t page = 0x44000000u, obj = page + 28;
    g_mem.clear(), g_boxes.clear();
    put(page, 0x82042AE0u);
    put(page + 3228, 0);  // S114 TABS2: state 0 = the title tabs row
    CHECK(mr::Find(e, obj) == RuleIndex("universe_rankings_tabs") && mr::Find(e, obj) >= 0, "rankings state 0: tabs row %d, found %d",
          RuleIndex("universe_rankings_tabs"), mr::Find(e, obj));
    put(page + 3228, 1);
    CHECK(mr::Find(e, obj) == -1, "rankings found in state 1");
    put(page + 3228, 2);
    CHECK(mr::Find(e, obj) == ri, "rankings not found in state 2 (%d)", mr::Find(e, obj));
    // Window top 5: screen row 3 = mixin row 7 (contender 8).
    put(obj + 256, 5);
    CHECK(mr::AskTarget(e, R, obj, 0, 3, false) == 7, "rankings target %d, want 7", mr::AskTarget(e, R, obj, 0, 3, false));
    CHECK(mr::AskShown(e, R, obj, false) == 10, "rankings shown");
    // Title 255: the first table. A title whose record word +180 has bit 30: the second.
    put(page + 21232, 255);
    CHECK(mr::AskElement(e, R, page, 0, 2) == 954, "rankings element %d, want 954", mr::AskElement(e, R, page, 0, 2));
    put(page + 21232, 7), put(0x8376F3C0u, 0x60000000u);
    put(0x60000000u + 0x112824u + 4 + 676u * 7 + 180, 0x40000000u);
    CHECK(mr::AskElement(e, R, page, 0, 2) == 1081, "rankings element %d, want 1081", mr::AskElement(e, R, page, 0, 2));
    put(0x60000000u + 0x112824u + 4 + 676u * 7 + 180, 0xBFFFFFFFu);
    CHECK(mr::AskElement(e, R, page, 0, 2) == 954, "rankings element (bit 30 clear) %d, want 954", mr::AskElement(e, R, page, 0, 2));
    CHECK(mr::AskElement(e, R, page, 0, 10) == -1 && mr::AskElement(e, R, page, 1, 0) == -1, "rankings: a cell past the window");
    // The row's band: rank text 954 drawn at y 428, its band beta 944 (414..442) takes the whole row (no id remap planted).
    const uint32_t X = 0x58000000u;
    put(page + 308, X), put(X + mr::kLayElems, 0x59000000u), put(X + mr::kLayElemCount, 1109);
    g_boxes[954] = mr::Box{502, 420, 526, 436, true};
    g_boxes[944] = mr::Box{488, 414, 1112, 442, true};
    const mr::Cell at = mr::CellAt(e, R, obj, 1000, 416);
    CHECK(at.ok && at.row == 2, "rankings CellAt row %d ok %d, want 2 (the band)", at.row, int(at.ok));
    // One walk step: cursor row 5, target screen row 3 with top 5 = row 7: DOWN.
    PlantPad(obj);
    put(obj + mr::kMRow, 5), put(obj + mr::kMRows, 20), put(obj + mr::kMRowOn, 1);
    bool arrived = false;
    mr::Want w;
    w.valid = true, w.row = 7;
    CHECK(mr::Next(e, R, obj, w, arrived) == mr::kDown && !arrived, "rankings walk: DOWN");
  }
  if (g_fail) {
    std::printf("mouse_universe_a2_unit: %d FAIL\n", g_fail);
    return 1;
  }
  std::printf("mouse_universe_a2_unit: all pass\n");
  return 0;
}
