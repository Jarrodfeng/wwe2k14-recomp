// S114 MS_TITLES: unit for the titles family's rows (src\mouse_rules\titles.h / titles.inc): the championship select panel (vt
// 0x820386B0, unit 9710). Pure: planted guest words, no game, no SDK. The game's move is modelled as the panel runs it: the shared
// mixin move (sub_823BC968: row +20 of +24, wrap +28) then the panel's post-move (sub_82863E50: at row 0 / row 12 with more than 13
// titles the window +25248 scrolls one title; past the ends it wraps; with fewer than 13 titles DOWN at the last row stays there).
//   mouse_titles_unit                  run every case (exit 0 = all pass)
//   mouse_titles_unit --plant NAME     NAME = no_scroll (the adapter's target ignores the window: target = row) | wrap_on (the rule
//                                      reads the wrap word +28: the short way over the bottom, which the panel does not take with
//                                      fewer than 13 titles): the checks must SEE the plant, so it exits 1 (prove: expect-fail)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace tr = wwe2k14::mouse_mixin_page_rules::titles_rules;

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
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }

static int g_target_calls = 0;
static int PlantTarget(mr::Reader r, const mr::Rule& rule, uint32_t obj, int col, int row, bool col_axis) {
  ++g_target_calls;
  if (g_plant == "no_scroll") return col_axis ? col : row;
  return tr::SelectTarget(r, rule, obj, col, row, col_axis);
}
static const mr::Adapter kPlantAdapter{&tr::SelectCursor, &tr::SelectCount, &tr::SelectShown, &PlantTarget, nullptr};

struct Env {
  uint32_t Rd(uint32_t a) const { return rd(a); }
};
// An Env with one 10-unit-tall box per screen row (row k at y = 10k .. 10k + 10), for CellAt.
struct RowsEnv {
  uint32_t Rd(uint32_t a) const { return rd(a); }
  mr::Box CellBox(const mr::Rule&, uint32_t, uint32_t, int, int row) const {
    return mr::Box{0.f, 10.f * float(row), 100.f, 10.f * float(row) + 10.f, true};
  }
};

constexpr uint32_t kObj = 0x40000000;

static void Plant(int total, int scroll, int cur) {
  g_mem.clear();
  put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
  put(kObj, tr::kSelectVt);
  put(kObj + mr::kMPadSlot, 0);
  put(kObj + mr::kMRow, uint32_t(cur));
  put(kObj + mr::kMRows, uint32_t(total < 13 ? total : 13));  // sub_828640E8 +594: min(titles, 13)
  put(kObj + mr::kMRowWrap, 1);                                // sub_828640E8 +5A0
  put(kObj + mr::kMRowOn, 1);                                  // sub_828640E8 +5A8
  put(kObj + tr::kSelectTitles, uint32_t(total));
  put(kObj + tr::kSelectScroll, uint32_t(scroll));
}

// sub_823BC968 then sub_82863E50 for one UP / DOWN press.
static void GameMove(uint32_t bits) {
  const int n = int(rd(kObj + mr::kMRows)), total = int(rd(kObj + tr::kSelectTitles));
  const int prev = int(rd(kObj + mr::kMRow));
  int cur = prev, scroll = int(rd(kObj + tr::kSelectScroll));
  if (bits & mr::kUp) {
    cur = cur - 1 < 0 ? n - 1 : cur - 1;
    if (prev == 0 && total > 13) {
      if (--scroll < 0) scroll = total - 13;  // wraps to the last title (row stays the wrapped 12)
      else cur = 0;
    }
  } else if (bits & mr::kDown) {
    cur = cur + 1 >= n ? 0 : cur + 1;
    if (prev == 12 && total > 13) {
      if (++scroll > total - 13) scroll = 0;  // wraps to the first title (row stays the wrapped 0)
      else cur = 12;
    } else if (prev != 12 && cur == 0 && total < 13) {
      cur = total - 1;  // sub_82863E50 +114..+124: DOWN at the last of fewer than 13 titles stays there
    }
  }
  put(kObj + mr::kMRow, uint32_t(cur));
  put(kObj + tr::kSelectScroll, uint32_t(scroll));
}

// Walk to the title `want` by Next, one press per fill, as the stepper does; returns presses (-1 = never arrived).
static int WalkTo(const mr::Rule& r, int want) {
  Env e;
  mr::Want w;
  w.valid = true, w.row = want;
  for (int f = 0; f < 64; ++f) {
    bool arrived = false, unreachable = false;
    const uint32_t bits = mr::Next(e, r, kObj, w, arrived, unreachable);
    if (unreachable) return -1;
    if (arrived) return f;
    GameMove(bits);
  }
  return -1;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];

  Env e;
  // The rule is found by the panel's own vtable at the filled object (page_off 0).
  Plant(20, 0, 0);
  const int ri = mr::Find(e, kObj);
  CHECK(ri >= 0 && std::strcmp(mr::kRules[ri].name, "title_select") == 0, "title_select row not found (got %d)", ri);
  if (ri < 0) return 1;
  mr::Rule r = mr::kRules[ri];
  r.adapter = &kPlantAdapter;
  if (g_plant == "wrap_on") r.row.wrap_off = mr::kMRowWrap;

  // The rule's own facts.
  CHECK(r.page_off == 0 && r.cells.first == 70 && r.cells.band_first == 55 && r.cells.layout_off == 120 &&
            r.cells.layout_global == 0x839294B4u && r.cells.lb_element == 19 && r.cells.rb_element == 20 && r.cells.settled,
        "title_select cells differ from BESL DrawBeltSelect (labels 70 + k, bands 55 + k, LB 19 / RB 20)");

  // 20 titles, window from title 5: row 2 on screen is title 7; 13 rows shown of 20 (so the wheel scrolls).
  Plant(20, 5, 0);
  CHECK(mr::AskShown(e, r, kObj, false) == 13 && mr::AskCount(e, r, kObj, false) == 20, "shown / count not 13 / 20");
  mr::Cell c = mr::Aim(e, r, kObj, mr::Cell{0, 2, true});
  CHECK(c.ok && c.row == 7, "row 2 under window 5 aims title %d, want 7", c.row);
  CHECK(mr::AskCursor(e, r, kObj, false) == 5, "cursor not scroll + row");

  // From the last title (window 7, row 12) to title 0: nineteen UPs through the scrolling window, never over the wrap.
  Plant(20, 7, 12);
  int n = WalkTo(r, 0);
  CHECK(n == 19 && rd(kObj + tr::kSelectScroll) == 0 && rd(kObj + mr::kMRow) == 0, "walk 19 -> 0 took %d (scroll %u row %u)", n,
        rd(kObj + tr::kSelectScroll), rd(kObj + mr::kMRow));

  // From title 2 to title 18 (rows scroll down): sixteen DOWNs.
  Plant(20, 0, 2);
  n = WalkTo(r, 18);
  CHECK(n == 16 && rd(kObj + tr::kSelectScroll) + rd(kObj + mr::kMRow) == 18, "walk 2 -> 18 took %d", n);

  // Five titles, on the last: title 0 is four UPs (DOWN at the bottom stays at the bottom: no short way over the wrap).
  Plant(5, 0, 4);
  n = WalkTo(r, 0);
  CHECK(n == 4 && rd(kObj + mr::kMRow) == 0, "walk 4 -> 0 of 5 took %d (row %u)", n, rd(kObj + mr::kMRow));

  // A title past the list is unreachable (never an accept on another row).
  Plant(5, 0, 0);
  CHECK(WalkTo(r, 7) == -1, "a title past the list was walked to");

  // The Create a Championship list widgets: found by the widget's object vtable at the mixin - 28; 40 titles, window 20: row 3 on
  // screen aims title 23 (the window W+280 = mixin + 252); 13 rows shown; the layout is [[page + 272] + 16].
  for (const uint32_t vt : {0x8203D8C0u, 0x8203D9F8u}) {
    g_mem.clear();
    const uint32_t page = 0x50000000, m = page + 28;
    put(page, vt);
    put(m + mr::kMRow, 25), put(m + mr::kMRows, 40), put(m + mr::kMRowWrap, 1), put(m + mr::kMRowOn, 1);
    put(page + 280, g_plant == "no_scroll" ? 0u : 20u);
    put(page + 272, 0x60000000), put(0x60000000 + 16, 0x70000000);
    const int wi = mr::Find(e, m);
    CHECK(wi >= 0 && std::strncmp(mr::kRules[wi].name, "title_list_", 11) == 0, "list widget 0x%08X not found", vt);
    if (wi < 0) continue;
    const mr::Rule& wr = mr::kRules[wi];
    const mr::Cell wc = mr::Aim(e, wr, m, mr::Cell{0, 3, true});
    CHECK(wc.ok && wc.row == 23, "widget row 3 under window 20 aims %d, want 23", wc.row);
    CHECK(mr::AskShown(e, wr, m, false) == 13 && mr::AskCount(e, wr, m, false) == 40 && mr::AskCursor(e, wr, m, false) == 25,
          "widget shown / count / cursor not 13 / 40 / 25");
    CHECK(mr::LayoutOf(e, wr, page) == 0x70000000u, "widget layout not [[page + 272] + 16]");
  }

  // Five titles, after UP at the top row: the widget's post-move sub_8289FD58 sets the window W+280 to rows - 13 = -8 and the row to
  // 4, and the draw sub_8289FA40 always lays 13 screen rows from the window, so title t is on screen row t + 8. The pointer on screen
  // row 10 must aim title 2 (CellAt scans the 13 drawn rows, not min(rows, 13)); a screen row above the first title aims nothing.
  {
    g_mem.clear();
    const uint32_t page = 0x50000000, m = page + 28;
    put(page, 0x8203D8C0u);
    put(m + mr::kMRow, 4), put(m + mr::kMRows, 5), put(m + mr::kMRowWrap, 1), put(m + mr::kMRowOn, 1);
    put(page + 280, uint32_t(-8));
    RowsEnv re;
    const int wi = mr::Find(re, m);
    CHECK(wi >= 0, "list widget (negative window) not found");
    if (wi >= 0) {
      const mr::Rule& wr = mr::kRules[wi];
      const mr::Cell on = mr::Aim(re, wr, m, mr::CellAt(re, wr, m, 50.f, 105.f));
      CHECK(on.ok && on.row == 2, "screen row 10 under window -8 aims %d (ok %d), want title 2", on.row, int(on.ok));
      const mr::Cell above = mr::Aim(re, wr, m, mr::CellAt(re, wr, m, 50.f, 25.f));
      CHECK(!above.ok, "screen row 2 under window -8 (no title) aimed %d", above.row);
      CHECK(mr::AskShown(re, wr, m, false) >= mr::AskCount(re, wr, m, false), "a 5-title list reads as scrolling (the wheel would take it)");
    }
  }

  std::printf("%s (%d fail)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
