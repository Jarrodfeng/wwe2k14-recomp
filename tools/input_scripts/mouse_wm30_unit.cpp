// S114 MS_WM30 review: unit for the 30 Years rows (src\mouse_rules\wm30_streak.h / wm30_streak.inc). Pure: planted guest words, no
// game, no SDK.
//   - Era cards (page vt 0x82039A70, mixin page + 44): the post-move sub_82874FE8 steps the column one more past card 5 while
//     [page + 1244] (mixin + 1200) is 0, so card 5 is no place the cursor can rest: a pointer on it aims nothing (else the walk
//     swings 4 <-> 6 over it until the press budget runs out). With [page + 1244] set, card 5 is an ordinary target.
//   - S114 WM30LIST: the era cards' boxes are the shadows 540 + c placed under record 183 (the page draws the cursor card's frame
//     alone), so a pointer on any card aims it (ROUTECHECK: only card 0, the cursor, took a hover).
//   - Match list (page vt 0x820380D0, the page an era card's A opens): the TIMELINE strip's 7-item window on the column axis (the
//     strip draw sub_8284FC00), a locked card's lock plate / an open card's HD or SD photo, the select card and its sub-match marks.
//   mouse_wm30_unit                     run every case (exit 0 = all pass)
//   mouse_wm30_unit --plant drawn_only  boxes without the placed key (the era row before WM30LIST): must FAIL
//   mouse_wm30_unit --plant no_col      the match list row with no column axis (the row the routes ran): must FAIL
//   - S114 WM30LIST review: both rows are strips whose content moves with the cursor (Rule::click_only). A hover arms nothing, a
//     click walks to the item it pointed at while the strip moves under the walk, overlapping cells give the one drawn on top.
//   mouse_wm30_unit --plant hover_runs  the era row without click_only (the landed row): the hover runs the strip on: must FAIL
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace wm = wwe2k14::mouse_mixin_page_rules::wm30;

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
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }

// Boxes as the SDK Env (src\mouse_mixin_page.h Env::IndexBox): the drawn box of an element this frame, else, when the rule places
// (mr::PlacedKey), the layout's placement under that record. The unit plants both tables (layout tool boxes, 1280 x 720).
static std::map<int, mr::Box> g_drawn;
static std::map<std::pair<int32_t, int>, mr::Box> g_placed;
static bool g_drawn_only = false;  // plant drawn_only: no placed fallback
struct Env {
  uint64_t frame = 100;
  uint32_t Rd(uint32_t a) const { return rd(a); }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return false; }
  bool ScriptBusy() const { return false; }
  mr::Box TabBox(const mr::Rule&, uint32_t, uint32_t, bool) const { return {}; }
  mr::Box IndexBox(const mr::Rule& r, uint32_t page, int32_t index, int nth = 0) const {
    if (!r.cells.settled || index < 0 || nth) return {};
    if (auto it = g_drawn.find(index); it != g_drawn.end()) return it->second;
    const int32_t key = g_drawn_only ? -1 : mr::PlacedKey(*this, r, page);
    if (key < 0) return {};
    auto it = g_placed.find({key, index});
    return it == g_placed.end() ? mr::Box{} : it->second;
  }
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element, int nth = 0) const { return IndexBox(r, page, element, nth); }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const { return mr::DrawnCellBox(*this, r, page, col, row); }
};

static int RuleNamed(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}

// S114 WM30LIST review: the era strip as the page draws it with the cursor on card `cur` (cards 0..4 planted): the setup
// sub_82875790 runs every idle frame (slot 16 sub_82876180 +128) and moves the strip group 507 by 118 layout units (236 px) per era
// step from era 2 (+18..+E8), so the cursor card stays at card 1's place; it shows the cursor card's frame 585 + cur alone.
static void PlantEraStrip(uint32_t m, int cur) {
  const float shift = 236.f * float(cur >= 2 ? cur - 1 : 0);
  g_drawn.clear(), g_placed.clear();
  for (int c = 0; c < 5; ++c) {
    const float x = 236.f * float(c) - shift;
    g_placed[{wm::kEraRecord, wm::kEraShadow + c}] = mr::Box{270.f + x, 62.f, 550.f + x, 538.f, true};
    g_placed[{wm::kEraRecord, wm::kEraFrame + c}] = mr::Box{256.f + x, 18.f, 556.f + x, 538.f, true};
  }
  g_drawn[wm::kEraFrame + cur] = g_placed[{wm::kEraRecord, wm::kEraFrame + cur}];
  put(m + mr::kMCol, uint32_t(cur));
}
// The pointer held at (x, y) over `moves` pointer moves, the walk between them: each move is the core's Hover; a target the cursor
// is not on gets one press of the walk (Next), which the page applies (one column) before it redraws the strip. Returns the presses.
static int HoverWalk(mr::State& s, Env& e, const mr::Rule& r, uint32_t m, float x, float y, int moves) {
  int presses = 0;
  for (int i = 0; i < moves; ++i) {
    e.frame++;
    mr::NoteFill(s, e, m);
    mr::Hover(s, e, x, y);
    const mr::Want w = mr::Unpack(s.want.load());
    if (!w.valid) continue;
    bool arrived = false;
    const uint32_t bits = mr::Next(e, r, m, w, arrived);
    if (arrived || !bits) continue;
    const int cur = int(rd(m + mr::kMCol)) + (bits == mr::kRight ? 1 : bits == mr::kLeft ? -1 : 0);
    if (cur < 0 || cur > 4) break;
    PlantEraStrip(m, cur);
    ++presses;
  }
  return presses;
}

int main(int argc, char** argv) {
  const std::string plant = argc >= 3 && std::string(argv[1]) == "--plant" ? argv[2] : "";
  g_drawn_only = plant == "drawn_only";
  Env e;
  constexpr uint32_t page = 0x40000000, m = page + 44;

  // Era cards: 9 columns, the cursor on card 3.
  const int ri = RuleNamed("wm30_era_cards");
  CHECK(ri >= 0, "wm30_era_cards row missing");
  if (ri >= 0) {
    const mr::Rule& r = mr::kRules[ri];
    for (const uint32_t open : {0u, 1u}) {
      g_mem.clear();
      put(page, 0x82039A70u);
      put(m + mr::kMCol, 3), put(m + mr::kMCols, 9), put(m + mr::kMColOn, 1);
      put(page + 1244, open);
      CHECK(mr::Find(e, m) == ri, "era cards page not found");
      const mr::Cell c5 = mr::Aim(e, r, m, mr::Cell{5, 0, true});
      if (open) CHECK(c5.ok && c5.col == 5, "card 5 with [page+1244] set aims %d (ok %d), want 5", c5.col, int(c5.ok));
      else CHECK(!c5.ok, "card 5 with [page+1244] = 0 (the post-move skips it) was aimed: col %d", c5.col);
      for (const int c : {0, 4, 6, 8}) {
        const mr::Cell a = mr::Aim(e, r, m, mr::Cell{c, 0, true});
        CHECK(a.ok && a.col == c, "card %d aims %d (ok %d)", c, a.col, int(a.ok));
      }
    }
  }

  // S114 WM30LIST: the era cards' boxes (ROUTECHECK runs 003 / 008: card 0, the cursor, took a hover; cards 1 / 2 none, and a click
  // there fell through: "item -1 of list 0"). The page draws the cursor card's frame 585 + c alone (sub_82875790), so card c's cell
  // is its shadow 540 + c placed under record 183 (sub_828765E0 draws that record): q layout +16 --group 30 places shadow c at
  // 270 + 236c .. 550 + 236c, y 62 .. 538. The cursor on card 0, nothing of the cards drawn but the cursor's frame.
  if (ri >= 0) {
    const mr::Rule& r = mr::kRules[ri];
    g_mem.clear(), g_drawn.clear(), g_placed.clear();
    put(page, 0x82039A70u);
    put(m + mr::kMCol, 0), put(m + mr::kMCols, 9), put(m + mr::kMColOn, 1);
    CHECK(mr::PlacedKey(e, r, page) == wm::kEraRecord, "era cards place under record %d, want %d", mr::PlacedKey(e, r, page),
          wm::kEraRecord);
    for (int c = 0; c < 5; ++c)
      g_placed[{wm::kEraRecord, wm::kEraShadow + c}] = mr::Box{270.f + 236.f * float(c), 62.f, 550.f + 236.f * float(c), 538.f, true};
    g_drawn[585] = mr::Box{256.f, 18.f, 556.f, 538.f, true};  // the cursor's frame (not the row's element: no effect)
    const struct {
      float x;
      int col;
    } kAt[] = {{406.f, 0}, {640.f, 1}, {940.f, 2}};  // the route's three hovers: card 0, locked cards 1 and 2
    for (const auto& a : kAt) {
      const mr::Cell c = mr::Aim(e, r, m, mr::CellAt(e, r, m, a.x, 282.f));
      CHECK(c.ok && c.col == a.col, "era card at (%.0f, 282) aims col %d (ok %d), want %d", a.x, c.col, int(c.ok), a.col);
    }
  }
  // S114 WM30LIST review: the era strip moves with the cursor (PlantEraStrip). Cursor on card 1; the pointer held over card 2's place.
  if (ri >= 0) {
    mr::Rule one[1] = {mr::kRules[ri]};
    if (plant == "hover_runs") one[0].click_only = false;  // the landed row
    const mr::Rule& r = one[0];
    g_mem.clear();
    put(page, 0x82039A70u);
    put(m + mr::kMCols, 9), put(m + mr::kMColOn, 1), put(page + 1244, 1);
    put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
    PlantEraStrip(m, 1);
    mr::State s;
    s.table = one, s.table_count = 1;
    CHECK(mr::NoteFill(s, e, m) == 0, "era strip: the fill did not note the row");
    // A hover arms nothing: the run-on (each walk step slides the next card under the pointer, the next move aims it) cannot start.
    const int ran = HoverWalk(s, e, r, m, 900.f, 282.f, 6);
    CHECK(ran == 0 && rd(m + mr::kMCol) == 1, "hover held over card 2's place walked %d presses, cursor now %u (want 0, 1)", ran,
          rd(m + mr::kMCol));
    // A click aims the ITEM once: card 2; one RIGHT while the strip slides under the walk, then the walk has arrived.
    PlantEraStrip(m, 1);
    s.want = 0;
    CHECK(mr::Click(s, e, 900.f, 282.f), "era strip: the click on card 2 was not taken");
    const mr::Want w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.click && w.col == 2, "the click aims card %d (click %d), want 2", w.col, int(w.click));
    int presses = 0;
    for (int i = 0; i < 6; ++i) {
      bool arrived = false;
      const uint32_t bits = mr::Next(e, r, m, w, arrived);
      if (arrived || bits != mr::kRight) break;
      PlantEraStrip(m, int(rd(m + mr::kMCol)) + 1);
      ++presses;
    }
    CHECK(presses == 1 && rd(m + mr::kMCol) == 2, "the click's walk: %d presses to card %u (want 1, 2)", presses, rd(m + mr::kMCol));
    // Overlaps: the cursor's frame is drawn over its neighbours (585 + c after the icon sets in group 30), a later card over an earlier.
    PlantEraStrip(m, 1);  // frame 1 at 492..792 over card 0's shadow 270..550
    const mr::Cell f = mr::CellAt(e, r, m, 520.f, 282.f);
    CHECK(f.ok && f.col == 1, "(520, 282): the cursor's frame over card 0 gives col %d (ok %d), want 1", f.col, int(f.ok));
    PlantEraStrip(m, 0);  // card 1's shadow 506..786 and card 2's 742..1022 overlap at 742..786
    const mr::Cell n = mr::CellAt(e, r, m, 760.f, 282.f);
    CHECK(n.ok && n.col == 2, "(760, 282): cards 1 / 2 overlap: col %d (ok %d), want the later card 2", n.col, int(n.ok));
  }
  {  // a page word's record (S114 PLACEBOX's CAS rows) is still the key
    const int gi = RuleNamed("cas_abilities_grid");
    CHECK(gi >= 0, "cas_abilities_grid row missing");
    if (gi >= 0) {
      g_mem.clear();
      put(page + 448, 344);
      CHECK(mr::PlacedKey(e, mr::kRules[gi], page) == 344, "cas_abilities_grid places under [page + 448] = 344, got %d",
            mr::PlacedKey(e, mr::kRules[gi], page));
    }
  }

  // S114 WM30LIST: the match list (page vt 0x820380D0, the page an era card's A opens: controller state 8). The era's 10 items,
  // item 0 open and the cursor, items 1..9 locked (the frozen save), one sub-match each. Drawn boxes (q layout +16 --group 21 / 22 /
  // 27): lock plate 351 + 20g at 436 + 172g .. 560 + 172g, y 480 .. 608; the select card's base 481 at 134 .. 390, y 416 .. 672.
  const int li = RuleNamed("wm30_match_list");
  CHECK(li >= 0, "wm30_match_list row missing");
  if (li >= 0) {
    mr::Rule r = mr::kRules[li];
    if (plant == "no_col") r.col = mr::kNoAxis;  // the row the routes ran: the strip had no pointer axis
    g_mem.clear(), g_drawn.clear(), g_placed.clear();
    put(page, 0x820380D0u);
    put(m + mr::kMCol, 0), put(m + mr::kMCols, 10), put(m + mr::kMColOn, 1);
    put(m + mr::kMRow, 0), put(m + mr::kMRows, 1), put(m + mr::kMRowOn, 1);
    put(page + wm::kMatchCursor, 0), put(page + wm::kMatchFirstShown, 0), put(page + wm::kMatchCount, 10);
    for (uint32_t i = 0; i < 10; ++i) put(page + wm::kMatchSubs + wm::kMatchItemStride * i, 1);
    put(page + wm::kMatchOpen, 1);
    put(wm::kMatchHdFlag, 1);
    CHECK(mr::Find(e, m) == li, "match list page not found");
    for (int g = 0; g < 6; ++g) g_drawn[351 + 20 * g] = mr::Box{436.f + 172.f * float(g), 480.f, 560.f + 172.f * float(g), 608.f, true};
    g_drawn[481] = mr::Box{134.f, 416.f, 390.f, 672.f, true};
    CHECK(mr::AskElement(e, r, page, 0, 0) == 351 && mr::AskElement(e, r, page, 1, 0) == 371 && mr::AskElement(e, r, page, 6, 0) == 481,
          "locked strip cards 351 / 371 and the select base 481: got %d / %d / %d", mr::AskElement(e, r, page, 0, 0),
          mr::AskElement(e, r, page, 1, 0), mr::AskElement(e, r, page, 6, 0));
    CHECK(mr::AskElement(e, r, page, 0, 1) == -1, "a strip card has no second row");
    const mr::Cell a = mr::Aim(e, r, m, mr::CellAt(e, r, m, 640.f, 550.f));  // the route's hover column: group 1's card
    CHECK(a.ok && a.col == 2 && a.row == 0, "the strip's 2nd card at (640, 550) aims item %d row %d (ok %d), want item 2 row 0", a.col,
          a.row, int(a.ok));
    const mr::Cell s = mr::Aim(e, r, m, mr::CellAt(e, r, m, 250.f, 550.f));
    CHECK(s.ok && s.col == 0 && s.row == 0, "the select card aims item %d row %d (ok %d), want the cursor's item 0", s.col, s.row,
          int(s.ok));
    // An open item shows its photo: HD 355 + 20g or SD 356 + 20g by [0x8392DC3C] (sub_82850748).
    put(page + wm::kMatchOpen + wm::kMatchItemStride * 2, 1);
    CHECK(mr::AskElement(e, r, page, 1, 0) == 375, "open item 2 in group 1, HD: %d, want 375", mr::AskElement(e, r, page, 1, 0));
    put(wm::kMatchHdFlag, 0);
    CHECK(mr::AskElement(e, r, page, 1, 0) == 376, "open item 2 in group 1, SD: %d, want 376", mr::AskElement(e, r, page, 1, 0));
    // The window (sub_8284D670): cursor 2 sits in slot 2, the first shown item is 2 - 3 = -1 (group 0 takes it hidden).
    put(m + mr::kMCol, 2), put(page + wm::kMatchCursor, 2), put(page + wm::kMatchFirstShown, uint32_t(-1));
    const int want[7] = {-1, 0, 1, 3, 4, 5, 2};
    for (int c = 0; c < 7; ++c)
      CHECK(mr::AskTarget(e, r, m, c, 0, true) == want[c], "window cell %d aims item %d, want %d", c, mr::AskTarget(e, r, m, c, 0, true),
            want[c]);
    // Three sub-matches on the cursor's item, the row cursor on 1: the marks 484 / 495 / 486 (sub_82850168); mark 2 aims row 2.
    put(page + wm::kMatchSubs + wm::kMatchItemStride * 2, 3), put(page + wm::kMatchSub, 1), put(m + mr::kMRows, 3), put(m + mr::kMRow, 1);
    CHECK(mr::AskElement(e, r, page, 6, 0) == 484 && mr::AskElement(e, r, page, 6, 1) == 495 && mr::AskElement(e, r, page, 6, 2) == 486,
          "3 marks: %d / %d / %d, want 484 / 495 / 486", mr::AskElement(e, r, page, 6, 0), mr::AskElement(e, r, page, 6, 1),
          mr::AskElement(e, r, page, 6, 2));
    CHECK(mr::AskTarget(e, r, m, 6, 2, false) == 2 && mr::AskTarget(e, r, m, 6, 2, true) == 2, "mark 2 aims item 2 row 2");
    CHECK(mr::AskTarget(e, r, m, 3, 0, false) == 0, "a strip card aims sub-match 0");
    // S114 WM30LIST review: window slot 0 (cursor 0, items 0..6): group 26 (TimeLinePhoto06|_dummy, element 451) sits on group 25's
    // place (q layout +16 --group 16: both at x 623) and is drawn after it: the card seen there is item 6, not item 5.
    put(m + mr::kMCol, 0), put(page + wm::kMatchCursor, 0), put(page + wm::kMatchFirstShown, 0);
    put(page + wm::kMatchOpen + wm::kMatchItemStride * 2, 0), put(page + wm::kMatchSubs + wm::kMatchItemStride * 0, 1);
    put(m + mr::kMRows, 1), put(m + mr::kMRow, 0);
    g_drawn.clear();
    const float slot0[6] = {498.f, 670.f, 842.f, 1014.f, 1186.f, 1186.f};
    for (int g = 0; g < 6; ++g) g_drawn[351 + 20 * g] = mr::Box{slot0[g] - 62.f, 480.f, slot0[g] + 62.f, 608.f, true};
    g_drawn[481] = mr::Box{134.f, 416.f, 390.f, 672.f, true};
    const mr::Cell d = mr::Aim(e, r, m, mr::CellAt(e, r, m, 1186.f, 550.f));
    CHECK(d.ok && d.col == 6, "the card drawn last at x 1186 (group 26) aims item %d (ok %d), want 6", d.col, int(d.ok));
  }

  std::printf("%s (%d fail)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
