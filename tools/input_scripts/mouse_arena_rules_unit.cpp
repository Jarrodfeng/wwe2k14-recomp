// wwe2k14 - S114 ARENA: host unit for the family `arena` rows (src\mouse_rules\arena.inc): the Create-an-Arena part placement
// preview (page vt 0x821B83A0, mixin +140 vt 0x821B82C8) is ONE whole-screen cell: a click anywhere = its A (mixin slot 22 sets
// page+360, the arena controller places the part when the 15 previews are up). Note: docs\research\s114\ARENA.md.
//   pwsh -NoProfile -File tools\input_scripts\build_mouse_arena_rules_unit.ps1 ; .\out\tools\mouse_arena_rules_unit.exe  (exit 0 = pass)
#define WWE2K14_MOUSE_RULES_HOST 1
#include <cstdio>
#include <cstring>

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

static const mr::Rule* RuleNamed(const char* n) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].name && std::strcmp(mr::kRules[i].name, n) == 0) return &mr::kRules[i];
  return nullptr;
}

// The part placement row as the game reads it: page 0x821B83A0 with its mixin at +140, the pad table's bits, no cells, no gate, no
// walk (whole_screen), and none of the flags that would add cells or presses.
static bool PlacementRowOk(const mr::Rule& r) {
  return r.hook == mr::Hook::MixinFill && r.page_vt == 0x821B83A0 && r.page_off == 140 && r.pad_table && r.whole_screen &&
         !r.accept_elsewhere && !r.cells.settled && r.gate_states == 0 && r.adapter == nullptr && !r.edge_paging &&
         !r.held_walk && !r.wheel_pages && !r.held_press;
}

int main() {
  const mr::Rule* pl = RuleNamed("caa_part_placement");
  CHECK(pl != nullptr);
  if (pl) {
    CHECK(PlacementRowOk(*pl));
    // Planted faults: each must be refused by the same check (seen failing = the check can fail).
    mr::Rule bad = *pl;
    bad.page_off = 28;  // the arena host's mixin offset, not the placement's
    CHECK(!PlacementRowOk(bad));
    bad = *pl;
    bad.whole_screen = false;  // a cell walk on a screen with no cells
    CHECK(!PlacementRowOk(bad));
    bad = *pl;
    bad.page_vt = 0x821B84E0;  // the colour pick (unit 25728), not this screen
    CHECK(!PlacementRowOk(bad));
  }
  // One rule per page: no other row claims the placement page (it would split the click).
  int n = 0;
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].page_vt == 0x821B83A0) ++n;
  CHECK(n == 1);

  if (g_fail) {
    std::printf("mouse_arena_rules_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_arena_rules_unit: all passed (%d rules)\n", mr::kRuleCount);
  return 0;
}
