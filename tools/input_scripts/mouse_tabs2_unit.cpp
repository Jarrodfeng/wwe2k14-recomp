// S114 TABS2: unit for the two tab pages TABSTRIP left and the core's wheel on a strip (src/mouse_mixin_page_rules.h
// Rule::wheel_strip, StripBits):
//   (0) the rows' facts: universe_rankings_tabs (src/mouse_rules/universe_a.inc), manual_pages_lb_rb / manual_pages_left_right
//       (src/mouse_rules/titles_b.inc); every field before Strip as before (rows are positional);
//   (1) Universe RANKINGS 10042 (page vt 0x82042AE0, mixin at +28), state 0 of page + 3228: LB / RB (sub_828D10F0 / sub_828D1110 ->
//       sub_828D1020) step page + 21276 over 6 titles, wrapping, skipping a title whose id [page + 21248 + 4k] is 255; title k's dot
//       is element 772 + its RANK among the non-empty titles (sub_828CFAC8 -> sub_828B1570 / sub_828B0C88, table 0x82042830) of the
//       UM14 layout [page + 308]; LB / RB labels 770 / 771. A click on title 3's dot (titles 1 and 4 empty) from title 0 = RB x2;
//       on title 0's from 3 = LB x2; the LB label = one LB; in state 2 the page is the contender row's, in state 1 no row's;
//   (2) IN-GAME MANUAL 9809 (page vt 0x8203C540, mixin at +44): its update sub_828955A0 turns page + 384 on LB (-1, 0 -> 13) / RB
//       (+1, 13 -> 0); page dot k = element 72 + k, LB / RB labels 70 / 71 of [page + 264] (sub_82895330; IGML record 19). A click
//       on dot 9 = RB x9; the LB label = one LB; the wheel = RB per notch down, LB per notch up (Rule::wheel_strip);
//   (3) IN-GAME MANUAL 9813 (page vt 0x8203C738, mixin at +44): its update sub_82895E58 turns page + 384 on the pad table's RIGHT
//       (+1, 8 -> 0) / LEFT (-1, 0 -> 8) of the mixin's pad slot [page + 56] (0x8200F510 + 16 x slot, words 1 / 3); icon k = element
//       20 + k of [page + 264] (sub_82895800; IGML record 18). On pad slot 1 (the stick bits 0x20000 / 0x80000) a click on icon 5 =
//       five 0x20000 presses (StripBits: kTabRight = the slot's RIGHT); the wheel = one RIGHT per notch down (wheel_pages).
// Pure: planted guest words, planted boxes keyed by (layout, element), no game, no SDK.
//   mouse_tabs2_unit                 run every case (exit 0 = all pass)
//   mouse_tabs2_unit --plant NAME    NAME = wheel_strip_off (Rule::wheel_strip read as false: the core before this lane) | rank_off
//                                    (the rankings row without its adapter: tab k = no element) | dirs_raw (the 9813 row's strip
//                                    presses kRight / kLeft as bits, not through the pad slot) | rows_missing (the rows not in
//                                    kRules): the checks must SEE the plant, so it exits 1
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
  if (g_plant == "wheel_strip_off") p.wheel_strip = false;
  if (g_plant == "rank_off" && p.page_vt == 0x82042AE0u && p.strip.word) p.adapter = nullptr;
  if (g_plant == "dirs_raw" && p.strip.next == mr::kTabRight) p.strip.next = mr::kRight, p.strip.prev = mr::kLeft;
  return p;
}
static mr::Rule g_rules[mr::kRuleCount];
static void PlantTable() {
  for (int i = 0; i < mr::kRuleCount; ++i) g_rules[i] = Planted(mr::kRules[i]);
}
static int RuleIndex(const char* name) {
  if (g_plant == "rows_missing") return -1;
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].name && std::strcmp(mr::kRules[i].name, name) == 0) return i;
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

// The pad table 0x8200F510 as the image holds its first two slots (q words 0x8200F510): slot 0 the d-pad bits, slot 1 the stick's.
static void PlantPadTable() {
  put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
  put(mr::kPadTable + 16, 0x10000), put(mr::kPadTable + 20, 0x20000), put(mr::kPadTable + 24, 0x40000), put(mr::kPadTable + 28, 0x80000);
}

// The pages' reactions to the press word after each fill.
enum class Page { Rankings, Manual9809, Manual9813 };
static Page g_page = Page::Rankings;
static void PageReacts(uint32_t obj, uint32_t page) {
  const uint32_t press = rd(obj + mr::kMPressWord);
  if (g_page == Page::Rankings) {  // sub_828D10F0 / sub_828D1110: state 0 only; sub_828D1020: +1 / -1 over 6, skipping id 255
    if (rd(page + 3228) != 0 || !(press & (mr::kLb | mr::kRb))) return;
    int cur = int(rd(page + 21276));
    const int d = (press & mr::kRb) ? 1 : 5;
    do cur = (cur + d) % 6;
    while (rd(page + 21248 + 4u * uint32_t(cur)) == 255u);
    put(page + 21276, uint32_t(cur));
    return;
  }
  int cur = int(int32_t(rd(page + 384)));
  if (g_page == Page::Manual9809) {  // sub_828955A0: LB (0x100) -1, below 0 -> 13; RB (0x200) +1, 14 -> 0 (page + 100 = mixin + 56)
    if (press & mr::kLb) cur = cur - 1 < 0 ? 13 : cur - 1;
    else if (press & mr::kRb) cur = cur + 1 >= 14 ? 0 : cur + 1;
    put(page + 384, uint32_t(cur));
    return;
  }
  // sub_82895E58: the pad table row of the mixin's slot [page + 56] (= mixin + 12): word 3 (LEFT) -1, 0 -> 8; word 1 (RIGHT) +1, 9 -> 0.
  const uint32_t slot = rd(page + 56);
  if (press & rd(mr::kPadTable + 16 * slot + 12)) cur = cur - 1 < 0 ? 8 : cur - 1;
  else if (press & rd(mr::kPadTable + 16 * slot + 4)) cur = cur + 1 >= 9 ? 0 : cur + 1;
  put(page + 384, uint32_t(cur));
}

struct Walk {
  int fills = 0, lbs = 0, rbs = 0, rights = 0, lefts = 0, stick_r = 0, stick_l = 0, others = 0;
  bool done = false;
};
// Fill the page until the action is done: the tick clears +56, our step, its bits into +56, the page reacts.
static Walk RunFills(mr::State& s, Env& e, uint32_t obj, uint32_t page, int max_fills) {
  Walk w;
  for (int f = 0; f < max_fills && !w.done; ++f) {
    e.frame++;
    put(obj + mr::kMPressWord, 0), put(obj + mr::kMHeldWord, 0);
    mr::NoteFill(s, e, obj);
    const mr::StepResult st = mr::Step(s, e, obj);
    put(obj + mr::kMPressWord, st.bits);
    ++w.fills;
    if (st.bits & mr::kLb) ++w.lbs;
    if (st.bits & mr::kRb) ++w.rbs;
    if (st.bits & mr::kRight) ++w.rights;
    if (st.bits & mr::kLeft) ++w.lefts;
    if (st.bits & 0x20000u) ++w.stick_r;
    if (st.bits & 0x80000u) ++w.stick_l;
    if (st.bits & ~(mr::kLb | mr::kRb | mr::kRight | mr::kLeft | 0x20000u | 0x80000u)) ++w.others;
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

  // ---- (0) the rows' facts (positional: every flag before Strip false, the Strip and the late fields as carried).
  const int ri = RuleIndex("universe_rankings_tabs"), ci = RuleIndex("universe_rankings_contenders");
  const int mi = RuleIndex("manual_pages_lb_rb"), ni = RuleIndex("manual_pages_left_right");
  CHECK(ri >= 0 && ci >= 0 && mi >= 0 && ni >= 0, "(rows) rankings tabs %d / contenders %d / manual 9809 %d / manual 9813 %d", ri, ci, mi, ni);
  if (ri >= 0) {
    const mr::Rule& R = mr::kRules[ri];
    CHECK(R.page_vt == 0x82042AE0u && R.page_off == 28 && R.row.cur == 0 && R.col.cur == 0 && R.cells.layout_off == 308 &&
              R.cells.first == -1 && R.cells.lb_element == 770 && R.cells.rb_element == 771 && R.cells.settled &&
              R.gate_off == 3228 && R.gate_states == 1ull && R.adapter && R.adapter->strip,
          "(row) universe_rankings_tabs: the earlier fields");
    CHECK(R.value.bar == -1 && !R.edge_paging && !R.whole_screen && !R.held_walk && !R.wheel_pages && !R.accept_elsewhere &&
              !R.held_press && !R.side && !R.wheel_strip,
          "(row) universe_rankings_tabs: a flag set (positional shift)");
    CHECK(R.strip.next == mr::kRb && R.strip.prev == mr::kLb && R.strip.ind_count == 0 && R.strip.word == 21276 && R.strip.count == 6,
          "(row) universe_rankings_tabs strip");
  }
  if (mi >= 0) {
    const mr::Rule& M = mr::kRules[mi];
    CHECK(M.page_vt == 0x8203C540u && M.page_off == 44 && M.row.cur == 0 && M.col.cur == 0 && M.cells.layout_off == 264 &&
              M.cells.lb_element == 70 && M.cells.rb_element == 71 && M.cells.settled && M.gate_states == 0 && !M.adapter,
          "(row) manual_pages_lb_rb: the earlier fields");
    CHECK(!M.edge_paging && !M.whole_screen && !M.held_walk && !M.wheel_pages && !M.accept_elsewhere && !M.held_press && !M.side &&
              M.wheel_strip,
          "(row) manual_pages_lb_rb: flags (want wheel_strip only)");
    CHECK(M.strip.next == mr::kRb && M.strip.prev == mr::kLb && M.strip.word == 384 && M.strip.first == 72 && M.strip.step == 1 &&
              M.strip.count == 14,
          "(row) manual_pages_lb_rb strip");
  }
  if (ni >= 0) {
    const mr::Rule& N = mr::kRules[ni];
    CHECK(N.page_vt == 0x8203C738u && N.page_off == 44 && N.pad_table && N.cells.layout_off == 264 && N.cells.lb_element == -1 &&
              N.cells.rb_element == -1 && N.cells.settled && !N.adapter,
          "(row) manual_pages_left_right: the earlier fields");
    CHECK(!N.edge_paging && !N.whole_screen && !N.held_walk && N.wheel_pages && !N.accept_elsewhere && !N.held_press && !N.side &&
              !N.wheel_strip,
          "(row) manual_pages_left_right: flags (want wheel_pages only)");
    CHECK(N.strip.next == mr::kTabRight && N.strip.prev == mr::kTabLeft && N.strip.word == 384 && N.strip.first == 20 &&
              N.strip.count == 9,
          "(row) manual_pages_left_right strip");
  }

  // ---- (1) RANKINGS: titles 1 and 4 empty (id 255), so titles 0, 2, 3, 5 are ranks 0..3 = dots 772..775.
  if (ri >= 0 && ci >= 0) {
    const uint32_t P = 0x50000000, obj = P + 28, X = 0x51000000;
    put(P, 0x82042AE0u), put(P + 308, X), put(P + 3228, 0), put(P + 21276, 0), put(P + 21272, 4);
    const uint32_t ids[6] = {3, 255, 7, 9, 255, 12};
    for (int k = 0; k < 6; ++k) put(P + 21248 + 4u * uint32_t(k), ids[k]);
    g_page = Page::Rankings;
    g_drawn.clear();
    for (int r = 0; r < 4; ++r) g_drawn[{X, 772 + r}] = BoxAt(696.0f + 16.0f * float(r), 200, 16, 16);  // centred by +120 (sub_828B1570)
    g_drawn[{X, 770}] = BoxAt(640, 200, 30, 16), g_drawn[{X, 771}] = BoxAt(770, 200, 30, 16);
    mr::State s;
    s.table = g_rules, s.table_count = mr::kRuleCount;
    mr::NoteFill(s, env, obj);
    CHECK(s.rule.load() == ri, "(rankings) state 0: the page's rule %d (want the tabs row %d)", s.rule.load(), ri);
    // title k's element: the adapter maps an empty title to none, a title to 772 + its rank
    const mr::Rule& T = g_rules[ri];
    CHECK(mr::StripElement(env, T, P, 0) == 772 && mr::StripElement(env, T, P, 1) == -1 && mr::StripElement(env, T, P, 3) == 774 &&
              mr::StripElement(env, T, P, 5) == 775,
          "(rankings) title -> dot: %d %d %d %d (want 772 -1 774 775)", mr::StripElement(env, T, P, 0), mr::StripElement(env, T, P, 1),
          mr::StripElement(env, T, P, 3), mr::StripElement(env, T, P, 5));
    CHECK(mr::Click(s, env, 696 + 32 + 5, 205), "(rankings) a click on title 3's dot (rank 2) not taken");
    Walk w = RunFills(s, env, obj, P, 30);
    CHECK(w.done && w.rbs == 2 && w.lbs == 0 && w.others == 0 && rd(P + 21276) == 3,
          "(rankings) 0 -> 3: RB x%d LB x%d other %d, tab %u (want RB x2: title 1 skipped, tab 3)", w.rbs, w.lbs, w.others, rd(P + 21276));
    CHECK(mr::Click(s, env, 696 + 5, 205), "(rankings) a click on title 0's dot not taken");
    w = RunFills(s, env, obj, P, 30);
    CHECK(w.done && w.lbs == 2 && w.rbs == 0 && rd(P + 21276) == 0, "(rankings) 3 -> 0: LB x%d RB x%d, tab %u (want LB x2, tab 0)", w.lbs,
          w.rbs, rd(P + 21276));
    CHECK(mr::Click(s, env, 645, 205), "(rankings) a click on the LB label not taken");
    w = RunFills(s, env, obj, P, 10);
    CHECK(w.done && w.lbs == 1 && w.rbs == 0 && rd(P + 21276) == 5, "(rankings) LB label: LB x%d, tab %u (want one LB, 0 -> 5)", w.lbs,
          rd(P + 21276));
    // state 2: the contender list's row; state 1: no row of this page.
    put(P + 3228, 2);
    env.frame++;
    mr::NoteFill(s, env, obj);
    CHECK(s.rule.load() == ci, "(rankings) state 2: the page's rule %d (want the contenders row %d)", s.rule.load(), ci);
    put(P + 3228, 1);
    env.frame++;
    mr::NoteFill(s, env, obj);
    CHECK(s.rule.load() != ri && s.rule.load() != ci, "(rankings) state 1: rule %d (want neither row)", s.rule.load());
  }

  // ---- (2) IN-GAME MANUAL 9809: dots 72 + k, LB / RB labels 70 / 71 of [page + 264]; the wheel turns the page by LB / RB.
  if (mi >= 0) {
    const uint32_t P = 0x52000000, obj = P + 44, X = 0x53000000;
    put(P, 0x8203C540u), put(P + 264, X), put(P + 384, 0);
    g_page = Page::Manual9809;
    g_drawn.clear();
    for (int k = 0; k < 14; ++k) g_drawn[{X, 72 + k}] = BoxAt(258.0f + 16.0f * float(k), 278, 16, 16);
    g_drawn[{X, 70}] = BoxAt(220, 278, 32, 16), g_drawn[{X, 71}] = BoxAt(490, 278, 32, 16);
    mr::State s;
    s.table = g_rules, s.table_count = mr::kRuleCount;
    mr::NoteFill(s, env, obj);
    CHECK(s.rule.load() == mi, "(9809) the page's rule %d (want %d)", s.rule.load(), mi);
    CHECK(mr::Click(s, env, 258 + 9 * 16 + 5, 285), "(9809) a click on dot 9 not taken");
    Walk w = RunFills(s, env, obj, P, 40);
    CHECK(w.done && w.rbs == 9 && w.lbs == 0 && w.others == 0 && rd(P + 384) == 9, "(9809) 0 -> 9: RB x%d LB x%d, page %u (want RB x9)",
          w.rbs, w.lbs, rd(P + 384));
    CHECK(mr::Click(s, env, 225, 285), "(9809) a click on the LB label not taken");
    w = RunFills(s, env, obj, P, 10);
    CHECK(w.done && w.lbs == 1 && rd(P + 384) == 8, "(9809) LB label: LB x%d, page %u (want one LB, page 8)", w.lbs, rd(P + 384));
    CHECK(mr::Wheel(s, env, 2), "(9809) the wheel (2 notches down) not taken");
    w = RunFills(s, env, obj, P, 10);
    CHECK(w.done && w.rbs == 2 && w.lbs == 0 && w.rights + w.lefts == 0 && rd(P + 384) == 10,
          "(9809) wheel down x2: RB x%d LB x%d RIGHT/LEFT x%d, page %u (want RB x2, page 10)", w.rbs, w.lbs, w.rights + w.lefts,
          rd(P + 384));
    CHECK(mr::Wheel(s, env, -1), "(9809) the wheel (1 notch up) not taken");
    w = RunFills(s, env, obj, P, 10);
    CHECK(w.done && w.lbs == 1 && w.rbs == 0 && rd(P + 384) == 9, "(9809) wheel up: LB x%d, page %u (want one LB, page 9)", w.lbs,
          rd(P + 384));
  }

  // ---- (3) IN-GAME MANUAL 9813 on pad slot 1: icons 20 + k of [page + 264]; the page turns on the slot's RIGHT / LEFT.
  if (ni >= 0) {
    const uint32_t P = 0x54000000, obj = P + 44, X = 0x55000000;
    put(P, 0x8203C738u), put(P + 264, X), put(P + 384, 0), put(obj + mr::kMPadSlot, 1);
    g_page = Page::Manual9813;
    g_drawn.clear();
    for (int k = 0; k < 9; ++k) g_drawn[{X, 20 + k}] = BoxAt(286.0f + 80.0f * float(k), 166, 68, 68);
    mr::State s;
    s.table = g_rules, s.table_count = mr::kRuleCount;
    mr::NoteFill(s, env, obj);
    CHECK(s.rule.load() == ni, "(9813) the page's rule %d (want %d)", s.rule.load(), ni);
    CHECK(mr::Click(s, env, 286 + 5 * 80 + 10, 200), "(9813) a click on icon 5 not taken");
    Walk w = RunFills(s, env, obj, P, 30);
    CHECK(w.done && w.stick_r == 5 && w.stick_l == 0 && w.rights + w.lefts == 0 && rd(P + 384) == 5,
          "(9813) 0 -> 5: slot RIGHT x%d slot LEFT x%d d-pad x%d, page %u (want the slot's RIGHT 0x20000 x5, page 5)", w.stick_r, w.stick_l,
          w.rights + w.lefts, rd(P + 384));
    CHECK(mr::Click(s, env, 286 + 1 * 80 + 10, 200), "(9813) a click on icon 1 not taken");
    w = RunFills(s, env, obj, P, 30);
    CHECK(w.done && w.stick_l == 4 && w.stick_r == 0 && rd(P + 384) == 1, "(9813) 5 -> 1: slot LEFT x%d RIGHT x%d, page %u (want LEFT x4)",
          w.stick_l, w.stick_r, rd(P + 384));
    CHECK(mr::Wheel(s, env, 1), "(9813) the wheel (1 notch down) not taken");
    w = RunFills(s, env, obj, P, 10);
    CHECK(w.done && w.stick_r == 1 && rd(P + 384) == 2, "(9813) wheel down: slot RIGHT x%d, page %u (want one, page 2)", w.stick_r,
          rd(P + 384));
  }

  // ---- (5) review: a layout with the getter's id remap ([X+40] and [X+48] set: sub_823BF6B8 -> sub_82411690). Every number these
  // rows use is one the game's own draws pass to the getter as a key (sub_828B0D10 / sub_828B1570 / sub_828B0C88: 770..777 of the
  // table 0x82042830; sub_8226ECA8 from sub_82895330: 72 + k; sub_823C2328 from sub_82895800: 20 + k), so each row resolves it as
  // the getter does (Cells::remap kRemapKey), never refuses it (no box at all).
  {
    const uint32_t X = 0x56000000, M = 0x56100000, recs = 0x56200000;
    put(X + mr::kLayElems, 0x56300000), put(X + mr::kLayElemCount, 200), put(X + mr::kLayById, 1), put(X + mr::kLayRemap, M);
    const uint32_t keys[5] = {770, 774, 70, 81, 25};
    put(M, recs), put(M + 8, 5);
    for (uint32_t j = 0; j < 5; ++j) put(recs + 8 * j, keys[j]), put(recs + 8 * j + 4, 30 + j);
    if (ri >= 0) {
      const mr::Rule& R = mr::kRules[ri];
      CHECK(mr::LayoutIndex(env, X, R.cells.lb_element, R.cells.remap) == 30 && mr::LayoutIndex(env, X, 774, R.cells.remap) == 31,
            "(remap) rankings: LB %d dot 774 %d (want 30 / 31: the keys resolved as the getter does)",
            mr::LayoutIndex(env, X, R.cells.lb_element, R.cells.remap), mr::LayoutIndex(env, X, 774, R.cells.remap));
    }
    if (mi >= 0) {
      const mr::Rule& R = mr::kRules[mi];
      CHECK(mr::LayoutIndex(env, X, R.cells.lb_element, R.cells.remap) == 32 && mr::LayoutIndex(env, X, R.strip.first + 9, R.cells.remap) == 33,
            "(remap) 9809: LB %d dot 9 %d (want 32 / 33)", mr::LayoutIndex(env, X, R.cells.lb_element, R.cells.remap),
            mr::LayoutIndex(env, X, R.strip.first + 9, R.cells.remap));
    }
    if (ni >= 0) {
      const mr::Rule& R = mr::kRules[ni];
      CHECK(mr::LayoutIndex(env, X, R.strip.first + 5, R.cells.remap) == 34, "(remap) 9813: icon 5 %d (want 34)",
            mr::LayoutIndex(env, X, R.strip.first + 5, R.cells.remap));
    }
  }

  // ---- (4) the strip rows, counted (TABSTRIP's 2 + these 3).
  int with_strip = 0, with_wheel_strip = 0;
  for (int i = 0; i < mr::kRuleCount; ++i) with_strip += mr::kRules[i].strip.next != 0, with_wheel_strip += mr::kRules[i].wheel_strip;
  CHECK(with_strip == 5 && with_wheel_strip == 1, "(rows) %d rows with a strip (want 5), %d with wheel_strip (want 1)", with_strip,
        with_wheel_strip);

  std::printf(g_fail ? "mouse_tabs2_unit: %d FAIL\n" : "mouse_tabs2_unit: PASS (%d)\n", g_fail);
  return g_fail ? 1 : 0;
}
