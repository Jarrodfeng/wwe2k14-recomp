// S114 MODES2: unit for the 30 Years / Streak rows added by docs\research\s114\MODES2.md (src\mouse_rules\wm30_modes2.h,
// streak_modes2.h and their rows in wm30_streak.inc / streak.inc). Pure: planted guest words, no game, no SDK. kRules already holds
// the rows (the .inc files are included inside it): this unit reads them from kRules.
//   mouse_modes2_unit                 run every case (exit 0 = all pass)
//   mouse_modes2_unit --plant NAME    NAME = no_skip (the era video target ignores the cursor's select card: card group g = first
//                                     + g) | idle_only (the Streak opening page answers the idle key for the cursor's item too):
//                                     the checks must SEE the plant, so it exits 1 (expect-fail)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace wm = wwe2k14::mouse_mixin_page_rules::wm30;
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
  const mr::Reader rd = mr::Reader::Of(e);
  constexpr uint32_t page = 0x40000000u, m = page + 44, X = 0x41000000u, arr = 0x42000000u;

  // Era video cards: 12 videos, the window's first item 3, the cursor on 6 (window place 3, the select card).
  const int vi = RuleNamed("wm30_era_video");
  CHECK(vi >= 0, "wm30_era_video row missing");
  if (vi >= 0) {
    const mr::Rule& r = mr::kRules[vi];
    g_mem.clear();
    put(page, 0x82039D70u), put(page + 264, X), put(X + mr::kLayElems, arr), put(X + mr::kLayElemCount, 939);
    put(m + mr::kMCol, 6), put(m + mr::kMCols, 12), put(m + mr::kMColOn, 1);
    put(page + wm::kVideoFirstShown, 3), put(page + wm::kVideoCount, 12);
    CHECK(mr::Find(e, m) == vi, "era video page not found");
    CHECK(r.col.cur == mr::kMCol && r.row.cur == 0 && r.wheel_pages && r.cells.settled && r.cells.layout_off == 264,
          "era video row: column axis, wheel pages, settled layout +264");
    CHECK(mr::AskShown(e, r, m, true) == 7, "era video shows 7 cells");
    const int want[7] = {3, 4, 5, 7, 8, 9, 6};
    for (int c = 0; c < 7; ++c) {
      const int t = g_plant == "no_skip" && c < 6 ? 3 + c : mr::AskTarget(e, r, m, c, 0, true);
      CHECK(t == want[c], "era video cell %d aims item %d, want %d", c, t, want[c]);
    }
    // The cursor at the window's first place (slot 0): card group 0 is the next item.
    put(m + mr::kMCol, 0), put(page + wm::kVideoFirstShown, 0);
    CHECK(mr::AskTarget(e, r, m, 0, 0, true) == 1 && mr::AskTarget(e, r, m, 6, 0, true) == 0, "slot 0: group 0 = item 1, select = 0");
    // Past the end: no item.
    put(m + mr::kMCol, 11), put(page + wm::kVideoFirstShown, 6);
    CHECK(mr::AskTarget(e, r, m, 5, 0, true) == -1, "a card group past the last video aims nothing");
    // A locked card's video is hidden (+144 set): the cell is its lock plate.
    put(arr + 192u * 377u + 144u, 1);
    CHECK(mr::AskElement(e, r, page, 0, 0) == 357 && mr::AskElement(e, r, page, 1, 0) == 371,
          "card elements %d / %d, want 357 / 371 (group 1 locked)", mr::AskElement(e, r, page, 0, 0), mr::AskElement(e, r, page, 1, 0));
    put(arr + 192u * 479u + 144u, 1);
    CHECK(mr::AskElement(e, r, page, 6, 0) == 473, "a locked select card is its lock plate 473");
    CHECK(mr::AskElement(e, r, page, 7, 0) == -1, "no cell 7");
  }

  // Rule picker: n options centred on label 87.
  const int pi = RuleNamed("wm30_rule_picker");
  CHECK(pi >= 0, "wm30_rule_picker row missing");
  if (pi >= 0) {
    const mr::Rule& r = mr::kRules[pi];
    g_mem.clear();
    put(page, 0x8203A688u), put(page + 68, 3);
    CHECK(mr::Find(e, m) == pi, "rule picker page not found");
    CHECK(mr::AskElement(e, r, page, 0, 0) == 86 && mr::AskElement(e, r, page, 0, 2) == 88, "3 options: labels 86..88");
    put(page + 68, 4);
    CHECK(mr::AskElement(e, r, page, 0, 0) == 85 && mr::AskElement(e, r, page, 0, 3) == 88 && mr::AskElement(e, r, page, 0, 4) == -1,
          "4 options: labels 85..88, no 5th");
    CHECK(r.cells.band_first - r.cells.first == -23, "the highlight bar is 23 below the label");
  }

  // Moment contest: three plates, row k label 141 + 7k on plate 138 + 7k.
  const int ci = RuleNamed("wm30_moment");
  CHECK(ci >= 0, "wm30_moment row missing");
  if (ci >= 0) {
    const mr::Rule& r = mr::kRules[ci];
    g_mem.clear();
    put(page, 0x8203A960u);
    CHECK(mr::Find(e, m) == ci, "moment page not found");
    CHECK(mr::AskElement(e, r, page, 0, 2) == 155 && r.cells.band_first == 138 && r.cells.row_step == 7, "row 2 = 155 on plate 152");
  }

  // The in-game intro card: mixin at page + 136, a click = A (READY).
  const int ii = RuleNamed("wm30_intro_card");
  CHECK(ii >= 0, "wm30_intro_card row missing");
  if (ii >= 0) {
    g_mem.clear();
    put(page, 0x820353E0u);
    CHECK(mr::Find(e, page + 136) == ii && mr::kRules[ii].whole_screen, "intro card: whole-screen row at page + 136");
    CHECK(mr::Find(e, page + 44) != ii, "the intro card row does not take a mixin at + 44");
  }

  // The Streak opening page: 4 items, the cursor's item drawn by its selected key.
  const int si = RuleNamed("streak_movie");
  CHECK(si >= 0, "streak_movie row missing");
  if (si >= 0) {
    const mr::Rule& r = mr::kRules[si];
    g_mem.clear();
    put(page, 0x8203B5F0u), put(page + 80, 2);
    CHECK(mr::Find(e, m) == si, "streak opening page not found");
    CHECK(!r.whole_screen && r.col.cur == mr::kMCol && r.row.cur == 0 && r.cells.remap == mr::kRemapKey, "streak_movie: column row");
    const int el2 = g_plant == "idle_only" ? int(st::kMovieIdle[2]) : st::kMovieMenu.element(rd, r, page, 2, 0);
    CHECK(el2 == 0x1001C, "the cursor's item 2 is key 0x%X, want 0x1001C", el2);
    CHECK(st::kMovieMenu.element(rd, r, page, 0, 0) == 0x10009 && st::kMovieMenu.element(rd, r, page, 3, 0) == 0x1007C, "idle keys");
    CHECK(st::kMovieMenu.element(rd, r, page, 4, 0) == -1, "no 5th item");
  }

  std::printf(g_fail ? "mouse_modes2_unit: %d FAILED\n" : "mouse_modes2_unit: all pass\n", g_fail);
  return g_fail ? 1 : 0;
}
