// S114 MS_MATCHSETUP_B review: unit for the tournament setup row of the matchsetup family (src\mouse_rules\matchsetup.h / .inc).
// Pure: planted guest words and planted drawn boxes, no game, no SDK. Build: pwsh -NoProfile -File
// tools\input_scripts\build_mouse_matchsetup_b_unit.ps1; run .\out\tools\mouse_matchsetup_b_unit.exe (exit 0 = all pass).
// The boxes are where the TOUL layout (q layout 31) puts them: the row labels 982..987 at x 186.., the value texts 988..992 at
// x 772..996, so a label and its value never overlap. The game's A on rows 0..4 is the page's slot 6 (sub_828AB7B0: the setup is
// accepted and left), so a click on a value row never presses A: its arrows 968 / 969 (drawn on the cursor row) step the value, its
// value text selects the row (S114 ARROWS); only row 5 (Accept) takes A.
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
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

struct Env {
  std::map<uint32_t, uint32_t> w;
  std::map<int32_t, mr::Box> drawn;  // element -> its drawn box (the recorder's, here planted)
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

static int RuleIndex(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}

int main() {
  const int ti = RuleIndex("tournament_setup");
  CHECK(ti >= 0, "tournament_setup row missing");
  if (ti < 0) return 1;
  const mr::Rule& R = mr::kRules[ti];
  Env e;
  const uint32_t page = 0x40000000u, obj = page + 28;
  e.w[page] = 0x8203E918u;
  e.w[obj + mr::kMRow] = 2, e.w[obj + mr::kMRows] = 6, e.w[obj + mr::kMRowWrap] = 1, e.w[obj + mr::kMRowOn] = 1;
  for (int k = 0; k < 6; ++k) {  // labels 982..987: x 186 .. 186 + text width, 32 px apart
    const float y = 252.f + 32.f * float(k);
    e.drawn[982 + k] = mr::Box{186, y, 400, y + 24, true};
    if (k < 5) e.drawn[988 + k] = mr::Box{820, y, 948, y + 24, true};  // the value text, centred at x 884
  }
  // The cursor row 2's arrows (the corsorSet's children 968 / 969 at x 680 / 1088: q layout 31 --el 993 --children).
  e.drawn[968] = mr::Box{668, 316, 692, 340, true}, e.drawn[969] = mr::Box{1076, 316, 1100, 340, true};
  CHECK(mr::Find(e, obj) == ti, "tournament_setup not found by its page (%d)", mr::Find(e, obj));

  mr::State s;
  s.obj = obj, s.rule = ti, s.seen = e.frame;
  const float y2 = 252.f + 32.f * 2 + 12;
  // A click on row 2's right arrow: ONE RIGHT (the page's sub_828AC5E8 steps the value); its left arrow ONE LEFT.
  CHECK(mr::Click(s, e, 1088, y2), "a click on row 2's right arrow was not taken");
  mr::Want w = mr::Unpack(s.want.load());
  CHECK(w.valid && w.click && w.row == 2 && w.val == mr::kValRight, "row 2 right arrow: row %d val %d (want 2, %d)", w.row,
        int(w.val), int(mr::kValRight));
  s.want = 0;
  CHECK(mr::Click(s, e, 680, y2), "a click on row 2's left arrow was not taken");
  w = mr::Unpack(s.want.load());
  CHECK(w.valid && w.row == 2 && w.val == mr::kValLeft, "row 2 left arrow: row %d val %d (want 2, %d)", w.row, int(w.val),
        int(mr::kValLeft));
  // S114 ARROWS: a click on row 2's value text (either half) selects the row: no step, no A.
  for (const float x : {830.f, 930.f}) {
    s.want = 0;
    CHECK(mr::Click(s, e, x, y2), "a click on row 2's value text at x %.0f was not taken", x);
    w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.click && w.row == 2 && w.val == mr::kValSelect, "row 2 value text at x %.0f: row %d val %d (want 2, select)", x,
          w.row, int(w.val));
  }
  s.want = 0;
  // A click on a value row's LABEL must not arm the accept (A on rows 0..4 accepts the whole setup: sub_828AB7B0).
  for (int k = 0; k < 5; ++k) {
    s.want = 0;
    const bool took = mr::Click(s, e, 300, 252.f + 32.f * float(k) + 12);
    w = mr::Unpack(s.want.load());
    CHECK(!(took && w.valid && w.click && w.val == mr::kValNone), "a click on row %d's label arms A (accept the setup)", k);
  }
  // Row 5 (Accept) is its label 987: a click there = walk + A.
  s.want = 0;
  CHECK(mr::Click(s, e, 300, 252.f + 32.f * 5 + 12), "a click on Accept was not taken");
  w = mr::Unpack(s.want.load());
  CHECK(w.valid && w.click && w.row == 5 && w.val == mr::kValNone, "Accept: row %d val %d (want 5, none)", w.row, int(w.val));
  CHECK(mr::AskElement(e, R, page, 0, 5) == 987, "row 5's element %d, want 987 (993 is row 0's arrow sprite)",
        mr::AskElement(e, R, page, 0, 5));
  CHECK(mr::AskElement(e, R, page, 0, 6) == -1 && mr::AskElement(e, R, page, 1, 0) == -1, "a cell past the six rows");

  if (g_fail) {
    std::printf("mouse_matchsetup_b_unit: %d FAIL\n", g_fail);
    return 1;
  }
  std::printf("mouse_matchsetup_b_unit: all pass\n");
  return 0;
}
