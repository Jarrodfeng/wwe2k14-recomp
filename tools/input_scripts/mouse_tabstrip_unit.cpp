// S114 TABSTRIP: unit for the core's page tab presses (src/mouse_mixin_page_rules.h Strip, StripElement, StepStrip, the kTabNext
// indicator press) and the rows that use them:
//   (1) unit 10095's SUPERSTARS / CUSTOM SUPERSTARS switch (universe_superstar_roster, src/mouse_rules/universe_b.inc): a click on a
//       DRAWN header element 59..63 of [page+276] is one press of bit 0x80 (mixin vt 0x82043E40 slot 13 sub_828E3798 ->
//       sub_828E3378: page+3792 = (x + 1) mod 3, again while the tab has no entries); a hidden one (not drawn) takes nothing;
//   (2) a two-way strip modelled on the Streak leaderboard (sub_8288BE68 / sub_8288BF50: LB / RB turn the tab from the drawn word,
//       the drawn word follows a rebuild some fills later): a click on tab k presses RB (k > cur) or LB (k < cur), one press per
//       turn of the word, until the word is k; the current tab takes the click and presses nothing; a page that never turns the
//       word gets one press and the wait (kStripWait fills), then the aim is dropped; the player's own press drops the walk;
//   (3) a one-way strip over 10095's cycle (a tab with no entries skipped): the walk re-reads the word, so 0 -> 2 is ONE press,
//       and an empty tab (never reached) stops at the press budget;
//   (4) the Create-an-Arena 5-tab bar (arena_tab_bar, src/mouse_rules/arena.inc): a column row, a click on tab 3 walks the short way
//       over the bar's wrap (obj+184 = 1): LEFT x2 (0 -> 4 -> 3), then the accept;
//   (5) two mixins filling in one tick (the Universe container 10050's own mixin and its shown tab page's): the container's row is a
//       SIDE row (Rule::side) noted in the side State, so neither State's notes reset the other's aims (each State is stepped here as
//       if its action were armed; the press sink's one armed action at a time is not modelled); the 9819 title page's LB / RB row is a
//       side row too. A strip aim left pending when its action was replaced (a hover re-armed the press sink) is not walked by the
//       State's next click: an LB / RB label click is one press, a click on the current tab presses nothing (review, S114).
// Pure: planted guest words, planted boxes keyed by (layout, element), no game, no SDK.
//   mouse_tabstrip_unit                 run every case (exit 0 = all pass)
//   mouse_tabstrip_unit --plant NAME    NAME = next_off (Strip::next read as 0: the core before this lane, no any-bit indicator and
//                                       no strip) | side_off (Rule::side read as false: one State for both mixins) | rows_missing
//                                       (the rows not in kRules): the checks must SEE the plant, so it exits 1
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>

#define WWE2K14_MOUSE_RULES_HOST 1  // a family header's SDK code is left out of the host unit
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

static std::string g_plant;
static std::map<uint32_t, uint32_t> g_mem;
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }

// A rule as the old core read it, under the plant.
static mr::Rule Planted(const mr::Rule& r) {
  mr::Rule p = r;
  if (g_plant == "next_off") p.strip.next = 0;
  if (g_plant == "side_off") p.side = false;
  return p;
}
static mr::Rule g_rules[mr::kRuleCount];
static void PlantTable() {
  for (int i = 0; i < mr::kRuleCount; ++i) g_rules[i] = Planted(mr::kRules[i]);
}
static int RuleIndex(const char* name) {
  if (g_plant == "rows_missing") return -1;
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}

// The boxes the game drew, by (layout X, element number): an element not drawn (hidden) has none.
static std::map<std::pair<uint32_t, int32_t>, mr::Box> g_drawn;
struct Env {
  uint64_t frame = 100;
  bool scripted = false, busy = false;
  uint32_t Rd(uint32_t a) const { return rd(a); }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return scripted; }
  bool ScriptBusy() const { return busy; }
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element) const {
    if (element < 0) return {};
    const auto it = g_drawn.find({mr::LayoutOf(*this, r, page), element});
    return it == g_drawn.end() ? mr::Box{} : it->second;
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const { return mr::DrawnCellBox(*this, r, page, col, row); }
  mr::Box TabBox(const mr::Rule& r, uint32_t page, uint32_t, bool rb) const { return ElementBox(r, page, mr::TabElement(*this, r, page, rb)); }
};
static mr::Box BoxAt(float x, float y, float w, float h) { return mr::Box{x, y, x + w, y + h, true}; }

static void PlantPadTable() {
  put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
}

// The pages' reactions to the press word after each fill.
enum class Page { Roster, Streak, Cycle, Column, Container };
static Page g_page = Page::Roster;
static uint32_t g_tab_word = 0;      // page + offset of the tab word
static bool g_empty[3] = {};         // Roster / Cycle: a tab with no entries (sub_828E3378 turns again)
static int g_rebuild = 0, g_rebuild_fills = 3, g_pending = -1;  // Streak: the drawn word follows the rebuild
static bool g_never_turns = false;   // Streak: a rebuild that never ends (the word never turns)
static void PageReacts(uint32_t obj, uint32_t page) {
  const uint32_t press = rd(obj + mr::kMPressWord);
  if (g_page == Page::Column) {  // the generic move sub_823BC968 on the column (wrap word +44)
    const int n = int(rd(obj + mr::kMCols));
    int c = int(rd(obj + mr::kMCol));
    if (press & mr::kRight) c = c + 1 >= n ? (rd(obj + mr::kMColWrap) ? 0 : n - 1) : c + 1;
    if (press & mr::kLeft) c = c - 1 < 0 ? (rd(obj + mr::kMColWrap) ? n - 1 : 0) : c - 1;
    put(obj + mr::kMCol, uint32_t(c));
    return;
  }
  int cur = int(int32_t(rd(page + g_tab_word)));
  if (g_page == Page::Container) {  // sub_828D1B38 / sub_828D1BA8: LB = tab <= 0 ? 2 : tab - 1, RB = tab >= 2 ? 0 : tab + 1, at once
    if (press & mr::kLb) cur = cur <= 0 ? 2 : cur - 1;
    if (press & mr::kRb) cur = cur >= 2 ? 0 : cur + 1;
    put(page + g_tab_word, uint32_t(cur));
    return;
  }
  if (g_page == Page::Roster || g_page == Page::Cycle) {
    if (press & 0x80) {
      do cur = (cur + 1) % 3;
      while (g_empty[cur]);
      put(page + g_tab_word, uint32_t(cur));
    }
    return;
  }
  // Streak, mode 0 (3 tabs): RB = cur + 1 wrapping, LB = cur - 1 wrapping, from the DRAWN word (stale until the rebuild ends).
  if (press & (mr::kLb | mr::kRb)) {
    g_pending = (press & mr::kRb) ? (cur + 1) % 3 : (cur + 2) % 3;
    g_rebuild = g_rebuild_fills;
  }
  if (g_rebuild > 0 && --g_rebuild == 0 && !g_never_turns) put(page + g_tab_word, uint32_t(g_pending));
}

struct Walk {
  int fills = 0, next80 = 0, lbs = 0, rbs = 0, rights = 0, lefts = 0, accepts = 0, others = 0;
  bool done = false;
};
// Fill the page until the action is done: the tick clears +56, the player's press (at fill `player_at`), our step, its bits into
// +56, the page reacts.
static Walk RunFills(mr::State& s, Env& e, uint32_t obj, uint32_t page, int max_fills, int player_at = -1) {
  Walk w;
  for (int f = 0; f < max_fills && !w.done; ++f) {
    e.frame++;
    put(obj + mr::kMPressWord, f == player_at ? mr::kDown : 0), put(obj + mr::kMHeldWord, 0);
    mr::NoteFill(s, e, obj);
    const mr::StepResult st = mr::Step(s, e, obj);
    put(obj + mr::kMPressWord, rd(obj + mr::kMPressWord) | st.bits);
    ++w.fills;
    if (st.bits & 0x80) ++w.next80;
    if (st.bits & mr::kLb) ++w.lbs;
    if (st.bits & mr::kRb) ++w.rbs;
    if (st.bits & mr::kRight) ++w.rights;
    if (st.bits & mr::kLeft) ++w.lefts;
    if (st.bits & mr::kAccept) ++w.accepts;
    if (st.bits & ~(0x80u | mr::kLb | mr::kRb | mr::kRight | mr::kLeft | mr::kAccept)) ++w.others;
    PageReacts(obj, page);
    w.done = st.done;
  }
  return w;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  PlantPadTable();
  PlantTable();
  Env env;

  // ---- (0) the 10095 row's facts: the strip fields at the END of the Rule, every earlier field as before (rows are positional).
  const int ri = RuleIndex("universe_superstar_roster");
  CHECK(ri >= 0, "(row) universe_superstar_roster not in kRules");
  if (ri >= 0) {
    const mr::Rule& R = mr::kRules[ri];
    CHECK(R.page_vt == 0x82043F18 && R.page_off == 28 && R.row.cur == 3768 && R.cells.layout_off == 276 && R.cells.first == 82 &&
              R.cells.band_first == 65 && R.cells.settled && R.adapter == &::mouse_universe_b::kSuperstarRosterAdapter,
          "(row) universe_superstar_roster: the earlier fields moved");
    CHECK(R.value.bar == -1 && R.value.left == -1 && R.value.right == -1 && !R.edge_paging && !R.whole_screen && !R.held_walk && !R.wheel_pages &&
              !R.accept_elsewhere && !R.held_press,
          "(row) universe_superstar_roster: a flag before Strip set (positional shift)");
    CHECK(R.strip.next == 0x80 && R.strip.prev == 0 && R.strip.ind_first == 59 && R.strip.ind_count == 5 && R.strip.word == 0,
          "(row) universe_superstar_roster strip: next %X prev %X ind %d+%d word %u", R.strip.next, R.strip.prev, R.strip.ind_first,
          R.strip.ind_count, R.strip.word);
  }
  int with_strip = 0;
  for (int i = 0; i < mr::kRuleCount; ++i) with_strip += mr::kRules[i].strip.next != 0;
  CHECK(with_strip == 5, "(rows) %d rows with a strip (want 5: 10095, the container 10050; TABS2: RANKINGS, the manual 9809 / 9813)",
        with_strip);

  // ---- (1) 10095: a click on a drawn header element = one 0x80 press; the page cycles its tab word (tab 1 empty: 0 -> 2).
  if (ri >= 0) {
    const uint32_t P = 0x50000000, obj = P + 28, X = 0x51000000;
    put(P, 0x82043F18), put(P + 276, X), put(obj + mr::kMRowOn, 1);
    g_page = Page::Roster, g_tab_word = 3792, g_empty[0] = g_empty[2] = false, g_empty[1] = true;
    put(P + 3792, 0);
    g_drawn.clear();
    g_drawn[{X, 59}] = BoxAt(464, 196, 172, 20), g_drawn[{X, 60}] = BoxAt(636, 196, 124, 20), g_drawn[{X, 61}] = BoxAt(472, 186, 158, 16);
    mr::State s;
    s.table = g_rules, s.table_count = mr::kRuleCount;
    mr::NoteFill(s, env, obj);
    CHECK(s.rule.load() == ri, "(10095) the page's rule %d (want %d)", s.rule.load(), ri);
    CHECK(!mr::Click(s, env, 900, 205), "(10095) a click on the hidden roster plate 62 (not drawn) is taken");
    CHECK(mr::Click(s, env, 700, 205), "(10095) a click on the drawn header plate 60 not taken");
    Walk w = RunFills(s, env, obj, P, 20);
    CHECK(w.done && w.next80 == 1 && w.lbs + w.rbs + w.others + w.rights + w.lefts + w.accepts == 0,
          "(10095) presses: 0x80 x%d, done %d (want one 0x80 and nothing else)", w.next80, int(w.done));
    CHECK(rd(P + 3792) == 2, "(10095) tab word %u (want 2: tab 1 has no entries)", rd(P + 3792));
    // Tab 2 shows the roster plates 62 / 63 and hides 59 / 60: a click on 63 is the press.
    g_drawn.erase({X, 59}), g_drawn.erase({X, 60});
    g_drawn[{X, 62}] = BoxAt(944, 196, 172, 20), g_drawn[{X, 63}] = BoxAt(820, 196, 124, 20);
    CHECK(mr::Click(s, env, 830, 205), "(10095) a click on the drawn roster plate 63 not taken");
    w = RunFills(s, env, obj, P, 20);
    CHECK(w.done && w.next80 == 1 && rd(P + 3792) == 0, "(10095) second press: 0x80 x%d, tab %u (want one, tab 0)", w.next80, rd(P + 3792));
  }

  // ---- (2) a two-way strip (the Streak leaderboard's shape): tab k = element 300 + k of [page+264], LB / RB, word page+480.
  mr::Rule streak{};
  streak.name = "model_streak_tabs", streak.hook = mr::Hook::MixinFill, streak.page_vt = 0x8203B150, streak.page_off = 44;
  streak.row = mr::kMixinRow, streak.col = mr::kNoAxis, streak.pad_table = true;
  streak.cells.layout_off = 264, streak.cells.settled = true;
  streak.strip = mr::Strip{mr::kRb, mr::kLb, -1, 0, 480, 300, 1, 3};
  {
    const mr::Rule T = Planted(streak);
    const uint32_t P = 0x52000000, obj = P + 44, X = 0x53000000;
    put(P, 0x8203B150), put(P + 264, X), put(obj + mr::kMRowOn, 1), put(P + 480, 0);
    g_page = Page::Streak, g_tab_word = 480, g_rebuild = 0, g_rebuild_fills = 3, g_never_turns = false;
    g_drawn.clear();
    for (int k = 0; k < 3; ++k) g_drawn[{X, 300 + k}] = BoxAt(100.0f + 150.0f * float(k), 80, 140, 30);
    mr::State s;
    s.table = &T, s.table_count = 1;
    mr::NoteFill(s, env, obj);
    // (a) tab 0 -> tab 2: RB twice, each after the word turned (the rebuild takes 3 fills).
    CHECK(mr::Click(s, env, 410, 90), "(strip) a click on tab 2 not taken");
    Walk w = RunFills(s, env, obj, P, 60);
    CHECK(w.done && w.rbs == 2 && w.lbs == 0 && w.others == 0 && rd(P + 480) == 2,
          "(strip) 0 -> 2: RB x%d LB x%d other %d, tab %u, done %d (want RB x2, tab 2)", w.rbs, w.lbs, w.others, rd(P + 480), int(w.done));
    // (b) tab 2 -> tab 0: LB twice.
    CHECK(mr::Click(s, env, 110, 90), "(strip) a click on tab 0 not taken");
    w = RunFills(s, env, obj, P, 60);
    CHECK(w.done && w.lbs == 2 && w.rbs == 0 && rd(P + 480) == 0, "(strip) 2 -> 0: LB x%d RB x%d, tab %u (want LB x2, tab 0)", w.lbs,
          w.rbs, rd(P + 480));
    // (c) the current tab: taken, nothing pressed.
    CHECK(mr::Click(s, env, 110, 90) && s.strip_aim.load() == 0, "(strip) a click on the current tab: not taken or armed");
    w = RunFills(s, env, obj, P, 10);
    CHECK(w.done && w.lbs + w.rbs + w.others == 0, "(strip) current tab: %d presses (want 0)", w.lbs + w.rbs + w.others);
    // (d) a page that never turns the word: one press, the wait, then dropped (no second press).
    g_never_turns = true;
    CHECK(mr::Click(s, env, 260, 90), "(strip) a click on tab 1 not taken");
    w = RunFills(s, env, obj, P, mr::kStripWait + 10);
    CHECK(w.done && w.rbs == 1 && w.lbs == 0 && rd(P + 480) == 0, "(strip) stuck page: RB x%d LB x%d, done %d (want one RB, dropped)",
          w.rbs, w.lbs, int(w.done));
    g_never_turns = false, g_rebuild = 0;
    // (e) the player's own press during the walk drops it.
    CHECK(mr::Click(s, env, 410, 90), "(strip) a click on tab 2 not taken (e)");
    w = RunFills(s, env, obj, P, 30, 2);
    CHECK(w.done && w.rbs == 1 && s.strip_aim.load() == 0, "(strip) the player's press: RB x%d, aim %X (want one RB, dropped)", w.rbs,
          s.strip_aim.load());
  }

  // ---- (3) a one-way strip over 10095's cycle (tab 1 empty): 0 -> 2 is one press; tab 1 (never reached) stops at the budget.
  {
    mr::Rule cyc = streak;
    cyc.name = "model_cycle_tabs", cyc.page_vt = 0x82043F18, cyc.page_off = 28, cyc.cells.layout_off = 276;
    cyc.strip = mr::Strip{0x80, 0, -1, 0, 3792, 400, 1, 3};
    const mr::Rule T = Planted(cyc);
    const uint32_t P = 0x54000000, obj = P + 28, X = 0x55000000;
    put(P, 0x82043F18), put(P + 276, X), put(obj + mr::kMRowOn, 1), put(P + 3792, 0);
    g_page = Page::Cycle, g_tab_word = 3792, g_empty[0] = g_empty[2] = false, g_empty[1] = true;
    g_drawn.clear();
    for (int k = 0; k < 3; ++k) g_drawn[{X, 400 + k}] = BoxAt(100.0f + 150.0f * float(k), 80, 140, 30);
    mr::State s;
    s.table = &T, s.table_count = 1;
    mr::NoteFill(s, env, obj);
    CHECK(mr::Click(s, env, 410, 90), "(cycle) a click on tab 2 not taken");
    Walk w = RunFills(s, env, obj, P, 30);
    CHECK(w.done && w.next80 == 1 && rd(P + 3792) == 2, "(cycle) 0 -> 2: 0x80 x%d, tab %u (want one press: tab 1 skipped)", w.next80,
          rd(P + 3792));
    CHECK(mr::Click(s, env, 260, 90), "(cycle) a click on the empty tab 1 not taken");
    w = RunFills(s, env, obj, P, 200);
    CHECK(w.done && w.next80 == 3 + mr::kPressSlack, "(cycle) empty tab: 0x80 x%d, done %d (want the budget %d, then dropped)", w.next80,
          int(w.done), 3 + mr::kPressSlack);
  }

  // ---- (4) the Create-an-Arena 5-tab bar: page vt 0x821B8FB0, mixin at +140, column of 5 (wrap), tab k = element 237 + k of
  // [page+32] (ctor sub_8338DBE8 +50..+A8; ARENA): a click on tab 3 walks RIGHT x3, then the accept (the mixin's A is empty).
  const int ai = RuleIndex("arena_tab_bar");
  CHECK(ai >= 0, "(arena) arena_tab_bar not in kRules");
  if (ai >= 0) {
    const mr::Rule& A = mr::kRules[ai];
    CHECK(A.page_vt == 0x821B8FB0 && A.page_off == 140 && A.row.cur == 0 && A.col.cur == mr::kMCol && A.pad_table &&
              A.cells.layout_off == 32 && A.cells.first == 237 && A.cells.row_step == 0 && A.cells.col_step == 1 && A.cells.settled &&
              A.strip.next == 0,
          "(arena) arena_tab_bar facts");
    const uint32_t P = 0x56000000, obj = P + 140, X = 0x57000000;
    put(P, 0x821B8FB0), put(P + 32, X), put(obj + mr::kMPadSlot, 0);
    put(obj + mr::kMCol, 0), put(obj + mr::kMCols, 5), put(obj + mr::kMColWrap, 1), put(obj + mr::kMColOn, 1);
    g_page = Page::Column;
    g_drawn.clear();
    for (int k = 0; k < 5; ++k) g_drawn[{X, 237 + k}] = BoxAt(300.0f + 120.0f * float(k), 60, 110, 30);
    mr::State s;
    s.table = g_rules, s.table_count = mr::kRuleCount;
    mr::NoteFill(s, env, obj);
    CHECK(s.rule.load() == ai, "(arena) the page's rule %d (want %d)", s.rule.load(), ai);
    CHECK(mr::Click(s, env, 300 + 360 + 10, 70), "(arena) a click on tab 3 not taken");
    const Walk w = RunFills(s, env, obj, P, 30);
    // The short way over the wrap (the core's walk; the bar's column wraps, obj+184 = 1): 0 -> 4 -> 3.
    CHECK(w.done && w.rights == 0 && w.lefts == 2 && w.accepts == 1 && rd(obj + mr::kMCol) == 3,
          "(arena) tab 3: RIGHT x%d LEFT x%d accept x%d, column %u (want LEFT x2 the short way, one accept, column 3)", w.rights, w.lefts,
          w.accepts, rd(obj + mr::kMCol));
  }

  // ---- (5) the container 10050 (side row) beside its shown tab page (a page row): both mixins fill each tick.
  const int ci = RuleIndex("universe_container_tabs"), ti = RuleIndex("title_page_tabs");
  CHECK(ci >= 0 && ti >= 0, "(side) universe_container_tabs %d / title_page_tabs %d not in kRules", ci, ti);
  if (ci >= 0 && ti >= 0) {
    const mr::Rule& C = mr::kRules[ci];
    CHECK(C.page_vt == 0x82042C30 && C.page_off == 28 && C.row.cur == 0 && C.col.cur == 0 && C.cells.layout_off == 296 &&
              C.cells.first == -1 && C.cells.lb_element == 20 && C.cells.rb_element == 21 && C.cells.settled && C.side &&
              C.strip.next == mr::kRb && C.strip.prev == mr::kLb && C.strip.word == 316 && C.strip.first == 14 && C.strip.count == 3,
          "(side) universe_container_tabs facts");
    const mr::Rule& TP = mr::kRules[ti];
    CHECK(TP.page_vt == 0x8203C870 && TP.page_off == 28 && TP.row.cur == 0 && TP.cells.layout_off == 16 && TP.cells.layout_via == 292 &&
              TP.cells.lb_element == 19 && TP.cells.rb_element == 20 && TP.side && TP.strip.next == 0,
          "(side) title_page_tabs facts");
    // The table both States search: the container row and a model tab page (rows 500 + k of [page+300], 5 rows, wrap).
    mr::Rule child{};
    child.name = "model_tab_page", child.hook = mr::Hook::MixinFill, child.page_vt = 0x60000010, child.page_off = 28;
    child.row = mr::kMixinRow, child.col = mr::kNoAxis, child.pad_table = true;
    child.cells.layout_off = 300, child.cells.first = 500, child.cells.row_step = 1, child.cells.settled = true;
    const mr::Rule T2[2] = {Planted(C), Planted(child)};
    const uint32_t PC = 0x58000000, OC = PC + 28, XC = 0x59000000, PK = 0x5A000000, OK = PK + 28, XK = 0x5B000000;
    put(PC, 0x82042C30), put(PC + 296, XC), put(PC + 316, 0);
    put(PK, 0x60000010), put(PK + 300, XK), put(OK + mr::kMPadSlot, 0);
    put(OK + mr::kMRow, 0), put(OK + mr::kMRows, 5), put(OK + mr::kMRowWrap, 1), put(OK + mr::kMRowOn, 1);
    g_drawn.clear();
    for (int k = 0; k < 3; ++k) g_drawn[{XC, 14 + k}] = BoxAt(656.0f + 16.0f * float(k), 84, 16, 16);
    g_drawn[{XC, 20}] = BoxAt(623, 84, 22, 16), g_drawn[{XC, 21}] = BoxAt(715, 84, 22, 16);
    for (int k = 0; k < 5; ++k) g_drawn[{XK, 500 + k}] = BoxAt(400, 200.0f + 40.0f * float(k), 400, 36);
    mr::State s, s2;
    s.table = T2, s.table_count = 2;
    s2.table = T2, s2.table_count = 2, s2.side = true;
    // One tick: the tab page's fill, then the container's (each its own State, as the SDK's OnFill notes both).
    int rbs = 0, lbs = 0, downs = 0, ups = 0;
    const auto tick = [&] {
      env.frame++;
      put(OK + mr::kMPressWord, 0);
      mr::NoteFill(s, env, OK), mr::NoteFill(s2, env, OK);
      const mr::StepResult a = mr::Step(s, env, OK);
      put(OK + mr::kMPressWord, a.bits);
      downs += (a.bits & mr::kDown) != 0, ups += (a.bits & mr::kUp) != 0;
      g_page = Page::Column;  // (the row move: reuse the generic step on the row word)
      {
        const int n = int(rd(OK + mr::kMRows));
        int r = int(rd(OK + mr::kMRow));
        if (a.bits & mr::kDown) r = r + 1 >= n ? 0 : r + 1;
        if (a.bits & mr::kUp) r = r - 1 < 0 ? n - 1 : r - 1;
        put(OK + mr::kMRow, uint32_t(r));
      }
      put(OC + mr::kMPressWord, 0);
      mr::NoteFill(s, env, OC), mr::NoteFill(s2, env, OC);
      const mr::StepResult b = mr::Step(s2, env, OC);
      put(OC + mr::kMPressWord, b.bits);
      rbs += (b.bits & mr::kRb) != 0, lbs += (b.bits & mr::kLb) != 0;
      g_page = Page::Container, g_tab_word = 316;
      PageReacts(OC, PC);
    };
    tick();
    CHECK(s.rule.load() == 1, "(side) the page State's rule %d (want the tab page, 1)", s.rule.load());
    CHECK(s2.rule.load() == 0, "(side) the side State's rule %d (want the container, 0)", s2.rule.load());
    CHECK(mr::Hover(s, env, 500, 200 + 3 * 40 + 10), "(side) the hover on the tab page's row 3 not taken");
    CHECK(mr::Click(s2, env, 656 + 32 + 5, 90), "(side) a click on the container's dot 2 not taken");
    for (int f = 0; f < 12; ++f) tick();
    CHECK(rd(PC + 316) == 2 && rbs == 2 && lbs == 0, "(side) container: tab %u, RB x%d LB x%d (want tab 2 by RB x2)", rd(PC + 316), rbs, lbs);
    // The tab page's rows wrap over 5 (its wrap word 1): 0 -> 3 is the short way, UP x2 (0 -> 4 -> 3).
    CHECK(rd(OK + mr::kMRow) == 3 && ups == 2 && downs == 0, "(side) the tab page's hover walk: row %u, UP x%d DOWN x%d (want row 3 by UP x2)",
          rd(OK + mr::kMRow), ups, downs);
    // An LB label click: one LB.
    rbs = lbs = 0;
    CHECK(mr::Click(s2, env, 630, 90), "(side) a click on the LB label not taken");
    for (int f = 0; f < 4; ++f) tick();
    CHECK(rd(PC + 316) == 1 && lbs == 1 && rbs == 0, "(side) LB label: tab %u, LB x%d (want tab 1 by one LB)", rd(PC + 316), lbs);
    // A strip aim left pending (its action replaced before a fill stepped it: no tick between the clicks), then the RB label: one RB,
    // the old aim is not walked (it would turn the tab on to 0 by LB).
    rbs = lbs = 0;
    CHECK(mr::Click(s2, env, 656 + 5, 90), "(side) a click on the container's dot 0 not taken");
    CHECK(mr::Click(s2, env, 720, 90), "(side) a click on the RB label not taken");
    for (int f = 0; f < 6; ++f) tick();
    CHECK(rd(PC + 316) == 2 && rbs == 1 && lbs == 0, "(side) RB label after a replaced strip aim: tab %u, RB x%d LB x%d (want tab 2 by one RB)",
          rd(PC + 316), rbs, lbs);
    // The same with a click on the current tab (dot 2): nothing pressed.
    rbs = lbs = 0;
    CHECK(mr::Click(s2, env, 656 + 5, 90), "(side) a click on the container's dot 0 not taken (2)");
    CHECK(mr::Click(s2, env, 656 + 32 + 5, 90), "(side) a click on the current tab's dot 2 not taken");
    for (int f = 0; f < 6; ++f) tick();
    CHECK(rd(PC + 316) == 2 && rbs + lbs == 0, "(side) the current tab after a replaced strip aim: tab %u, RB x%d LB x%d (want tab 2, none)",
          rd(PC + 316), rbs, lbs);
  }

  std::printf(g_fail ? "mouse_tabstrip_unit: %d FAIL\n" : "mouse_tabstrip_unit: PASS (%d)\n", g_fail);
  return g_fail ? 1 : 0;
}
