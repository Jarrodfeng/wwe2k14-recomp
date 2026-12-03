// wwe2k14 - S114 PICKERS unit: the pickers rows of kRules (src\mouse_rules\pickers.inc) and their adapters (pickers.h) on planted
// guest words. docs\research\s114\PICKERS.md. Host only: no game, no SDK.
//   pwsh -NoProfile -File tools\input_scripts\build_mouse_pickers_unit.ps1 ; .\out\tools\mouse_pickers_unit.exe
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace pk = wwe2k14::mouse_rules_pickers;

static int g_fail = 0;
#define CHECK(c, ...)                    \
  do {                                   \
    if (!(c)) {                          \
      std::printf("FAIL: " __VA_ARGS__); \
      std::printf("\n");                 \
      ++g_fail;                          \
    }                                    \
  } while (0)

static std::map<uint32_t, uint32_t> g_mem;
static uint32_t ReadMem(const void*, uint32_t a) {
  const auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static mr::Reader Rd() { return mr::Reader{nullptr, &ReadMem}; }

static const mr::Rule* Row(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return &mr::kRules[i];
  return nullptr;
}
static int Count(uint32_t page_vt) {
  int n = 0;
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].page_vt == page_vt) ++n;
  return n;
}

// ---- The catalogue: planted guest words. The mixin M, the id list at kIds (u16 big-endian, two per word).
static const uint32_t P = 0x40000000, M = P + 28, kIds = 0x41000000;
static int g_ids[64];
static void PlantCatalogue(int page, int count, int r0, int c0) {
  g_mem[M + pk::kCatPage] = uint32_t(page), g_mem[M + pk::kCatCount] = uint32_t(count);
  g_mem[M + pk::kCatRow] = uint32_t(r0), g_mem[M + pk::kCatCol] = uint32_t(c0);
  g_mem[M + pk::kCatIds] = kIds;
  for (int k = 0; k < 64; k += 2) g_mem[kIds + 2u * uint32_t(k)] = (uint32_t(g_ids[k] & 0xFFFF) << 16) | uint32_t(g_ids[k + 1] & 0xFFFF);
}

// A model of the game's move on a catalogue page as read in sub_823BC968 (the generic move: +-1, no wrap on a direct walk) and
// sub_833D7170 (the post-move): RIGHT onto an empty cell turns the page (+3E0..+460); LEFT onto an empty cell searches back
// (+254..+350); UP / DOWN onto an empty cell search the column and fall to the page row when none (+650..+81C); a column wrap or a
// LEFT / RIGHT on the page row turns the page. `turned` = a page turn happened.
struct Model {
  int row, col;
  bool turned = false;
  bool Filled(int c, int r) const { return pk::CatFilled(Rd(), M, c, r); }
  void Press(int d) {  // 0 up, 1 right, 2 down, 3 left
    if (d == 1 || d == 3) {
      if (row == 0) { turned = true; return; }
      const int c = col + (d == 1 ? 1 : -1);
      if (c < 0 || c >= pk::kCatCols) { turned = true; return; }
      col = c;
      if (!Filled(col, row)) {
        if (d == 1) { turned = true; return; }
        for (int r = row; r >= 1; --r)
          for (int cc = (r == row ? col : pk::kCatCols - 1); cc >= 0; --cc)
            if (Filled(cc, r)) { row = r, col = cc; return; }
      }
      return;
    }
    const int r1 = row + (d == 2 ? 1 : -1);
    if (r1 < 0 || r1 > pk::kCatGridRows) return;  // the generic move clamps (no wrap on a direct walk)
    row = r1;
    if (row == 0 || Filled(col, row)) return;
    if (d == 2) {
      for (int r = row; r <= pk::kCatGridRows; ++r)
        if (Filled(col, r)) { row = r; return; }
    } else {
      for (int r = row; r >= 1; --r)
        if (Filled(col, r)) { row = r; return; }
    }
    row = 0;
  }
};

// Walk like the core's Next on this row (row first, direct): returns presses used, -1 when it did not arrive within 20 or turned.
static int Walk(int r0, int c0, int tr, int tc) {
  Model g{r0, c0};
  for (int n = 0; n <= 20; ++n) {
    if (g.turned) return -1;
    if (g.row == tr && g.col == tc) return n;
    if (g.row != tr) g.Press(tr > g.row ? 2 : 0);
    else g.Press(tc > g.col ? 1 : 3);
  }
  return -1;
}

static void CatalogueCase(const char* what, int page, int count, const int* holes, int nholes) {
  for (int k = 0; k < 64; ++k) g_ids[k] = 100 + k;
  for (int i = 0; i < nholes; ++i) g_ids[holes[i]] = 0xFFFF;
  const mr::Rule* cat = Row("threads_catalogue_grid");
  int accepted = 0, refused_bad = 0;
  for (int r0 = 0; r0 <= 2; ++r0)
    for (int c0 = 0; c0 < pk::kCatCols; ++c0)
      for (int tr = 0; tr <= 2; ++tr)
        for (int tc = 0; tc < pk::kCatCols; ++tc) {
          PlantCatalogue(page, count, r0, c0);
          if (r0 >= 1 && !pk::CatFilled(Rd(), M, c0, r0)) continue;  // the game never rests the cursor on an empty grid cell
          const int tcol = pk::CatTarget(Rd(), *cat, M, tc, tr, true), trow = pk::CatTarget(Rd(), *cat, M, tc, tr, false);
          if (tcol < 0 || trow < 0) {
            CHECK(tcol < 0 && trow < 0, "%s: both axes refuse together (%d,%d)->(%d,%d)", what, r0, c0, tr, tc);
            if (tr >= 1 && pk::CatFilled(Rd(), M, tc, tr) && Walk(r0, c0, tr, tc) < 0) ++refused_bad;
            continue;
          }
          ++accepted;
          CHECK(tr >= 1 && pk::CatFilled(Rd(), M, tc, tr), "%s: an accepted target holds a sign (%d,%d)", what, tr, tc);
          const int n = Walk(r0, c0, tr, tc);
          const int want = std::abs(tr - r0) + std::abs(tc - c0);
          CHECK(n == want, "%s: (%d,%d)->(%d,%d) arrives in %d presses with no page turn (model: %d)", what, r0, c0, tr, tc, want, n);
        }
  CHECK(accepted > 0, "%s: some targets are accepted", what);
  std::printf("  %s: %d accepted walks arrive; %d refused targets the model shows failing\n", what, accepted, refused_bad);
}

int main() {
  const mr::Rule* copy = Row("moveset_copy_rows");
  const mr::Rule* opts = Row("moveset_list_help");
  const mr::Rule* cat = Row("threads_catalogue_grid");
  const mr::Rule* caw = Row("pickers_nav_caw");
  const mr::Rule* ovl = Row("pickers_nav_overlay");
  CHECK(copy && opts && cat && caw && ovl, "a pickers row is missing");
  if (g_fail) return 1;

  // 11438 b (vt 0x82056588): 11 rows (setup sub_829E7F60), row k = element 307 + k of [page+636] (draw sub_829E84F8).
  CHECK(copy->page_vt == 0x82056588 && copy->page_off == 28 && copy->row.cur == mr::kMRow && copy->col.cur == 0,
        "copy rows: the page vtable, the mixin at +28, the row axis only");
  CHECK(copy->cells.layout_off == 636 && copy->cells.first == 307 && copy->cells.row_step == 1 && copy->cells.col_step == 0 &&
            copy->cells.settled && copy->adapter == nullptr,
        "copy rows: element 307 + row of [page+636]");

  // 26525 pop-up (vt 0x821C3DE8): a 3-page view on the mixin's column (setup sub_834364C8, refresh sub_83435618 shows one of
  // 999..1001); its A is an empty stub: no cells, the wheel turns the page.
  CHECK(opts->page_vt == 0x821C3DE8 && opts->page_off == 28 && opts->row.cur == 0 && opts->col.cur == mr::kMCol &&
            opts->cells.first < 0 && !opts->cells.settled && opts->wheel_pages && !opts->whole_screen,
        "list help: the column is the page, no cells, wheel_pages");

  // 26051 catalogue (vt 0x821BD748): both axes, row first, direct walk, layout [page+656], the catalogue adapter.
  CHECK(cat->page_vt == 0x821BD748 && cat->page_off == 28 && cat->row.cur == mr::kMRow && cat->col.cur == mr::kMCol &&
            cat->cells.layout_off == 656 && cat->cells.settled && cat->cells.row_first && cat->edge_paging &&
            cat->adapter == &pk::kCatalogue,
        "catalogue: the row's fields");
  // Elements: grid cell (col, row) = the table 0x821BD5D8 word 6 (row - 1) + col = 966..977; the page row has none.
  CHECK(pk::CatElement(Rd(), *cat, P, 0, 1) == 966 && pk::CatElement(Rd(), *cat, P, 5, 2) == 977 &&
            pk::CatElement(Rd(), *cat, P, 3, 2) == 975 && pk::CatElement(Rd(), *cat, P, 0, 0) == -1 &&
            pk::CatElement(Rd(), *cat, P, 6, 1) == -1,
        "catalogue: elements 966 + 6 (row - 1) + col, none on the page row");
  // The walk proof over the model: every accepted target arrives in |dr| + |dc| presses with no page turn.
  CatalogueCase("full page", 0, 40, nullptr, 0);
  const int holes1[] = {2, 9};
  CatalogueCase("holes 2 and 9", 0, 40, holes1, 2);
  CatalogueCase("last page, 8 of 12", 2, 32, nullptr, 0);
  const int holes2[] = {25, 30};
  CatalogueCase("last page with a hole", 2, 32, holes2, 2);
  // Refusals named: an empty target; a column leg over a hole (RIGHT onto it turns the page); a row leg onto an empty cell (DOWN
  // falls to the page row); the fixed-sign pages.
  for (int k = 0; k < 64; ++k) g_ids[k] = 100 + k;
  g_ids[2] = 0xFFFF;
  PlantCatalogue(0, 40, 1, 0);
  CHECK(pk::CatTarget(Rd(), *cat, M, 2, 1, true) == -1, "catalogue: an empty slot is refused");
  CHECK(pk::CatTarget(Rd(), *cat, M, 4, 1, true) == -1 && Walk(1, 0, 1, 4) == -1, "catalogue: RIGHT over a hole would turn the page");
  CHECK(pk::CatTarget(Rd(), *cat, M, 4, 2, true) == 4 && pk::CatTarget(Rd(), *cat, M, 4, 2, false) == 2, "catalogue: row 2 goes round it");
  for (int k = 0; k < 64; ++k) g_ids[k] = 100 + k;
  PlantCatalogue(2, 32, 1, 4);
  CHECK(pk::CatTarget(Rd(), *cat, M, 1, 2, true) == -1 && Walk(1, 4, 2, 1) == -1, "catalogue: DOWN onto an empty cell is refused");
  PlantCatalogue(3, 32, 1, 0);
  CHECK(pk::CatTarget(Rd(), *cat, M, 1, 1, true) == -1, "catalogue: a fixed-sign page is refused");
  CHECK(pk::CatTarget(Rd(), *cat, M, 1, 0, false) == -1, "catalogue: the page row is no target");

  // 11018 / 11023 navigator pages: host rows only (no axis, no cells, not whole screen): the family hook walks them.
  for (const mr::Rule* h : {caw, ovl})
    CHECK(h->page_off == 28 && h->row.cur == 0 && h->col.cur == 0 && h->cells.first < 0 && !h->whole_screen && !h->adapter &&
              pk::NavPage(h->page_vt),
          "navigator host row %s", h->name);
  CHECK(caw->page_vt == 0x8204ECF8 && ovl->page_vt == 0x8204EF58, "navigator host rows: the two page vtables");
  // The navigator steps (sub_82986E58 / sub_82986E98): wrap, skip kinds >= 3.
  {
    const int kind[6] = {0, 1, 3, 0, 4, 2};
    CHECK(pk::NavNext(kind, 6, 1) == 3 && pk::NavNext(kind, 6, 5) == 0 && pk::NavNext(kind, 6, 3) == 5, "navigator: next skips 2 / 4, wraps");
    CHECK(pk::NavPrev(kind, 6, 3) == 1 && pk::NavPrev(kind, 6, 0) == 5 && pk::NavPrev(kind, 6, 5) == 3, "navigator: prev skips, wraps");
    const int one[3] = {3, 0, 3};
    CHECK(pk::NavNext(one, 3, 1) == 1 && pk::NavPrev(one, 3, 1) == 1, "navigator: one selectable entry stays put");
    CHECK(pk::NavDir(kind, 6, 0, 3) == 2 && pk::NavDir(kind, 6, 0, 5) == 0 && pk::NavDir(kind, 6, 0, 0) == -1 &&
              pk::NavDir(kind, 6, 0, 2) == -1 && pk::NavDir(kind, 6, 0, 9) == -1,
          "navigator: the shorter way; none to itself, a skipped entry or past the count");
    CHECK(pk::NavAfter(kind, 6, 0, 2) == 3 && pk::NavAfter(kind, 6, 0, -1) == 5, "navigator: the wheel's entry");
    // Every walk the hook would make arrives: press NavDir, step as the game does, within n presses.
    for (int cur = 0; cur < 6; ++cur)
      for (int want = 0; want < 6; ++want) {
        if (kind[cur] >= 3 || kind[want] >= 3) continue;
        int r = cur, n = 0;
        for (int d; (d = pk::NavDir(kind, 6, r, want)) >= 0 && n <= 6; ++n) r = d == 2 ? pk::NavNext(kind, 6, r) : pk::NavPrev(kind, 6, r);
        CHECK(r == want && n <= 3, "navigator: walk %d -> %d arrives (%d presses)", cur, want, n);
      }
  }

  // One row per class: no other family claims these page vtables.
  CHECK(Count(0x82056588) == 1 && Count(0x821C3DE8) == 1 && Count(0x821BD748) == 1 && Count(0x8204ECF8) == 1 &&
            Count(0x8204EF58) == 1,
        "each page vtable is matched by exactly one row");

  std::printf(g_fail ? "mouse_pickers_unit: %d FAILED\n" : "mouse_pickers_unit: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
