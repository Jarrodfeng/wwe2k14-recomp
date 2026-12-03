// S114 WM30REST: unit for the wm30_b rows (docs\research\s114\WM30REST.md; src\mouse_rules\wm30_b.h / wm30_b.inc): the 30 Years
// options page, the Moment contest's rules text and the 30 Years notice pop-up. Pure: planted guest words, no game, no SDK. kRules
// already holds the rows (the .inc files are included inside it): this unit reads them from kRules.
//   mouse_wm30_b_unit                 run every case (exit 0 = all pass)
//   mouse_wm30_b_unit --plant NAME    NAME = gauge_as_text (rows 7..11 joined to value texts 25 + r, not the tracks 40 + r) |
//                                     no_value_rows (the options rows taken as no value rows): the checks must SEE the plant, so it
//                                     exits 1 (expect-fail)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace wb = wwe2k14::mouse_mixin_page_rules::wm30b;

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
struct Env {
  uint32_t Rd(uint32_t a) const {
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
};

static int RuleNamed(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  Env e;
  constexpr uint32_t page = 0x40000000u, m = page + 44;

  // The options page: 12 rows; row r's cell is its name 13 + r joined (Adapter::join) with its value: the text 25 + r (rows 0..6) or
  // the gauge track beta|_sound0k 40 + r (rows 7..11, at the fill's full size). S114 ARROWS: rows 0..6's arrows are 65 + 2r / 66 + 2r
  // (CursorSet0(r + 1)'s children), rows 7..11's track is their bar (value word page + 348 + 4r, 0..10). Jarrod (S114 WM30REST
  // review): a click never presses A (no accept_elsewhere). The draw passes every number through sub_823BF6B8, so the rule's numbers
  // are keys (kRemapKey: the index itself when the layout has no id remap).
  const int oi = RuleNamed("wm30_options");
  CHECK(oi >= 0, "wm30_options row missing");
  if (oi >= 0) {
    const mr::Rule& r = mr::kRules[oi];
    g_mem.clear();
    put(page, 0x820398F8u), put(m + mr::kMRows, 12), put(m + mr::kMRowWrap, 1), put(m + mr::kMRowOn, 1);
    CHECK(mr::Find(e, m) == oi, "options page not found");
    CHECK(r.row.cur == mr::kMRow && r.col.cur == 0 && r.cells.settled && r.cells.layout_off == 264 && !r.accept_elsewhere &&
              !r.whole_screen && r.cells.remap == mr::kRemapKey,
          "options: row axis, settled layout +264 by keys, a click on no value is no A");
    CHECK(mr::AskCount(e, r, m, false) == 12, "options count %d, want 12", mr::AskCount(e, r, m, false));
    const int value_el[12] = {25, 26, 27, 28, 29, 30, 31, 47, 48, 49, 50, 51};
    const mr::Reader rdr = mr::Reader::Of(e);
    for (int k = 0; k < 12; ++k) {
      const int el = mr::AskElement(e, r, page, 0, k);
      CHECK(el == 13 + k, "options row %d is element %d, want its name %d", k, el, 13 + k);
      const int jn = g_plant == "gauge_as_text" ? 25 + k : r.adapter && r.adapter->join ? r.adapter->join(rdr, r, page, 0, k) : -1;
      CHECK(jn == value_el[k], "options row %d joins element %d, want %d", k, jn, value_el[k]);
      const bool vr = g_plant == "no_value_rows" ? false : mr::IsValueRow(r, k);
      CHECK(vr, "options row %d is not a value row", k);
      const auto part = [&](int p) { return r.adapter && r.adapter->value_element ? r.adapter->value_element(rdr, r, page, 0, k, p) : -2; };
      if (k < 7)
        CHECK(part(mr::kValuePartBar) == -1 && part(mr::kValuePartLeft) == 65 + 2 * k && part(mr::kValuePartRight) == 66 + 2 * k,
              "row %d: arrows %d / %d, bar %d (want 65 + 2r / 66 + 2r, none)", k, part(mr::kValuePartLeft), part(mr::kValuePartRight),
              part(mr::kValuePartBar));
      else
        CHECK(part(mr::kValuePartBar) == 40 + k && part(mr::kValuePartLeft) == -1 && part(mr::kValuePartRight) == -1,
              "row %d: bar %d (want the track %d), no arrows", k, part(mr::kValuePartBar), 40 + k);
    }
    CHECK(mr::AskElement(e, r, page, 0, 12) == -1 && mr::AskElement(e, r, page, 0, -1) == -1, "no row 12 / -1");
    CHECK(!mr::IsValueRow(r, 12) && r.value.bar >= 0 && r.value.word == 348 && r.value.word_step == 4 && r.value.size == 4 &&
              r.value.min == 0 && r.value.max == 10,
          "volume bars: word page + 348 + 4r, 0..10");
  }

  // The Moment contest's rules text: the row is the scroll, one row shown, a click = A.
  const int mi = RuleNamed("wm30_moment_rules");
  CHECK(mi >= 0, "wm30_moment_rules row missing");
  if (mi >= 0) {
    const mr::Rule& r = mr::kRules[mi];
    g_mem.clear();
    put(page, 0x8203AAC0u), put(m + mr::kMRows, 20), put(m + mr::kMRowOn, 1);
    CHECK(mr::Find(e, m) == mi, "moment rules page not found");
    CHECK(r.whole_screen && r.row.cur == mr::kMRow && mr::AskShown(e, r, m, false) == 1 && mr::AskCount(e, r, m, false) == 20,
          "moment rules: whole screen, one row shown of 20 (the wheel scrolls)");
  }

  // The notice pop-up: a click = A.
  const int ni = RuleNamed("wm30_notice");
  CHECK(ni >= 0, "wm30_notice row missing");
  if (ni >= 0) {
    g_mem.clear();
    put(page, 0x820389D8u);
    CHECK(mr::Find(e, m) == ni && mr::kRules[ni].whole_screen, "notice: whole-screen row at page + 44");
    CHECK(mr::Find(e, page + 28) != ni, "the notice row does not take an object at + 28");
  }

  std::printf(g_fail ? "mouse_wm30_b_unit: %d FAILED\n" : "mouse_wm30_b_unit: all pass\n", g_fail);
  return g_fail ? 1 : 0;
}
