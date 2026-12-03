// S114 MS_CAS_GRIDS_B: the cas_grids_b family's rows and adapters (src\mouse_rules\cas_grids_b.h / .inc) on planted guest words.
// Compile only: no game, no SDK.   pwsh -NoProfile -File tools\input_scripts\build_mouse_cas_grids_b_unit.ps1
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;

static std::map<uint32_t, uint32_t> g_mem;
struct FakeEnv {
  uint32_t Rd(uint32_t a) const {
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
};

static int g_fail = 0;
static void Check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL %s\n", what);
    ++g_fail;
  }
}

static const mr::Rule* Find(const char* name) {
  for (const mr::Rule& r : mr::kRules)
    if (r.name && std::strcmp(r.name, name) == 0) return &r;
  return nullptr;
}

int main() {
  FakeEnv env;
  const mr::Reader rd = mr::Reader::Of(env);

  // The template page (code 1008): the CAS list's row draw, row k = bar [P+948] + k (cas_grids' adapter).
  {
    const mr::Rule* r = Find("cas_template_page");
    Check(r != nullptr, "cas_template_page");
    if (r) {
      Check(r->page_vt == 0x821BB5E0 && r->page_off == 28 && r->cells.layout_off == 656 && r->cells.settled, "template page shape");
      Check(r->col.cur == 0, "template page: rows only");
      const uint32_t P = 0x40001000;
      g_mem[P + 948] = 97;
      Check(r->adapter && r->adapter->element && r->adapter->element(rd, *r, P, 0, 3) == 100, "template row 3 = bar base + 3");
    }
  }

  // The 3-column choice grid (unit 26175, page 0x821C1D50): mode word [P+6752] 0 = 2 x 3 from 2467, 1 = 4 x 3 from 2481.
  {
    const mr::Rule* r = Find("cas_choice_grid");
    Check(r != nullptr, "cas_choice_grid");
    if (r && r->adapter && r->adapter->element) {
      const uint32_t G = 0x40002000;
      Check(r->page_vt == 0x821C1D50 && r->page_off == 28 && r->col.cur == mr::kMCol && r->cells.layout_off == 656, "grid shape");
      g_mem[G + 6752] = 0;
      Check(r->adapter->element(rd, *r, G, 0, 0) == 2467 && r->adapter->element(rd, *r, G, 2, 1) == 2472, "mode 0 cells");
      Check(r->adapter->element(rd, *r, G, 0, 2) == -1 && r->adapter->element(rd, *r, G, 3, 0) == -1, "mode 0: 2 rows, 3 columns");
      g_mem[G + 6752] = 1;
      Check(r->adapter->element(rd, *r, G, 0, 0) == 2481 && r->adapter->element(rd, *r, G, 2, 3) == 2492, "mode 1 cells");
      Check(r->adapter->element(rd, *r, G, 1, 4) == -1, "mode 1: 4 rows");
    }
  }

  // The CAS colour page's rows (unit 26136, page 0x821C1048): row k = element 97 + k of the layout +656.
  {
    const mr::Rule* r = Find("cas_colour_rows");
    Check(r != nullptr, "cas_colour_rows");
    if (r)
      Check(r->page_vt == 0x821C1048 && r->page_off == 28 && r->cells.layout_off == 656 && r->cells.first == 97 &&
                r->cells.row_step == 1 && r->cells.settled && r->col.cur == 0 && !r->adapter,
            "colour rows shape");
  }

  if (g_fail) {
    std::printf("mouse_cas_grids_b_unit: %d failure(s)\n", g_fail);
    return 1;
  }
  std::printf("mouse_cas_grids_b_unit: all checks passed\n");
  return 0;
}
