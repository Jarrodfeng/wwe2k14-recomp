// S114 CASREST: unit for the cas_values rows CASREST adds (src\mouse_rules\cas_values.inc rows cas_abilities_list .. cas_option_list2,
// src\mouse_rules\cas_values_rest.h). Pure: planted guest words in a map, no game, no SDK. Checks, through the real kRules / Find /
// AskElement / ValueNow / ValueRange: which row a page's mode / kind / stage word selects, the row elements each row names, the
// part edit page's run-time base, and the SLIDER overlay's value words.
//   mouse_cas_values_rest_unit                 run every case (exit 0 = all pass)
//   mouse_cas_values_rest_unit --plant no_gate the ABILITIES mode word reads 0 (the gate not read): the checks must SEE it (exit 1)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#define WWE2K14_MOUSE_RULES_HOST 1  // a family header's SDK code is left out of the host unit
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace cr = wwe2k14::cas_values_rest;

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

static std::string g_plant;
static std::map<uint32_t, uint32_t> g_mem;
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }

constexpr uint32_t kAbil = 0x40000000u, kSlider = 0x40010000u, kEdit = 0x40020000u, kOpt4 = 0x40030000u, kOpt = 0x40040000u,
                   kLayers = 0x40050000u;

struct Env {
  uint32_t Rd(uint32_t a) const {
    if (g_plant == "no_gate" && a == kAbil + cr::kAbilityMode) return 0u;
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
};

// The kRules row a filled mixin (page + 28) selects, "" when none.
static std::string Found(Env& e, uint32_t page) {
  const int i = mr::Find(e, page + 28);
  return i < 0 ? std::string() : std::string(mr::kRules[i].name);
}
static const mr::Rule* RuleNamed(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].name && std::strcmp(mr::kRules[i].name, name) == 0) return &mr::kRules[i];
  return nullptr;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  Env e;
  const char* names[] = {"cas_abilities_list", "cas_abilities_grid", "cas_slider_overlay", "cas_edit_layers",
                         "cas_part_edit",      "cas_option_list4",   "cas_option_list3",   "cas_option_list2"};
  for (const char* n : names) CHECK(RuleNamed(n) != nullptr, "row %s is in kRules", n);
  if (g_fail) return 1;

  // ABILITIES: mode 0 = the slot list, 1 = the grid, any other = no row.
  put(kAbil, 0x821C0228u);
  put(kAbil + cr::kAbilityMode, 0);
  CHECK(Found(e, kAbil) == "cas_abilities_list", "ABILITIES mode 0 -> list, got '%s'", Found(e, kAbil).c_str());
  put(kAbil + cr::kAbilityMode, 1);
  CHECK(Found(e, kAbil) == "cas_abilities_grid", "ABILITIES mode 1 -> grid, got '%s'", Found(e, kAbil).c_str());
  put(kAbil + cr::kAbilityMode, 2);
  CHECK(Found(e, kAbil).empty(), "ABILITIES mode 2 -> no row, got '%s'", Found(e, kAbil).c_str());
  const mr::Rule& list = *RuleNamed("cas_abilities_list");
  const mr::Rule& grid = *RuleNamed("cas_abilities_grid");
  CHECK(mr::AskElement(e, list, kAbil, 0, 5) == 2093, "list row 5 = ACCEPT 2093");
  CHECK(mr::AskElement(e, list, kAbil, 0, 5) - list.cells.first + list.cells.band_first == 2076, "list row 5 band = 2076");
  CHECK(mr::AskElement(e, grid, kAbil, 2, 1) == 2135, "grid (col 2, row 1) = 2128 + 5 + 2");
  CHECK(grid.col.cur == mr::kMCol && grid.row.cur == mr::kMRow, "grid walks the mixin's column and row");

  // The SLIDER overlay: every kind but 28; value row k = signed word +1160 + 4k, range [+1232] .. [+1228], number 2035 + k.
  put(kSlider, 0x821BEE28u);
  put(kSlider + cr::kSliderKind, 13);
  CHECK(Found(e, kSlider) == "cas_slider_overlay", "slider kind 13 -> row, got '%s'", Found(e, kSlider).c_str());
  put(kSlider + cr::kSliderKind, 10);
  CHECK(Found(e, kSlider) == "cas_slider_overlay", "slider kind 10 -> row");
  put(kSlider + cr::kSliderKind, 28);
  CHECK(Found(e, kSlider).empty(), "slider kind 28 (record 337) -> no row");
  const mr::Rule& sl = *RuleNamed("cas_slider_overlay");
  put(kSlider + 1160 + 8, uint32_t(-5));
  put(kSlider + 1232, uint32_t(-100));
  put(kSlider + 1228, 100u);
  int v = 0, lo = 0, hi = 0;
  CHECK(mr::ValueNow(e, sl, kSlider, 2, v) && v == -5, "slider row 2 value = -5 (got %d)", v);
  CHECK(mr::ValueRange(e, sl, kSlider, lo, hi) && lo == -100 && hi == 100, "slider range -100 .. 100 (got %d .. %d)", lo, hi);
  CHECK(sl.value.left == 724 && sl.value.right == 725 && sl.adapter && sl.adapter->value_element &&
            sl.adapter->value_element(mr::Reader::Of(e), sl, kSlider, 0, 3, mr::kValuePartRight) == 725,
        "slider row 3 arrows = 724 / 725 (corsor_set1's children)");
  CHECK(mr::IsValueRow(sl, 7) && !mr::IsValueRow(sl, 8), "slider value rows 0..7");
  CHECK(!sl.value.held && sl.col.cur == 0, "slider: press word, no column axis");

  // EDIT LAYERS: label 114 + k, band 97 + k.
  put(kLayers, 0x821BEAE0u);
  CHECK(Found(e, kLayers) == "cas_edit_layers", "EDIT LAYERS -> row");
  const mr::Rule& lay = *RuleNamed("cas_edit_layers");
  CHECK(mr::AskElement(e, lay, kLayers, 0, 2) == 116 && lay.cells.band_first + 2 == 99, "EDIT LAYERS row 2 = 116 / band 99");

  // The part edit page: only in stage 0; row k = [S + 1108] + k, none while the base is 0.
  put(kEdit, 0x821C1580u);
  put(kEdit + cr::kEditStage, 0);
  CHECK(Found(e, kEdit) == "cas_part_edit", "part edit stage 0 -> row");
  put(kEdit + cr::kEditStage, 3);
  CHECK(Found(e, kEdit).empty(), "part edit stage 3 -> no row");
  const mr::Rule& ed = *RuleNamed("cas_part_edit");
  CHECK(mr::AskElement(e, ed, kEdit, 0, 3) == -1, "part edit row with base 0 = none");
  put(kEdit + cr::kEditRowBase, 6436);
  CHECK(mr::AskElement(e, ed, kEdit, 0, 3) == 6439, "part edit row 3 = [S+1108] + 3");

  // The option pages: 26054 = 2656 + k; 26056 = 2662 + k (kind 0) / 2667 + k (kind 1).
  put(kOpt4, 0x821BDE98u);
  CHECK(Found(e, kOpt4) == "cas_option_list4", "26054 -> row");
  CHECK(mr::AskElement(e, *RuleNamed("cas_option_list4"), kOpt4, 0, 3) == 2659, "26054 row 3 = 2659");
  put(kOpt, 0x821BE028u);
  put(kOpt + cr::kOptionKind, 0);
  CHECK(Found(e, kOpt) == "cas_option_list3", "26056 kind 0 -> three-row list");
  CHECK(mr::AskElement(e, *RuleNamed("cas_option_list3"), kOpt, 0, 2) == 2664, "26056 kind 0 row 2 = 2664");
  put(kOpt + cr::kOptionKind, 1);
  CHECK(Found(e, kOpt) == "cas_option_list2", "26056 kind 1 -> two-row list");
  CHECK(mr::AskElement(e, *RuleNamed("cas_option_list2"), kOpt, 0, 1) == 2668, "26056 kind 1 row 1 = 2668");
  put(kOpt + cr::kOptionKind, 2);
  CHECK(Found(e, kOpt).empty(), "26056 kind 2 -> no row");

  std::printf("%s (%d failed)%s\n", g_fail ? "FAIL" : "PASS", g_fail, g_plant.empty() ? "" : (" plant " + g_plant).c_str());
  return g_fail ? 1 : 0;
}
