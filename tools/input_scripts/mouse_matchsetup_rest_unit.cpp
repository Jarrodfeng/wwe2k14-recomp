// S114 MATCHSETUPREST: unit for the finisher pop-up's LB / RB / LT / RT glyphs (src\mouse_rules\matchsetup_popup.h FinisherPopupTab,
// the core's Adapter::tab and the LT / RT press in src\mouse_mixin_page_rules.h Click / StepOnce) and the Match Up picture panel
// (src\mouse_rules\matchsetup.h MatchUpPictureElement, its row in matchsetup.inc).
// Pure: planted guest words and planted drawn boxes, no game, no SDK. Build: pwsh -NoProfile -File
// tools\input_scripts\build_mouse_matchsetup_rest_unit.ps1; run .\out\tools\mouse_matchsetup_rest_unit.exe (exit 0 = all pass).
// Plant (must FAIL, the old behaviour): no_tab  the finisher row without its adapter (a click on a glyph was the pop-up's A).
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
  std::map<int32_t, mr::Box> drawn;  // element (index or number, as the rule names it) -> its drawn box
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
  // As the SDK Env (src\mouse_mixin_page.h TabBox / TriggerBox): the indicator element's drawn box.
  mr::Box TabBox(const mr::Rule& r, uint32_t page, uint32_t, bool rb) const {
    return ElementBox(r, page, mr::TabElement(*this, r, page, rb));
  }
  mr::Box TriggerBox(const mr::Rule& r, uint32_t page, uint32_t, bool rt) const {
    return ElementBox(r, page, mr::TriggerElement(*this, r, page, rt));
  }
};

// The pop-up's layout: element array at kArr (index i at kArr + 192 i); the pop-up's group 2 starts at element 100; child k's item
// node holds its parts from element kParts + 20 k (part c = index kParts + 20 k + c).
constexpr uint32_t kPage = 0x40000000u, kX = 0x41000000u, kGroups = 0x41100000u, kArr = 0x42000000u, kNodes = 0x43000000u;
constexpr int32_t kGroup = 2, kFirstChild = 100, kParts = 400;
static int32_t PartIndex(int32_t k, int32_t c) { return kParts + 20 * k + c; }

static void PlantPopup(Env& e) {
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
  e.w[mr::kPadTable + 0] = mr::kUp, e.w[mr::kPadTable + 4] = mr::kRight, e.w[mr::kPadTable + 8] = mr::kDown,
  e.w[mr::kPadTable + 12] = mr::kLeft;
}

static std::vector<mr::Rule> g_table;
static void Fill(mr::State& s, Env& e, uint32_t obj) {
  s.table = g_table.data(), s.table_count = int(g_table.size());
  mr::NoteFill(s, e, obj);
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  for (int i = 0; i < mr::kRuleCount; ++i) {
    mr::Rule r = mr::kRules[i];
    if (g_plant == "no_tab" && std::strcmp(r.name, "select_popup_bed8") == 0) r.adapter = nullptr;
    g_table.push_back(r);
  }

  {  // The finisher pop-up (0x8203BED8): its element is child [+236] (10 = CharSet_03L); glyph parts 4 LB, 5 RB, 8 LT, 9 RT.
    Env e;
    PlantPopup(e);
    e.w[kPage] = ms::kPopupBed8Vt;
    e.w[kPage + ms::kFinisherChild] = 10;
    e.drawn[PartIndex(10, ms::kFinisherLbGlyph)] = mr::Box{400, 300, 430, 330, true};
    e.drawn[PartIndex(10, ms::kFinisherRbGlyph)] = mr::Box{520, 300, 550, 330, true};
    e.drawn[PartIndex(10, ms::kFinisherLtGlyph)] = mr::Box{560, 300, 590, 330, true};
    e.drawn[PartIndex(10, ms::kFinisherRtGlyph)] = mr::Box{700, 300, 730, 330, true};
    struct Case { float x; uint32_t bit; const char* name; };
    for (const Case c : {Case{415, mr::kLb, "LB"}, Case{535, mr::kRb, "RB"}, Case{575, mr::kLt, "LT"}, Case{715, mr::kRt, "RT"}}) {
      mr::State s;
      Fill(s, e, kPage);
      CHECK(mr::Up(s, e), "(finisher) the pop-up's fill found no rule");
      CHECK(mr::Click(s, e, c.x, 315), "(finisher) a click on the %s glyph was not taken", c.name);
      const mr::StepResult st = mr::Step(s, e, kPage);
      CHECK(st.bits == c.bit, "(finisher) %s glyph: press %x, want %x", c.name, st.bits, c.bit);
    }
    mr::State s;
    Fill(s, e, kPage);
    CHECK(mr::Click(s, e, 1100, 650), "(finisher) a click elsewhere was not taken (it must be A)");
    const mr::StepResult st = mr::Step(s, e, kPage);
    CHECK(st.bits == mr::kAccept, "(finisher) elsewhere: press %x, want A", st.bits);
    // Another participant's element (child 12 = CharSet_03CC): the glyphs move with it, the old boxes are no glyph.
    e.w[kPage + ms::kFinisherChild] = 12;
    e.drawn.clear();
    e.drawn[PartIndex(12, ms::kFinisherRtGlyph)] = mr::Box{900, 500, 930, 530, true};
    e.drawn[PartIndex(10, ms::kFinisherRtGlyph)] = mr::Box{700, 300, 730, 330, true};
    mr::State t;
    Fill(t, e, kPage);
    CHECK(mr::Click(t, e, 915, 515), "(finisher, child 12) the RT glyph was not taken");
    CHECK(mr::Step(t, e, kPage).bits == mr::kRt, "(finisher, child 12) RT glyph: want RT");
    mr::State u;
    Fill(u, e, kPage);
    CHECK(mr::Click(u, e, 715, 315), "(finisher, child 12) a click on child 10's old glyph was not taken");
    CHECK(mr::Step(u, e, kPage).bits == mr::kAccept, "(finisher, child 12) child 10's glyph is no glyph now: want A");
  }

  {  // The Match Up picture panel (page 0x820397C0, mixin +44): state 2, element 23 shown (22 / 24 hidden: +144 = 1).
    Env e;
    constexpr uint32_t kM = 0x44000000u, kRX = 0x45000000u, kRArr = 0x46000000u;
    const uint32_t obj = kPage + 44;
    e.w[0x839294B4u] = kM, e.w[kM + 64] = kRX;
    e.w[kRX + mr::kLayElems] = kRArr, e.w[kRX + mr::kLayElemCount] = 200;
    e.w[kRArr + mr::kLayElemStride * 22 + 144] = 1, e.w[kRArr + mr::kLayElemStride * 24 + 144] = 1;
    e.w[kPage] = ms::kMatchUpVt, e.w[kPage + ms::kMatchUpState] = 2;
    e.w[mr::kPadTable + 4] = mr::kRight, e.w[mr::kPadTable + 12] = mr::kLeft;
    e.drawn[23] = mr::Box{216, 42, 472, 258, true};
    mr::State s;
    Fill(s, e, obj);
    CHECK(mr::Up(s, e), "(match up) the panel's fill found no rule in state 2");
    // S114 ARROWS (+ review): the panel draws no arrows (RRLM group 2) and has no cursor to select first (StepsWhenSelected), so a
    // click on the picture, either half, is one RIGHT (the next entry), never the old half rule's LEFT.
    CHECK(mr::Click(s, e, 250, 150), "(match up) a click on the picture's left half was not taken");
    CHECK(mr::Unpack(s.want.load()).val == mr::kValRight, "(match up) left half: want one RIGHT");
    CHECK(mr::Step(s, e, obj).bits == mr::kRight, "(match up) left half: press, want RIGHT");
    s.want = 0;
    CHECK(mr::Click(s, e, 450, 150), "(match up) a click on the picture's right half was not taken");
    CHECK(mr::Step(s, e, obj).bits == mr::kRight, "(match up) right half: press, want RIGHT");
    s.want = 0;
    CHECK(!mr::Click(s, e, 900, 600), "(match up) a click off the picture was taken");
    e.w[kPage + ms::kMatchUpState] = 1;  // another state: LEFT / RIGHT are not the panel's (sub_828714E8 leaves +52)
    mr::State t;
    Fill(t, e, obj);
    CHECK(!mr::Click(t, e, 250, 150), "(match up) state 1 took a click");
  }

  if (g_fail) {
    std::printf("mouse_matchsetup_rest_unit%s%s: %d FAIL\n", g_plant.empty() ? "" : " plant ", g_plant.c_str(), g_fail);
    return 1;
  }
  std::printf("mouse_matchsetup_rest_unit: all pass\n");
  return 0;
}
