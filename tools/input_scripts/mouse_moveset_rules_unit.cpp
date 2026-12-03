// wwe2k14 - S114 MS_MOVESET review: host unit for the Create-a-Move-set rule rows (src\mouse_rules\moveset.h / moveset.inc): one row per
// page class, the LB / RB indicator read from the page word (MOUSECORE2 Cells::lb_off), and the move list's walk never taking the short way
// over the wrap (that way crosses the other 18-row page). Note: docs\research\s114\MS_MOVESET.md.
//   pwsh -NoProfile -File tools\input_scripts\build_mouse_moveset_rules_unit.ps1 ; .\out\tools\mouse_moveset_rules_unit.exe  (exit 0 = pass)
#define WWE2K14_MOUSE_RULES_HOST 1
#include <cstdio>
#include <cstring>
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
  constexpr uint32_t kList = 0x821C3C98, kPick = 0x821C3F40;
  // One row per class: the LB / RB element is the page's own word, whatever the tab count variant.
  CHECK(RowsOf(kList) == 1);
  CHECK(RowsOf(kPick) == 1);
  const mr::Rule* list = RuleOf(kList);
  const mr::Rule* pick = RuleOf(kPick);
  CHECK(list && pick);
  if (!list || !pick) {
    std::printf("mouse_moveset_rules_unit: %d FAILED\n", g_fail);
    return 1;
  }
  CHECK(!list->gate_states && !pick->gate_states);

  Mem m;
  const uint32_t page = 0x40000000, obj = page + 28;
  m.w[page] = kList;
  m.w[page + 1352] = 538, m.w[page + 1240] = 560;  // the tab-count variants' LB elements (sub_83435B80 / sub_83437A50)
  CHECK(mr::TabElement(m, *list, page, false) == 538);
  CHECK(mr::TabElement(m, *list, page, true) == 539);
  CHECK(mr::TabElement(m, *pick, page, false) == 560);
  CHECK(mr::TabElement(m, *pick, page, true) == 561);

  // The move list: 20 moves (pages 0..17 and 18..19), wrap on, cursor 0; the pointer aims item 11 on the shown page. The short way over
  // the wrap (UP x 9 through 19, 18: the other page) must not be taken: the walk presses DOWN.
  m.w[obj + mr::kMPadSlot] = 0;
  m.w[mr::kPadTable + 0] = mr::kUp, m.w[mr::kPadTable + 4] = mr::kRight, m.w[mr::kPadTable + 8] = mr::kDown,
  m.w[mr::kPadTable + 12] = mr::kLeft;
  m.w[obj + mr::kMRow] = 0, m.w[obj + mr::kMRows] = 20, m.w[obj + mr::kMRowWrap] = 1, m.w[obj + mr::kMRowOn] = 1;
  m.w[page + 52] = 20, m.w[page + 1320] = 0;
  mr::Want w;
  w.valid = w.click = true;
  w.row = list->adapter->target(mr::Reader::Of(m), *list, obj, -1, 11, false);
  CHECK(w.row == 11);
  bool arrived = false, unreachable = false;
  CHECK(mr::Next(m, *list, obj, w, arrived, unreachable) == mr::kDown);
  CHECK(!arrived && !unreachable);
  // The carousel wraps for real (row k shows item cursor - 2 + k mod count): its short way stays.
  m.w[page] = kPick;
  w.row = pick->adapter->target(mr::Reader::Of(m), *pick, obj, -1, 0, false);  // row 0 = item cursor - 2 = 18
  CHECK(w.row == 18);
  CHECK(mr::Next(m, *pick, obj, w, arrived, unreachable) == mr::kUp);

  if (g_fail) {
    std::printf("mouse_moveset_rules_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_moveset_rules_unit: all passed\n");
  return 0;
}
