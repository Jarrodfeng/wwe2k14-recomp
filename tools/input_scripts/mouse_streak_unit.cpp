// S114 MS_STREAK: unit for the Streak family's rows (src/mouse_rules/streak.inc) and adapters (src/mouse_rules/streak.h).
// Pure: planted guest words in a map, no game, no SDK. kRules already holds the streak rows (the .inc is included inside it):
// this unit reads them from kRules, never includes the .inc a second time.
//   mouse_streak_unit                    run every case (exit 0 = all pass)
//   mouse_streak_unit --plant NAME       NAME = no_remap (the victims element answer ignores the layout's id remap: the key is
//                                        returned as the element) | window_ignored (the victims target is the row, not the
//                                        window's first item + row): the checks must SEE the plant, so it exits 1 (expect-fail)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace st = wwe2k14::mouse_rules_streak;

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
struct UnitEnv {
  uint32_t Rd(uint32_t a) const {
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
};

static const mr::Rule* Row(const char* n) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, n) == 0) return &mr::kRules[i];
  return nullptr;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];

  const mr::Rule* VL = Row("streak_victims_list");
  const mr::Rule* VD = Row("streak_victims_detail");
  const mr::Rule* LB = Row("streak_leaderboard");
  // S114 MODES2: streak_movie is a column row now (tools\input_scripts\mouse_modes2_unit.cpp checks it).
  const char* whole[] = {"streak_result", "streak_menu_a", "streak_menu_b"};
  const uint32_t whole_vt[] = {0x8203ADA0u, 0x8203B2C0u, 0x8203B468u};
  CHECK(VL && VD && LB, "a streak row is missing");
  if (!VL || !VD || !LB) return 1;

  // The rows' own facts (each [C] in docs\research\s114\MS_STREAK.md).
  CHECK(VL->page_vt == 0x8203AF50u && VL->page_off == 44 && VL->row.cur == mr::kMRow && VL->col.cur == 0 && VL->gate_off == 1456 &&
            VL->gate_states == 1ull && VL->cells.layout_off == 264 && VL->cells.settled && VL->adapter == &st::kVictimsList,
        "victims list row");
  CHECK(VD->page_vt == 0x8203AF50u && VD->gate_off == 1456 && VD->gate_states == 2ull && VD->cells.first < 0 &&
            VD->adapter == &st::kScrollOnly,
        "victims detail row");
  CHECK(LB->page_vt == 0x8203B150u && LB->page_off == 44 && LB->row.cur == mr::kMRow && LB->cells.first < 0 && LB->adapter == &st::kScrollOnly,
        "leaderboard row");
  for (int k = 0; k < 3; ++k) {
    const mr::Rule* w = Row(whole[k]);
    CHECK(w && w->whole_screen && w->page_vt == whole_vt[k] && w->page_off == 44, "%s: whole-screen row", whole[k]);
  }

  // The victims list: a window of 8 rows from the first shown item [page+1468]; the pointed row means first + row.
  const uint32_t page = 0x50000000u, obj = page + 44, X = 0x51000000u, M = 0x52000000u, arr = 0x53000000u;
  put(page, 0x8203AF50u), put(page + 264, X), put(page + 1468, 5), put(obj + mr::kMRows, 14);
  UnitEnv e;
  const mr::Reader rd = mr::Reader::Of(e);
  const int t = st::kVictimsList.target(rd, *VL, obj, 0, 3, false);
  CHECK((g_plant == "window_ignored" ? 3 : t) == 8, "victims target %d (want first 5 + row 3 = 8)", t);
  CHECK(st::kVictimsList.shown(rd, *VL, obj, false) == 8, "victims shown %d (want 8 of 14)", st::kVictimsList.shown(rd, *VL, obj, false));
  put(obj + mr::kMRows, 3);
  CHECK(st::kVictimsList.shown(rd, *VL, obj, false) == 3, "victims shown with 3 items %d", st::kVictimsList.shown(rd, *VL, obj, false));
  // The layout's id remap (sub_82411690: 8-byte {key, index} records at [M], count [M+8], used while [X+40] and [X+48] are set).
  put(X + 40, 1), put(X + 48, M), put(M, arr), put(M + 8, 3);
  put(arr + 0, 0x150099u), put(arr + 4, 2);
  put(arr + 8, 0x15000Eu), put(arr + 12, 41);  // row 3's name key
  put(arr + 16, 0x15001Au), put(arr + 20, 47);  // row 7's name key (not the run's next key)
  const int el3 = g_plant == "no_remap" ? 0x15000E : st::kVictimsList.element(rd, *VL, page, 0, 3);
  CHECK(el3 == 41, "victims row 3 element %d (want 41 from the remap)", el3);
  CHECK(st::kVictimsList.element(rd, *VL, page, 0, 7) == 47, "victims row 7 element (key 0x15001A)");
  CHECK(st::kVictimsList.element(rd, *VL, page, 0, 0) == -1, "a key absent from the remap is no element");
  CHECK(st::kVictimsList.element(rd, *VL, 0, 0, 3) == -1, "no page: no element");
  CHECK(st::kVictimsList.element(rd, *VL, page, 0, 8) == -1, "row 8 is past the window");
  put(X + 40, 0);
  CHECK(st::kVictimsList.element(rd, *VL, page, 0, 3) == -1, "no remap: a key is no element index");

  // The scroll-only pages: one row shown, so the core's wheel takes the page while the count is 2 or more.
  CHECK(st::kScrollOnly.shown(rd, *LB, obj, false) == 1, "scroll-only shown");

  // The gates: the list (state 0) and the detail (state 1) never hold together.
  put(page + 1456, 0);
  CHECK(mr::GateOpen(e, *VL, page) && !mr::GateOpen(e, *VD, page), "state 0 = the list");
  put(page + 1456, 1);
  CHECK(!mr::GateOpen(e, *VL, page) && mr::GateOpen(e, *VD, page), "state 1 = the detail");

  std::printf(g_fail ? "mouse_streak_unit: %d FAILED\n" : "mouse_streak_unit: all pass\n", g_fail);
  return g_fail ? 1 : 0;
}
