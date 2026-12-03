// S114 MS_CAS_GRIDS: the cas_grids family's rows and adapters (src\mouse_rules\cas_grids.h / .inc) on planted guest words.
// Compile only: no game, no SDK.   pwsh -NoProfile -File tools\input_scripts\build_mouse_cas_grids_unit.ps1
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

  // The CAS list subclasses: row k = bar element [P+948] + k.
  const uint32_t P = 0x40001000;
  g_mem[P + 948] = 97;
  for (const char* n : {"cas_item_page", "cas_preset_page", "cas_attire_tab"}) {
    const mr::Rule* r = Find(n);
    Check(r != nullptr, n);
    if (!r) continue;
    Check(r->page_off == 28 && r->cells.layout_off == 656 && r->cells.settled && r->cells.first >= 0, "list row shape");
    Check(r->adapter && r->adapter->element, "list adapter");
    if (r->adapter && r->adapter->element) {
      Check(r->adapter->element(rd, *r, P, 0, 0) == 97, "list row 0 = bar base");
      Check(r->adapter->element(rd, *r, P, 0, 5) == 102, "list row 5 = bar base + 5");
    }
  }
  Check(Find("cas_item_page") && Find("cas_item_page")->page_vt == 0x821BBBA0, "item page vtable");
  Check(Find("cas_preset_page") && Find("cas_preset_page")->page_vt == 0x821BB9B8, "preset page vtable");
  Check(Find("cas_attire_tab") && Find("cas_attire_tab")->page_vt == 0x821BE1B8, "attire tab vtable");
  // A page whose bar base is not set yet (0: the base ctor's value) has no cell.
  {
    const mr::Rule* r = Find("cas_item_page");
    if (r && r->adapter && r->adapter->element) Check(r->adapter->element(rd, *r, 0x40002000, 0, 0) == -1, "no bar base = no cell");
  }

  // The superstar slot page: elements 2624 + row, 10 rows, layout +656.
  {
    const mr::Rule* r = Find("cas_superstar_slots");
    Check(r != nullptr, "cas_superstar_slots");
    if (r) {
      Check(r->page_vt == 0x821BB0B0 && r->page_off == 28 && r->cells.layout_off == 656 && r->cells.first == 2624 && r->cells.row_step == 1,
            "slot page shape");
      Check(r->col.cur == 0, "slot page: LEFT / RIGHT (the page turn) is not walked");
    }
  }

  // The finisher's 16-slot picker: slot k's element = [P+424+4k], layout +396.
  {
    const mr::Rule* r = Find("finisher_slot_picker");
    Check(r != nullptr, "finisher_slot_picker");
    if (r && r->adapter && r->adapter->element) {
      const uint32_t Q = 0x40003000;
      g_mem[Q + 424] = 300, g_mem[Q + 424 + 4 * 15] = 315;
      Check(r->page_vt == 0x82004318 && r->cells.layout_off == 396 && r->cells.settled, "picker shape");
      Check(r->adapter->element(rd, *r, Q, 0, 0) == 300 && r->adapter->element(rd, *r, Q, 0, 15) == 315, "picker slot elements");
      Check(r->adapter->element(rd, *r, Q, 0, 16) == -1 && r->adapter->element(rd, *r, Q, 0, 3) == -1, "picker: past 16 / unset = no cell");
    }
  }

  // Threads CROWD SIGNS: row 0 = 932 + c (c < 4), row 1 = ACCEPT 936 at column 0 only; ACCEPT's column target = the cursor's.
  {
    const mr::Rule* r = Find("threads_crowd_signs");
    Check(r != nullptr, "threads_crowd_signs");
    if (r && r->adapter && r->adapter->element && r->adapter->target) {
      const uint32_t S = 0x40004000;
      Check(r->page_vt == 0x821BDC80 && r->page_off == 28 && r->col.cur == mr::kMCol, "signs shape");
      Check(r->adapter->element(rd, *r, S, 0, 0) == 932 && r->adapter->element(rd, *r, S, 3, 0) == 935, "sign slots");
      Check(r->adapter->element(rd, *r, S, 4, 0) == -1, "no fifth slot");
      Check(r->adapter->element(rd, *r, S, 0, 1) == 936 && r->adapter->element(rd, *r, S, 2, 1) == -1, "ACCEPT one cell");
      g_mem[S + 28 + mr::kMCol] = 2;
      Check(r->adapter->target(rd, *r, S + 28, 0, 1, true) == 2, "ACCEPT keeps the cursor column");
      Check(r->adapter->target(rd, *r, S + 28, 3, 0, true) == 3 && r->adapter->target(rd, *r, S + 28, 3, 1, false) == 1, "slot targets");
    }
  }

  if (g_fail) {
    std::printf("mouse_cas_grids_unit: %d failure(s)\n", g_fail);
    return 1;
  }
  std::printf("mouse_cas_grids_unit: all checks passed\n");
  return 0;
}
