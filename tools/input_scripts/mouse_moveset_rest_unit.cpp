// wwe2k14 - S114 MOVESETREST: host unit for the Create-a-Move-set rows after the move lists (src\mouse_rules\moveset_rest.h +
// src\mouse_rules\moveset.inc): the TOP page, a category's slots, the ABILITIES grid, the data core's two lists and the one-item views.
// Note: docs\research\s114\MOVESETREST.md.
//   pwsh -NoProfile -File tools\input_scripts\build_mouse_moveset_rest_unit.ps1 ; .\out\tools\mouse_moveset_rest_unit.exe  (exit 0 = pass)
#define WWE2K14_MOUSE_RULES_HOST 1
#include <cstdio>
#include <map>

#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;

static int g_fail = 0;
#define CHECK(c)                                                         \
  do {                                                                   \
    if (!(c)) {                                                          \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
      ++g_fail;                                                          \
    }                                                                    \
  } while (0)

struct Mem {
  std::map<uint32_t, uint32_t> w;
  uint32_t Rd(uint32_t a) const {
    auto it = w.find(a);
    return it == w.end() ? 0u : it->second;
  }
};

static int RowsOf(uint32_t vt) {
  int n = 0;
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].page_vt == vt) ++n;
  return n;
}
static const mr::Rule* RuleOf(uint32_t vt) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].page_vt == vt) return &mr::kRules[i];
  return nullptr;
}

int main() {
  constexpr uint32_t kTop = 0x82056198, kSlots = 0x82055CB8, kAbil = 0x820566D8, kView = 0x82056828, kDetail = 0x82055B68,
                     kCore = 0x82054B30, kFour = 0x82054C80;
  for (uint32_t vt : {kTop, kSlots, kAbil, kView, kDetail, kCore, kFour}) CHECK(RowsOf(vt) == 1);
  const mr::Rule *top = RuleOf(kTop), *slots = RuleOf(kSlots), *abil = RuleOf(kAbil), *view = RuleOf(kView),
                 *detail = RuleOf(kDetail), *core = RuleOf(kCore), *four = RuleOf(kFour);
  if (!top || !slots || !abil || !view || !detail || !core || !four) {
    std::printf("mouse_moveset_rest_unit: a row is missing\n");
    return 1;
  }
  Mem m;
  const uint32_t page = 0x40000000, obj = page + 28;
  const mr::Reader rd = mr::Reader::Of(m);

  // TOP page: rows 15, 16, 17 (sub_829E60C8 stores [page+916] = 15, three rows).
  CHECK(mr::ElementDefault(*top, 0, 0) == 15 && mr::ElementDefault(*top, 0, 2) == 17);
  CHECK(top->cells.settled && top->cells.layout_off == 636);

  // A category's slots: row k = [page+904] + k (62 for the second category, sub_829DFD80).
  m.w[page + 904] = 62;
  CHECK(slots->adapter && slots->adapter->element && slots->adapter->element(rd, *slots, page, 0, 3) == 65);

  // ABILITIES: 2 x 5, cell (col, row) = 736 + 5 row + col (sub_829E9C18 +D0..+D8); both axes on.
  CHECK(mr::ElementDefault(*abil, 0, 0) == 736 && mr::ElementDefault(*abil, 4, 0) == 740 && mr::ElementDefault(*abil, 3, 1) == 744);
  CHECK(abil->row.cur == mr::kMRow && abil->col.cur == mr::kMCol);

  // The data core's list: 4 rows; items 0..3 while the cursor is below 4, else 4..7.
  m.w[page + 48] = 2, m.w[page + 52] = 7;
  CHECK(core->adapter->shown(rd, *core, obj, false) == 4);
  CHECK(core->adapter->target(rd, *core, obj, -1, 3, false) == 3);
  m.w[page + 48] = 5;
  CHECK(core->adapter->shown(rd, *core, obj, false) == 3);
  CHECK(core->adapter->target(rd, *core, obj, -1, 1, false) == 5);
  CHECK(core->edge_paging);
  CHECK(mr::ElementDefault(*core, 0, 2) == 445);  // 429 + 8 x 2 (sub_829CA7B8 +AC..+100)

  // The second list: at most 4 rows on screen, no window.
  m.w[page + 52] = 6;
  CHECK(four->adapter->shown(rd, *four, obj, false) == 4);
  m.w[page + 52] = 3;
  CHECK(four->adapter->shown(rd, *four, obj, false) == 3);
  CHECK(!four->adapter->target);

  // The one-item views: whole screen, Shown 1 (the wheel steps the item).
  CHECK(view->whole_screen && detail->whole_screen);
  CHECK(view->adapter->shown(rd, *view, obj, false) == 1 && detail->adapter->shown(rd, *detail, obj, false) == 1);

  if (g_fail) {
    std::printf("mouse_moveset_rest_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_moveset_rest_unit: all passed\n");
  return 0;
}
