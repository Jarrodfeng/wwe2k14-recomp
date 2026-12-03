// S114 SMALLS: unit for Create-a-Story's cutscene choice overlay: its row (src\mouse_rules\story_a.inc / story_a.h), the "choice up"
// read (src\mouse_story_choice.h core) and the sequence-9 gate's exception for it (src\mouse_story_gate.h core). Pure: planted guest
// words, no game, no SDK. Build: pwsh -NoProfile -File tools\input_scripts\build_mouse_story_choice_unit.ps1; run
// .\out\tools\mouse_story_choice_unit.exe (exit 0 = all pass).
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"
#define WWE_MOUSE_STORY_GATE_CORE_ONLY
#include "../../src/mouse_story_gate.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace sa = wwe2k14::mouse_story_a;
namespace sc = wwe2k14::mouse_story_choice::core;
namespace mg = wwe2k14::mouse_story_gate::core;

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
  uint32_t Rd(uint32_t a) const {
    auto i = w.find(a);
    return i == w.end() ? 0u : i->second;
  }
};

static int RuleIndex(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}

int main() {
  // ---- The row: the overlay is its own mixin (page_off 0), the options are its rows (+20 of +24), option k = element 41 + k of
  // [O + 468], gated on the choice mode O+224 == 1 (sub_82A39698; 2 is the caption mode with the input off, sub_82A3AB08).
  const int ri = RuleIndex("story_choice_overlay");
  CHECK(ri >= 0, "the choice overlay row is missing");
  if (ri >= 0) {
    const mr::Rule& R = mr::kRules[ri];
    CHECK(R.page_vt == 0x82058410 && R.page_off == 0 && R.row.cur == mr::kMRow && R.row.count_off == mr::kMRows &&
              R.row.wrap_off == mr::kMRowWrap && R.row.on_off == mr::kMRowOn && R.col.cur == 0 && R.pad_table && !R.whole_screen &&
              !R.adapter,
          "row: the class and its row words");
    CHECK(R.cells.settled && R.cells.layout_off == 468 && R.cells.layout_via == 0 && R.cells.layout_global == 0 &&
              R.cells.first == 41 && R.cells.row_step == 1 && R.cells.col_step == 0 && R.cells.band_first == -1,
          "row: options 41 + k of [O + 468]");
    CHECK(R.gate_off == 224 && R.gate_states == (1ull << 1), "row: gated on the choice mode");
    Env e;
    const uint32_t O = 0x42000000u;
    e.w[O] = 0x82058410u;
    for (const uint32_t mode : {0u, 1u, 2u}) {
      e.w[O + 224] = mode;
      const int i = mr::Find(e, O, mr::Hook::MixinFill, mr::kRules, mr::kRuleCount);
      CHECK((i == ri) == (mode == 1), "mode %u: Find %d", mode, i);
    }
    e.w[O + 224] = 1, e.w[O + mr::kMRows] = 3, e.w[O + mr::kMRow] = 1;
    CHECK(mr::AskShown(e, R, O, false) == 3 && mr::AskCursor(e, R, O, false) == 1, "three options, the cursor on the second");
    CHECK(mr::AskElement(e, R, O, 0, 0) == 41 && mr::AskElement(e, R, O, 0, 2) == 43, "options 0 / 2 = elements 41 / 43");
    int seen = 0;
    for (int j = 0; j < mr::kRuleCount; ++j) seen += mr::kRules[j].page_vt == 0x82058410u;
    CHECK(seen == 1, "the overlay class is in kRules %d times", seen);
    // S114 SMALLS review: the draw (sub_82A3B098 +A0 / +E0) hands 41 + k to the getter sub_823BF6B8 on [O + 468]: a KEY when that
    // layout carries the id remap (sub_82411690), the index otherwise. The row resolves its numbers the same way (kRemapKey), so a
    // remapped scene layout still gives the options their drawn boxes (the default kRemapRefuse would give none).
    CHECK(R.cells.remap == mr::kRemapKey, "row: the option numbers are the getter's (kRemapKey), got %d", int(R.cells.remap));
    {
      const uint32_t X = 0x43000000u, M = 0x43100000u, recs = 0x43200000u;
      e.w[X + mr::kLayElems] = 0x43300000u, e.w[X + mr::kLayElemCount] = 60;
      CHECK(mr::LayoutIndex(e, X, 41, R.cells.remap) == 41, "a plain layout: option 0 is index 41");
      e.w[X + mr::kLayById] = 1, e.w[X + mr::kLayRemap] = M, e.w[M] = recs, e.w[M + 8] = 3;
      for (uint32_t k = 0; k < 3; ++k) e.w[recs + 8 * k] = 41 + k, e.w[recs + 8 * k + 4] = 10 + k;
      CHECK(mr::LayoutIndex(e, X, 42, R.cells.remap) == 11, "a remapped layout: option 1 (key 42) is index 11, got %d",
            mr::LayoutIndex(e, X, 42, R.cells.remap));
    }
  }

  // ---- The choice up: the overlay's class, the choice mode, options and no answer yet.
  const sc::Overlay up{sa::kChoiceVtable, 1, 2, 0};
  CHECK(sc::ChoiceUp(up), "a choice of two options waiting: up");
  sc::Overlay o = up;
  o.mode = 2;
  CHECK(!sc::ChoiceUp(o), "the caption mode is no choice");
  o = up, o.mode = 0;
  CHECK(!sc::ChoiceUp(o), "the reset overlay is no choice");
  o = up, o.rows = 0;
  CHECK(!sc::ChoiceUp(o), "no options: no choice");
  o = up, o.answered = 1;
  CHECK(!sc::ChoiceUp(o), "an answered choice is no longer up");
  o = up, o.vt = 0;
  CHECK(!sc::ChoiceUp(o), "no overlay: no choice");
  CHECK(!sc::ChoiceUp(sc::Overlay{}), "nothing read: no choice");

  // ---- The gate: the story playback (story object mode 2) holds the mouse, except while its choice overlay waits for a pick.
  mg::Editor playback{mg::kGameModeStory, mg::kProgramVtable, mg::kProgramRunsStory, mg::kStoryVtable, 2, mg::kSceneStateVtable, 23};
  CHECK(mg::MatchHoldsMouse(9, playback), "the story playback with no choice holds the mouse");
  playback.choice_up = true;
  CHECK(!mg::MatchHoldsMouse(9, playback), "the choice overlay up: the mouse acts in sequence 9");
  mg::Editor match{};
  CHECK(mg::MatchHoldsMouse(9, match), "a plain match holds the mouse");
  match.choice_up = true;
  CHECK(!mg::MatchHoldsMouse(9, match), "a choice up anywhere in sequence 9 lets the mouse act");
  CHECK(!mg::MatchHoldsMouse(75, mg::Editor{}), "the front end never holds the mouse");

  std::printf(g_fail ? "mouse_story_choice_unit: %d FAILED\n" : "mouse_story_choice_unit: all pass\n", g_fail);
  return g_fail ? 1 : 0;
}
