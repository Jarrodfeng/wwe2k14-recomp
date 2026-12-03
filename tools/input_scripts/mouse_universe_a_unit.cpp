// S114 MS_UNIVERSE_A: unit for the universe_a family's rows (src\mouse_rules\universe_a.h / .inc): the Universe hub's tab list
// (universe_hub_tabs) and the Universe settings page (universe_settings). Pure: planted guest words, no game, no SDK. The generic walk
// (hover / click / value arrows) is the core's and is checked by mouse_mixin_page_unit; this unit checks the family's own facts: the
// rows are in kRules and found by their page, the layouts are read where the game reads them, the element adapters name the game's
// elements, and the settings row's value cells are the ON / OFF boxes of rows 0..3 only.
//   mouse_universe_a_unit    (exit 0 = all pass)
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

static int RuleIndex(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}

int main() {
  Env e;
  // ---- The hub's tab list.
  const int hi = RuleIndex("universe_hub_tabs");
  CHECK(hi >= 0, "universe_hub_tabs row missing");
  if (hi >= 0) {
    const mr::Rule& H = mr::kRules[hi];
    CHECK(H.page_vt == 0x8203EA80u && H.page_off == 28 && H.row.cur == 1172 && H.row.fixed == 5 && H.row.wrap_fixed &&
              H.row.on_off == mr::kMRowOn && H.col.cur == 0 && H.pad_table && H.cells.settled,
          "universe_hub_tabs row words");
    const uint32_t page = 0x40000000u, obj = page + 28;
    g_mem.clear();
    put(page, 0x8203EA80u);
    CHECK(mr::Find(e, obj) == hi, "universe_hub_tabs not found by its page (%d)", mr::Find(e, obj));
    put(0x839294B4u, 0x50000000u), put(0x50000000u + 72, 0x51000000u);
    CHECK(mr::LayoutOf(e, H, page) == 0x51000000u, "hub layout %08x, want [[0x839294B4] + 72]", mr::LayoutOf(e, H, page));
    const int want[5] = {9, 10, 11, 12, 14};
    for (int k = 0; k < 5; ++k)
      CHECK(mr::AskElement(e, H, page, 0, k) == want[k], "hub tab %d element %d, want %d", k, mr::AskElement(e, H, page, 0, k), want[k]);
    CHECK(mr::AskElement(e, H, page, 0, 5) == -1 && mr::AskElement(e, H, page, 1, 0) == -1, "hub tabs: a cell past the five");
    put(obj + 1172, 3);
    CHECK(mr::AskCursor(e, H, obj, false) == 3 && mr::AskCount(e, H, obj, false) == 5, "hub tab cursor / count");
    CHECK(!mr::HasValue(H), "hub tabs have no value cells");
  }
  // ---- The settings page.
  const int si = RuleIndex("universe_settings");
  CHECK(si >= 0, "universe_settings row missing");
  if (si >= 0) {
    const mr::Rule& S = mr::kRules[si];
    CHECK(S.page_vt == 0x82041718u && S.page_off == 28 && S.row.cur == mr::kMRow && S.row.count_off == mr::kMRows &&
              S.col.cur == 0 && S.pad_table && S.cells.settled && S.cells.layout_off == 288,
          "universe_settings row words");
    const uint32_t page = 0x42000000u, obj = page + 28;
    g_mem.clear();
    put(page, 0x82041718u);
    CHECK(mr::Find(e, obj) == si, "universe_settings not found by its page (%d)", mr::Find(e, obj));
    put(page + 288, 0x52000000u);
    CHECK(mr::LayoutOf(e, S, page) == 0x52000000u, "settings layout %08x, want [page + 288]", mr::LayoutOf(e, S, page));
    for (int k = 0; k < 4; ++k)
      CHECK(mr::AskElement(e, S, page, 0, k) == 34 + k, "settings row %d element %d, want %d", k, mr::AskElement(e, S, page, 0, k), 34 + k);
    // Row 4 has no ON / OFF box: 34 + 4 = 38 is row 0's highlight bar, which must never stand for row 4.
    CHECK(mr::AskElement(e, S, page, 0, 4) == -1, "settings row 4 element %d, want -1", mr::AskElement(e, S, page, 0, 4));
    CHECK(S.value.left == 59 && S.value.right == 60 && S.value.arrow_step == 0 && S.value.bar < 0 && S.value.rows == 0xFu,
          "settings value cells: arrows %d / %d rows %llx (OPTIONS_corsor's children)", S.value.left, S.value.right,
          (unsigned long long)S.value.rows);
  }
  if (g_fail) {
    std::printf("mouse_universe_a_unit: %d FAIL\n", g_fail);
    return 1;
  }
  std::printf("mouse_universe_a_unit: all pass\n");
  return 0;
}
