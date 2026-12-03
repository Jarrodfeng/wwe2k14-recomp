// S114 SELECTPICK: unit for the superstar select screen's option pop-ups (src\mouse_rules\matchsetup_popup.h, their rows in
// src\mouse_rules\matchsetup.inc, the core's Rule::accept_elsewhere in src\mouse_mixin_page_rules.h Click).
// Jarrod's rule: while a picked superstar's pop-up has the input, a click INSIDE its options changes that option and a click ANYWHERE
// else is the pop-up's A; with no pop-up up the click is not the page's (the listener's superstar grid takes it, as before).
// Pure: planted guest words (the pop-up, its layout X, group table, element item node and parts) and planted drawn boxes keyed by
// the element index, no game, no SDK. Build: pwsh -NoProfile -File tools\input_scripts\build_mouse_select_popup_unit.ps1; run
// .\out\tools\mouse_select_popup_unit.exe (exit 0 = all pass). Plants (each must FAIL, the old code's behaviour):
//   no_rows       the table without the select_popup rows (before S114 SELECTPICK: no rule finds the pop-up, the click is dropped)
//   no_elsewhere  the rows without accept_elsewhere (the old core: a click off every cell is not taken)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace ms = wwe2k14::mouse_mixin_page_rules::matchsetup;

static int g_fail = 0;
static std::string g_plant;
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
    }                                          \
  } while (0)

struct Env {
  std::map<uint32_t, uint32_t> w;
  std::map<int32_t, mr::Box> drawn;  // element index -> its drawn box (the recorder's, here planted)
  uint64_t frame = 100;
  uint32_t Rd(uint32_t a) const {
    auto it = w.find(a);
    return it == w.end() ? 0u : it->second;
  }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return false; }
  bool ScriptBusy() const { return false; }
  mr::Box ElementBox(const mr::Rule&, uint32_t, int32_t element) const {
    auto it = drawn.find(element);
    return it == drawn.end() ? mr::Box{} : it->second;
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const {
    return mr::DrawnCellBox(*this, r, page, col, row);
  }
  mr::Box TabBox(const mr::Rule&, uint32_t, uint32_t, bool) const { return {}; }
};

// The layout: element array at kArr (index i at kArr + 192 i), the pop-up's group 2 starts at element 100; child k's item node
// holds its parts from element kParts + 20 k (part c = index kParts + 20 k + c).
constexpr uint32_t kPage = 0x40000000u, kX = 0x41000000u, kGroups = 0x41100000u, kArr = 0x42000000u, kNodes = 0x43000000u;
constexpr int32_t kGroup = 2, kFirstChild = 100, kParts = 400;
static int32_t PartIndex(int32_t k, int32_t c) { return kParts + 20 * k + c; }

static void PlantLayout(Env& e) {
  e.w[kPage + ms::kPopupLayout] = kX, e.w[kPage + ms::kPopupGroup] = uint32_t(kGroup);
  e.w[kX + mr::kLayGroups] = kGroups, e.w[kX + mr::kLayGroupCount] = 4;
  e.w[kX + mr::kLayElems] = kArr, e.w[kX + mr::kLayElemCount] = 1000;
  const uint32_t row = kGroups + mr::kLayGroupStride * uint32_t(kGroup);
  e.w[row] = 30, e.w[row + 4] = kArr + mr::kLayElemStride * uint32_t(kFirstChild);
  for (int32_t k = 0; k < 30; ++k) {
    const uint32_t E = kArr + mr::kLayElemStride * uint32_t(kFirstChild + k), node = kNodes + 0x1000u * uint32_t(k);
    e.w[E + ms::kPopupElItem] = node;
    e.w[node + mr::kNodeChildCount] = 12;
    e.w[node + mr::kNodeChildren] = kArr + mr::kLayElemStride * uint32_t(PartIndex(k, 0));
  }
  // the pad table row of slot 0: up, right, down, left (the mixin's +12 = 0)
  e.w[mr::kPadTable + 0] = mr::kUp, e.w[mr::kPadTable + 4] = mr::kRight, e.w[mr::kPadTable + 8] = mr::kDown,
  e.w[mr::kPadTable + 12] = mr::kLeft;
}

static int RuleIndex(const mr::Rule* t, int n, const char* name) {
  for (int i = 0; i < n; ++i)
    if (std::strcmp(t[i].name, name) == 0) return i;
  return -1;
}

static std::vector<mr::Rule> g_table;

// A state over the table under test, the pop-up's fill noted (as mouse_mixin_page::OnFill does at its fill).
static void Fill(mr::State& s, Env& e) {
  s.table = g_table.data(), s.table_count = int(g_table.size());
  mr::NoteFill(s, e, kPage);
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  for (int i = 0; i < mr::kRuleCount; ++i) {
    mr::Rule r = mr::kRules[i];
    const bool popup = std::strncmp(r.name, "select_popup", 12) == 0;
    if (popup && g_plant == "no_rows") continue;
    if (g_plant == "no_elsewhere") r.accept_elsewhere = false;
    g_table.push_back(r);
  }
  const mr::Rule* T = mr::kRules;
  const int N = mr::kRuleCount;
  for (const char* n : {"select_popup_list", "select_popup_yesno", "select_popup_attire", "select_popup_bcf8", "select_popup_bed8",
                        "select_popup_child", "select_popup_child2"})
    CHECK(RuleIndex(T, N, n) >= 0, "shipped row %s is missing", n);

  {  // The list pop-up (USER / COM / USER/COM: 3 rows): a click on a row walks there and presses A; anywhere else = A.
    Env e;
    PlantLayout(e);
    e.w[kPage] = ms::kPopupListVt;
    e.w[kPage + mr::kMRow] = 0, e.w[kPage + mr::kMRows] = 3, e.w[kPage + mr::kMRowWrap] = 1, e.w[kPage + mr::kMRowOn] = 1;
    for (int r = 0; r < 3; ++r) {
      const float y = 300.f + 40.f * float(r);
      e.drawn[PartIndex(ms::kListThreeRows, ms::kListFirstLabel + r)] = mr::Box{500, y, 700, y + 30, true};
    }
    mr::State s;
    Fill(s, e);
    CHECK(mr::Up(s, e), "(list) the pop-up's fill found no rule");
    CHECK(mr::Click(s, e, 600, 395), "(list) a click on row 2 was not taken");
    mr::Want w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.click && w.row == 2 && w.val == mr::kValNone, "(list) row 2: valid %d click %d row %d", int(w.valid),
          int(w.click), w.row);
    mr::StepResult st = mr::Step(s, e, kPage);
    CHECK(st.bits == mr::kUp, "(list) 0 -> 2 of 3 (wrap): press %x, want UP %x", st.bits, mr::kUp);
    e.w[kPage + mr::kMRow] = 2;
    st = mr::Step(s, e, kPage);
    CHECK(st.bits == mr::kAccept && st.done, "(list) on row 2: press %x done %d, want A", st.bits, int(st.done));
    s.want = 0;
    CHECK(mr::Click(s, e, 100, 100), "(list) a click off the rows was not taken (it must be the pop-up's A)");
    w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.click && w.row < 0 && w.col < 0, "(list) off the rows: row %d col %d (want the -1 cell)", w.row, w.col);
    st = mr::Step(s, e, kPage);
    CHECK(st.bits == mr::kAccept && st.done && e.Rd(kPage + mr::kMRow) == 2, "(list) off the rows: press %x (want A, no walk)",
          st.bits);
    // Two rows (EASY / ADVANCED CREATION): the element is child 26, a click on row 1 is row 1.
    e.w[kPage + mr::kMRows] = 2, e.w[kPage + mr::kMRow] = 0;
    e.drawn.clear();
    e.drawn[PartIndex(ms::kListTwoRows, ms::kListFirstLabel + 1)] = mr::Box{500, 340, 700, 370, true};
    s.want = 0;
    CHECK(mr::Click(s, e, 600, 350), "(list, 2 rows) a click on row 1 was not taken");
    w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.row == 1, "(list, 2 rows) row %d, want 1", w.row);
  }
  {  // YES / NO: a click on NO walks right and presses A; anywhere else = A.
    Env e;
    PlantLayout(e);
    e.w[kPage] = ms::kPopupYesNoVt, e.w[kPage + ms::kYesNoChild] = 5;
    e.w[kPage + mr::kMCol] = 0, e.w[kPage + mr::kMCols] = 2, e.w[kPage + mr::kMColWrap] = 1, e.w[kPage + mr::kMColOn] = 1;
    e.drawn[PartIndex(5, ms::kYesNoFirstLabel)] = mr::Box{500, 400, 580, 430, true};
    e.drawn[PartIndex(5, ms::kYesNoFirstLabel + 1)] = mr::Box{620, 400, 700, 430, true};
    mr::State s;
    Fill(s, e);
    CHECK(mr::Click(s, e, 650, 415), "(yes/no) a click on NO was not taken");
    mr::Want w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.click && w.col == 1, "(yes/no) NO: col %d, want 1", w.col);
    const mr::StepResult st = mr::Step(s, e, kPage);
    CHECK(st.bits == mr::kRight, "(yes/no) YES -> NO: press %x, want RIGHT", st.bits);
    s.want = 0;
    CHECK(mr::Click(s, e, 1000, 100), "(yes/no) a click elsewhere was not taken (it must be A)");
    w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.click && w.col < 0, "(yes/no) elsewhere: col %d (want the -1 cell)", w.col);
  }
  {  // The attire chooser (S114 ARROWS): its arrows, parts 3 / 4 of its element (CharSet_08L / R's corsor01L_c / R_c), = one LEFT /
     // RIGHT (the attire changes); a click on the value text (part 6 / 7) selects only; anywhere else = A.
    Env e;
    PlantLayout(e);
    e.w[kPage] = ms::kPopupAttireVt, e.w[kPage + ms::kAttireChild] = 8, e.w[kPage + ms::kAttireColumn] = 2;
    e.w[kPage + ms::kAttireMode] = 1;  // the usual mode: a column's value is part 7 (sub_828915B8 +5C..+C8)
    e.drawn[PartIndex(8, ms::kAttireValueText)] = mr::Box{560, 400, 720, 430, true};
    e.drawn[PartIndex(8, ms::kAttireArrowL)] = mr::Box{520, 400, 544, 430, true};
    e.drawn[PartIndex(8, ms::kAttireArrowR)] = mr::Box{736, 400, 760, 430, true};
    mr::State s;
    Fill(s, e);
    CHECK(mr::Click(s, e, 748, 415), "(attire) a click on the right arrow was not taken");
    mr::Want w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.click && w.val == mr::kValRight, "(attire) right arrow: val %d, want %d", int(w.val), int(mr::kValRight));
    mr::StepResult st = mr::Step(s, e, kPage);
    CHECK(st.bits == mr::kRight && st.done, "(attire) right arrow: press %x, want RIGHT", st.bits);
    s.want = 0;
    CHECK(mr::Click(s, e, 530, 415), "(attire) a click on the left arrow was not taken");
    st = mr::Step(s, e, kPage);
    CHECK(st.bits == mr::kLeft, "(attire) left arrow: press %x, want LEFT", st.bits);
    // The value text, either half: a select, nothing pressed (the old half rule stepped it).
    for (const float x : {570.f, 700.f}) {
      s.want = 0;
      CHECK(mr::Click(s, e, x, 415), "(attire) a click on the value text at x %.0f was not taken", x);
      w = mr::Unpack(s.want.load());
      st = mr::Step(s, e, kPage);
      CHECK(w.valid && w.click && w.val == mr::kValSelect && st.bits == 0 && st.done, "(attire) value text at x %.0f: val %d, press %x",
            x, int(w.val), st.bits);
    }
    // Review SELECTPICK: the mode word +240 = 0 (sub_82892C18 +DC..+E0, the participant's record in 38..40): the draw writes the
    // column's value into part 6 (sub_828915B8 +15C), part 7 is not drawn: the value box is part 6 at every column.
    e.w[kPage + ms::kAttireMode] = 0;
    e.drawn.erase(PartIndex(8, ms::kAttireValueText));
    e.drawn[PartIndex(8, ms::kAttireZeroText)] = mr::Box{100, 600, 260, 630, true};
    s.want = 0;
    CHECK(mr::Click(s, e, 120, 615), "(attire, mode 0) a click on part 6 was not taken");
    w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.click && w.val == mr::kValSelect, "(attire, mode 0, column 2) val %d, want a select (part 6 holds the value)",
          int(w.val));
    e.w[kPage + ms::kAttireMode] = 1;
    // Another participant's element (child 9): the arrows move with it.
    e.w[kPage + ms::kAttireChild] = 9;
    e.drawn[PartIndex(9, ms::kAttireArrowR)] = mr::Box{900, 500, 930, 530, true};
    s.want = 0;
    CHECK(mr::Click(s, e, 915, 515), "(attire, child 9) a click on its right arrow was not taken");
    w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.val == mr::kValRight, "(attire, child 9) val %d, want RIGHT", int(w.val));
    e.w[kPage + ms::kAttireChild] = 8;
    s.want = 0;
    CHECK(mr::Click(s, e, 1200, 50), "(attire) a click elsewhere was not taken (it must be A)");
    st = mr::Step(s, e, kPage);
    CHECK(st.bits == mr::kAccept, "(attire) elsewhere: press %x, want A", st.bits);
  }
  {  // The pop-ups whose options are not cells (yet): a click anywhere = A.
    for (uint32_t vt : {ms::kPopupBcf8Vt, ms::kPopupBed8Vt, ms::kPopupChildVt, ms::kPopupChild2Vt}) {
      Env e;
      PlantLayout(e);
      e.w[kPage] = vt;
      mr::State s;
    Fill(s, e);
      CHECK(mr::Click(s, e, 640, 360), "(%08x) a click was not taken (it must be A)", vt);
      const mr::StepResult st = mr::Step(s, e, kPage);
      CHECK(st.bits == mr::kAccept, "(%08x) press %x, want A", vt, st.bits);
    }
  }
  {  // No pop-up up (the superstar is not picked): the click is not the page's, so the listener's grid path takes it as before.
    Env e;
    PlantLayout(e);
    e.w[kPage] = 0x82038500u;  // the select panel's own mixin class (the grid): no rule
    mr::State s;
    Fill(s, e);
    CHECK(!mr::Up(s, e) && !mr::Click(s, e, 640, 360), "(not picked) the page took a click with no pop-up up");
    e.w[kPage] = ms::kPopupBed8Vt;  // a pop-up that filled long ago (closed): not up either
    mr::State t;
    Fill(t, e);
    e.frame += mr::kSeenFrames + 1;
    CHECK(!mr::Click(t, e, 640, 360), "(not picked) a closed pop-up took a click");
  }

  if (g_fail) {
    std::printf("mouse_select_popup_unit%s%s: %d FAIL\n", g_plant.empty() ? "" : " plant ", g_plant.c_str(), g_fail);
    return 1;
  }
  std::printf("mouse_select_popup_unit: all pass\n");
  return 0;
}
