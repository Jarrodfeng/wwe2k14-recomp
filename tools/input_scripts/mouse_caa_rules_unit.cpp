// wwe2k14 - S114 MS_CAA: host unit for the Create-an-Arena rule rows (src\mouse_rules\caa.h / caa.inc): the arena top's and the
// picker's (categories 1..3) cell -> element rules and the rows' page / gate / adapter. Note: docs\research\s114\MS_CAA.md.
//   pwsh -NoProfile -File tools\input_scripts\build_mouse_caa_rules_unit.ps1 ; .\out\tools\mouse_caa_rules_unit.exe  (exit 0 = pass)
#define WWE2K14_MOUSE_RULES_HOST 1
#include <cstdio>
#include <cstring>
#include <map>

#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace cr = wwe2k14::mouse_mixin_page_rules::caa_rules;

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

static const mr::Rule* RuleNamed(const char* n) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].name && std::strcmp(mr::kRules[i].name, n) == 0) return &mr::kRules[i];
  return nullptr;
}

int main() {
  // The top: item 2 x row + col -> frame 94 + 7 x item; the bottom row (both columns) -> text 90 (sub_8338C778).
  CHECK(cr::TopElement(0, 0) == 94);
  CHECK(cr::TopElement(1, 0) == 101);
  CHECK(cr::TopElement(0, 1) == 108);
  CHECK(cr::TopElement(1, 1) == 115);
  CHECK(cr::TopElement(0, 2) == 90);
  CHECK(cr::TopElement(1, 2) == 90);
  // The picker: base by category + cols x row + col (sub_8338AC00 / sub_8338B548).
  CHECK(cr::PickElement(1, 4, 0, 0) == 211);
  CHECK(cr::PickElement(1, 4, 3, 1) == 218);
  CHECK(cr::PickElement(2, 3, 2, 0) == 280);
  CHECK(cr::PickElement(3, 2, 1, 1) == 298);
  CHECK(cr::PickElement(4, 2, 0, 0) == -1);
  CHECK(cr::PickElement(1, 0, 0, 0) == -1);

  const mr::Rule* top = RuleNamed("caa_top");
  const mr::Rule* pick = RuleNamed("caa_picker_tiles");
  CHECK(top && pick);
  if (top && pick) {
    CHECK(top->page_vt == 0x821B8B68 && top->page_off == 140 && top->cells.settled && top->adapter && !top->gate_states);
    CHECK(pick->page_vt == 0x821B8A28 && pick->page_off == 140 && pick->gate_off == 360 && pick->adapter);
    // Category 0 (the stage grid) stays with src\mouse_caa.h: the row's gate leaves it out.
    CHECK(!(pick->gate_states & 1) && (pick->gate_states & 0xE) == 0xE);
    Mem m;
    const uint32_t page = 0x40000000;
    m.w[page + 360] = 2, m.w[page + 180] = 3;
    const mr::Reader rd = mr::Reader::Of(m);
    CHECK(pick->adapter->element(rd, *pick, page, 1, 0) == 279);
    CHECK(top->adapter->element(rd, *top, page, 1, 1) == 115);
    // S114 review: the bottom row is one item (4) whatever the column, so a pointer on it aims the cursor's own column (no LEFT /
    // RIGHT pressed there); the grid rows aim the pointed column.
    const uint32_t mixin = page + 140;
    m.w[mixin + 36] = 1;
    CHECK(top->adapter->target && top->adapter->target(rd, *top, mixin, 0, 2, true) == 1);
    CHECK(top->adapter->target && top->adapter->target(rd, *top, mixin, 0, 1, true) == 0);
    CHECK(top->adapter->target && top->adapter->target(rd, *top, mixin, 0, 2, false) == 2);
  }
  // The slot list: labels 43 + row, bands 23 + row, only in the list states 2 / 4 (state 3 = the pop-up).
  const mr::Rule* slot = RuleNamed("caa_slot_list");
  CHECK(slot);
  if (slot) {
    CHECK(slot->page_vt == 0x821B8810 && slot->page_off == 140 && slot->gate_off == 32564);
    CHECK(slot->cells.first == 43 && slot->cells.row_step == 1 && slot->cells.band_first == 23 && slot->cells.settled);
    CHECK((slot->gate_states & 0x1F) == 0x14 && slot->col.cur == 0);
  }
  if (g_fail) {
    std::printf("mouse_caa_rules_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_caa_rules_unit: all passed\n");
  return 0;
}
