// S111 MOUSESTORY: unit for src/mouse_story.h core (the story widgets' row under a point, and the press step toward it)
// over planted guest words. Pure: no game, no SDK.
//   mouse_story_unit               run every case (exit 0 = all pass)
//   mouse_story_unit --plant NAME  a planted twin; the checks must SEE it, so it exits 1 (prove: expect-fail):
//     wrong_base      the planted layout's row elements are one id off the class rule (the rule must not explain the
//                     game's own highlight, and must refuse: the row-3 check then fails)
//     column_as_row   the subtitle editor's column is stepped with UP / DOWN instead of LEFT / RIGHT
//     subtitle_1253   the subtitle editor planted on the old reading (column c = element 1253 + c): the game's rule must refuse it
//     list_records    the 12290 list's row elements planted under the record nodes 24 + k instead of the group table [X+12]
//     result_stride4  the RESULT editor's cells planted 4 bytes apart (the slot-1 words), not 8
//     pad_ignored     the step is fed no pad bits although the pad pressed this tick (the stand-down check must fail)
//     gate_any_mode   S111 FIXSTORY: the match gate reads no game mode (a match of another mode with the story words lets the mouse in)
//     gate_stale      S111 FIXSTORY: the match gate reads no program state (a story program that finished, or has not started its
//                     story object, still lets the mouse in)
//     gate_playback   S111 FIXSTORY: the match gate takes every story object mode (the playback after a story's match lets it in)
//     gate_any_flow   S111 FIXSTORY: the match gate reads no flow state (a story program built in a gameplay state lets it in)
// The planted words follow the game's layout: the story object O holds +48 row, +52 rows, +56 wrap, +60 rows on (the mixin at
// +28: +20 / +24 / +28 / +32), +64 column, +68 columns, +72 wrap, +76 columns on, +280 the layout, +288 the draw record, +312
// the highlighted element's ID (sub_82A1B948 stores its r4, an element index); the layout X holds the records (+4, 124 bytes),
// the element array (+8, 192 bytes), the group table (+12, 16 bytes {count, children}, count +28) and the counts (+20, +24).
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#define WWE_MOUSE_STORY_CORE_ONLY
#include "../../src/mouse_story.h"
#define WWE_MOUSE_STORY_GATE_CORE_ONLY
#include "../../src/mouse_story_gate.h"

namespace ms = wwe2k14::mouse_story::core;
namespace ma = wwe2k14::mouse_ask;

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

struct Mem {
  uint32_t W(uint32_t a) const {
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
  float F(uint32_t a) const {
    const uint32_t w = W(a);
    float f;
    std::memcpy(&f, &w, 4);
    return f;
  }
  uint8_t B(uint32_t a) const { return uint8_t(W(a & ~3u) >> (8 * (3 - (a & 3)))); }
};
static void Put(uint32_t a, uint32_t v) { g_mem[a] = v; }
static void PutF(uint32_t a, float f) {
  uint32_t w;
  std::memcpy(&w, &f, 4);
  g_mem[a] = w;
}

constexpr uint32_t O = 0x40000000, X = 0x50000000, REC = 0x51000000, ELEMS = 0x52000000, GROUPS = 0x53000000;

// One element: a centre-anchored picture w x h layout units at (x, y), unit scales.
static void PutElem(int32_t id, float x, float y, float w, float h) {
  const uint32_t e = ELEMS + ms::kElemStride * uint32_t(id);
  PutF(e + ms::kElX, x), PutF(e + ms::kElY, y), PutF(e + ms::kElW, w), PutF(e + ms::kElH, h);
  PutF(e + ms::kElSx, 1), PutF(e + ms::kElSy, 1), PutF(e + ms::kElRunSx, 1), PutF(e + ms::kElRunSy, 1);
  Put(e + ms::kElAnchor & ~3u, uint32_t(ms::kAnchorCentre) << (8 * (3 - (ms::kElAnchor & 3))));
}
// The layout: 129 records (the draw record 128 = the one that holds the elements), `count` elements from id `first`.
static void PutLayout(int32_t first, int32_t count) {
  Put(X + ms::kLayRecords, REC), Put(X + ms::kLayRecordCount, 129);
  Put(X + ms::kLayElems, ELEMS), Put(X + ms::kLayElemCount, uint32_t(first + count));
  const uint32_t node = REC + ms::kRecordStride * 128;
  PutF(node + ms::kNodeSx, 1), PutF(node + ms::kNodeSy, 1);
  Put(node + ms::kNodeChildren, ELEMS + ms::kElemStride * uint32_t(first)), Put(node + ms::kNodeChildCount, uint32_t(count));
}
static void PutObject(uint32_t vtable, uint32_t rows, uint32_t row, uint32_t cols, uint32_t col) {
  g_mem.clear();
  const uint32_t M = O + ms::kMixinOff;
  Put(M, vtable);
  Put(M + ms::kRows, rows), Put(M + ms::kRow, row), Put(M + ms::kRowWrap, 1), Put(M + ms::kRowsOn, 1);
  Put(M + ms::kCols, cols), Put(M + ms::kCol, col), Put(M + ms::kColWrap, 0), Put(M + ms::kColsOn, 1);
  Put(O + ms::kLayoutOff, X), Put(O + ms::kRecordOff, 128);
}

static void SystemMenu() {
  PutObject(0x82059C28, 5, 1, 0, 0);
  const int32_t base = g_plant == "wrong_base" ? 3213 : 3214;  // (the planted layout: rows one id off the class rule)
  PutLayout(3200, 40);
  for (int k = 0; k < 5; ++k) PutElem(base + k, 320, 100.f + 50.f * float(k), 200, 40);  // screen y 160 + 100 k .. 240 + 100 k
  Put(O + ms::kCursorElemOff, uint32_t(base + 1));  // the draw recorded row 1 (current), as the element's ID
}

static void Cases() {
  const Mem m;
  SystemMenu();
  ms::Hit h = ms::RowAt(m, O, 640, 500);  // row 3's centre
  CHECK(h.index == 3 && !h.column && h.count == 5 && h.wrap, "system menu row 3: index %d column %d count %u wrap %d", h.index, h.column, h.count, h.wrap);
  h = ms::RowAt(m, O, 640, 170);
  CHECK(h.index == 0, "system menu row 0: %d", h.index);
  h = ms::RowAt(m, O, 640, 1000);
  CHECK(h.index == -1, "below the list: none, got %d", h.index);
  h = ms::RowAt(m, O, 100, 500);
  CHECK(h.index == -1, "left of the list: none, got %d", h.index);
  // a class the game's highlight does not agree with is refused (the guess never clicks)
  Put(O + ms::kCursorElemOff, 3300u);
  CHECK(ms::RowAt(m, O, 640, 500).index == -1, "highlight does not match the rule: refused");
  // O+312 holds an ID, never a pointer (sub_82A1B948 +40 stores r4): the element's address there explains nothing
  Put(O + ms::kCursorElemOff, ELEMS + ms::kElemStride * 3215u);
  CHECK(ms::RowAt(m, O, 640, 500).index == -1, "a pointer at O+312 is not the game's: refused");
  Put(O + ms::kCursorElemOff, 3215u);
  // the rows switched off (mixin+32 = 0): the game's move ignores UP / DOWN, so nothing is aimed
  Put(O + ms::kMixinOff + ms::kRowsOn, 0);
  CHECK(ms::RowAt(m, O, 640, 500).index == -1, "rows off: none");
  Put(O + ms::kMixinOff + ms::kRowsOn, 1);
  // a class with no rule (the 12290 chapter page 0x8205CD08) gives none
  Put(O + ms::kMixinOff, 0x8205CD08);
  CHECK(ms::RowAt(m, O, 640, 500).index == -1, "an uncovered class gives none");
  CHECK(ms::IsStoryVtable(0x8205CD08) && !ms::IsStoryVtable(0x82050000) && ms::RuleOf(0x8205CD08) == nullptr, "vtable range / rule table");
  // 0x8205AEA8 is not the RESULT editor (its draw is task slot 31 of 0x8205B0E0 = 0x8205B008 + 216): no rule
  CHECK(ms::RuleOf(0x8205AEA8) == nullptr && ms::RuleOf(0x8205B008) != nullptr, "the RESULT rule is 0x8205B008's only");

  // the subtitle editor (sub_82A8D740): 6 columns; column c < 5 = element 1254 + c, the last column (5) = element 1266
  {
    const bool old = g_plant == "subtitle_1253";
    PutObject(0x8205D9D8, 1, 0, 6, 2);
    PutLayout(1250, 20);
    for (int c = 0; c < 5; ++c) PutElem((old ? 1253 : 1254) + c, 40.f + 40.f * float(c), 200, 36, 40);  // x 44 + 80 c .. 116 + 80 c
    PutElem(old ? 1258 : 1266, 40.f + 40.f * 5, 200, 36, 40);
    Put(O + ms::kCursorElemOff, uint32_t((old ? 1253 : 1254) + 2));
    h = ms::RowAt(m, O, 44.f + 80.f * 1 + 36, 400);
    CHECK(h.index == 1 && h.column && h.count == 6 && !h.wrap, "subtitle editor column 1: index %d column %d count %u", h.index, h.column, h.count);
    h = ms::RowAt(m, O, 44.f + 80.f * 5 + 36, 400);
    CHECK(h.index == 5, "subtitle editor: the last column is element 1266: index %d", h.index);
    Put(O + ms::kMixinOff + ms::kCol, 5), Put(O + ms::kCursorElemOff, 1266);  // on the last column the draw records 1266
    CHECK(ms::RowAt(m, O, 44.f + 80.f * 1 + 36, 400).index == 1, "subtitle editor: highlight on the end column explains");
    CHECK(ms::RowAt(m, O, 44.f + 80.f * 1 + 36, 900).index == -1, "subtitle editor: outside gives none");
    CHECK(ms::RowAt(m, O, 1200, 400).index == -1, "subtitle editor: right of the last column gives none");
    Put(O + ms::kMixinOff + ms::kColsOn, 0);
    CHECK(ms::RowAt(m, O, 44.f + 80.f * 1 + 36, 400).index == -1, "subtitle editor: columns off gives none");
  }

  // the 12290 list (sub_82A85D88): row k = child 9 of group 24 + k of the layout's group table [X+12] (sub_823BE9A0), its ID
  // (sub_823BF868) recorded in O+312
  {
    PutObject(0x8205D160, 4, 2, 0, 0);
    PutLayout(100, 100);
    const bool recs = g_plant == "list_records";
    if (!recs) Put(X + ms::kLayGroups, GROUPS), Put(X + ms::kLayGroupCount, 40);
    for (uint32_t k = 0; k < 4; ++k) {
      const uint32_t first = ELEMS + ms::kElemStride * (100 + 20 * k);
      if (recs) {
        const uint32_t node = REC + ms::kRecordStride * (24 + k);
        Put(node + ms::kNodeChildren, first), Put(node + ms::kNodeChildCount, 12);
      } else {
        Put(GROUPS + ms::kGroupStride * (24 + k), 12), Put(GROUPS + ms::kGroupStride * (24 + k) + 4, first);
      }
      PutElem(int32_t(109 + 20 * k), 320, 100.f + 50.f * float(k), 200, 40);
    }
    Put(O + ms::kCursorElemOff, 109 + 20 * 2);
    h = ms::RowAt(m, O, 640, 400);  // row 3's centre (y 300 + 100 x ... : 100 + 50 x 3 = 250 layout = 500 screen; row 2: 400)
    CHECK(h.index == 2, "12290 list row 2: index %d", h.index);
    h = ms::RowAt(m, O, 640, 500);
    CHECK(h.index == 3, "12290 list row 3: index %d", h.index);
  }

  // the RESULT editor (sub_82A653F8, mixin 0x8205B008): row k = cell k % 3 of result k / 3, element ID [O + 500 + 132 i + 8 j];
  // the words 4 after each (504 / 512 / 520) are the slot-1 companions, drawn elsewhere
  {
    PutObject(0x8205B008, 6, 0, 0, 0);
    PutLayout(3000, 100);
    const uint32_t cell = g_plant == "result_stride4" ? 4 : 8;
    for (uint32_t i = 0; i < 2; ++i)
      for (uint32_t j = 0; j < 3; ++j) {
        const int32_t id = int32_t(3000 + 10 * i + j), mate = int32_t(3050 + 10 * i + j);
        Put(O + 500 + 132 * i + cell * j, uint32_t(id));
        if (cell == 8) Put(O + 504 + 132 * i + 8 * j, uint32_t(mate));
        PutElem(id, 100.f + 120.f * float(j), 100.f + 60.f * float(i), 100, 40);  // screen x 100 + 240 j .., y 160 + 120 i ..
        PutElem(mate, 100.f + 120.f * float(j), 300.f, 100, 40);
      }
    Put(O + ms::kCursorElemOff, 3000);  // row 0 = result 0 cell 0
    h = ms::RowAt(m, O, 200 + 240 * 1, 200);
    CHECK(h.index == 1, "RESULT editor: cell 1 of result 0 is row 1: index %d", h.index);
    h = ms::RowAt(m, O, 200 + 240 * 2, 200 + 120);
    CHECK(h.index == 5, "RESULT editor: cell 2 of result 1 is row 5: index %d", h.index);
  }

  // the step, both ways
  using ms::kUp, ms::kDown, ms::kLeft, ms::kRight, ms::kAccept;
  ms::StepResult r = ms::Step(1, 3, 5, false, false, false);
  CHECK(r.bits == kDown && !r.done, "down from 1 to 3: bits %x", r.bits);
  r = ms::Step(3, 1, 5, false, false, false);
  CHECK(r.bits == kUp && !r.done, "up from 3 to 1: bits %x", r.bits);
  r = ms::Step(0, 4, 5, true, false, false);
  CHECK(r.bits == kUp && !r.done, "wrap: 0 to 4 goes up: bits %x", r.bits);
  r = ms::Step(0, 4, 5, false, false, false);
  CHECK(r.bits == kDown && !r.done, "no wrap: 0 to 4 goes down: bits %x", r.bits);
  const bool column = g_plant != "column_as_row";  // (the planted twin steps the column word as a row)
  r = ms::Step(2, 5, 14, false, column, false);
  CHECK(r.bits == kRight && !r.done, "right from column 2 to 5: bits %x", r.bits);
  r = ms::Step(5, 2, 14, false, column, false);
  CHECK(r.bits == kLeft && !r.done, "left from column 5 to 2: bits %x", r.bits);
  r = ms::Step(3, 3, 5, false, false, true);
  CHECK(r.bits == kAccept && r.done, "click on the current row: A, done: bits %x", r.bits);
  r = ms::Step(3, 3, 5, false, false, false);
  CHECK(r.bits == 0 && r.done, "hover on the current row: nothing, done: bits %x", r.bits);
  r = ms::Step(9, 3, 5, false, false, true);
  CHECK(r.bits == 0 && r.done, "a cursor outside the rows ends the aim");

  // the armed ask at the game's fill (StepAsk): one word {mixin, row, act, source}
  const uint32_t M = 0x40000000 + 28;
  ms::Words w{1, 4, false, false, true, 0};  // row 1 of 4, rows on, no pad bits this tick
  r = ms::StepAsk(ma::Keyed{M, 3, 0}, M, w, false, 0);
  CHECK(r.bits == kDown && !r.done && !r.clear, "hover toward row 3: DOWN: bits %x", r.bits);
  r = ms::StepAsk(ma::Keyed{M, 3, uint16_t(kAccept)}, M, ms::Words{3, 4, false, false, true, 0}, false, 0);
  CHECK(r.bits == kAccept && r.done && r.clear, "a click on arrival: A, the ask spent");
  r = ms::StepAsk(ma::Keyed{M + 0x100, 3, 0}, M, w, false, 0);
  CHECK(r.bits == 0 && r.done && !r.clear, "an ask for another mixin: nothing here, the ask kept for its own");
  r = ms::StepAsk(ma::Keyed{M, 3, 0}, M, w, true, 0);
  CHECK(r.bits == 0 && r.done && r.clear, "a script runs and the OS mouse armed it: dropped");
  w.pad = g_plant == "pad_ignored" ? 0 : kUp;  // the player pressed UP on the pad this tick
  r = ms::StepAsk(ma::Keyed{M, 3, uint16_t(kAccept)}, M, w, false, 0);
  CHECK(r.bits == 0 && r.done && r.clear, "the pad pressed this tick: the mouse stands down (the pad continues from the game's row)");
  w.pad = 0, w.on = false;
  r = ms::StepAsk(ma::Keyed{M, 3, 0}, M, w, false, 0);
  CHECK(r.bits == 0 && r.done && r.clear, "rows switched off since the aim: dropped");
  w.on = true;
  r = ms::StepAsk(ma::Keyed{M, 3, 0}, M, w, false, ms::kStepBudget);
  CHECK(r.bits == 0 && r.done && r.clear, "the press budget spent (a move that never lands): dropped");
}

// S111 FIXSTORY: the match gate (src\mouse_story_gate.h core): sequence 9 holds the mouse except while the Create-A-Story editor
// runs: its story program P (state 1) runs its story object Q, built in an editor mode (0 NEW / 1 EDIT), in game mode 4.
namespace mg = wwe2k14::mouse_story_gate::core;
static bool HoldsUnderTest(uint32_t seq, mg::Editor e) {
  if (g_plant == "gate_any_mode") e.game_mode = mg::kGameModeStory;
  if (g_plant == "gate_stale") e.program_state = mg::kProgramRunsStory;
  if (g_plant == "gate_playback" && e.story_mode != ~0u) e.story_mode = 0;
  if (g_plant == "gate_any_flow") e.flow_state_vt = mg::kSceneStateVtable;
  return mg::MatchHoldsMouse(seq, e);
}
static void GateCases() {
  const mg::Editor editor{mg::kGameModeStory, mg::kProgramVtable, mg::kProgramRunsStory, mg::kStoryVtable, 0, mg::kSceneStateVtable, 23};
  mg::Editor e = editor;
  CHECK(!HoldsUnderTest(75, mg::Editor{}), "the front end (sequence 75) holds the mouse");
  CHECK(HoldsUnderTest(9, mg::Editor{}), "a match with no story objects let the mouse in");
  CHECK(!HoldsUnderTest(9, editor), "Create-A-Story NEW (program state 1, story object mode 0, game mode 4): the mouse is held");
  e.story_mode = 1;
  CHECK(!HoldsUnderTest(9, e), "Create-A-Story EDIT (story object mode 1): the mouse is held");
  e = editor, e.game_mode = 0;
  CHECK(HoldsUnderTest(9, e), "a match of game mode 0 with the story words let the mouse in");
  e = editor, e.game_mode = 3;
  CHECK(HoldsUnderTest(9, e), "a match of game mode 3 with the story words let the mouse in");
  for (const uint32_t st : {0u, 2u, 3u}) {
    e = editor, e.program_state = st;
    CHECK(HoldsUnderTest(9, e), "the story program in state %u (not running its story object) let the mouse in", st);
  }
  e = editor, e.story_mode = 2;
  CHECK(HoldsUnderTest(9, e), "the playback after a story's match (story object mode 2) let the mouse in");
  e = editor, e.flow_state_vt = 0x82032B80, e.flow_state_id = 12;  // the running match (flow state 12, sub_827BEB80's class)
  CHECK(HoldsUnderTest(9, e), "an editor-mode story program built during the running match (flow state 12) let the mouse in");
  e = editor, e.flow_state_vt = 0, e.flow_state_id = 0;  // between two flow states (SetState clears F+4 first)
  CHECK(HoldsUnderTest(9, e), "no current flow state let the mouse in");
  e = editor, e.program_vt = 0x82009B98;  // the base vtable sub_8231A758 leaves in a deleted program
  CHECK(HoldsUnderTest(9, e), "a deleted story program (base vtable) let the mouse in");
  e = editor, e.story_vt = 0, e.story_mode = ~0u;  // P state 1 with no story object (its build failed)
  CHECK(HoldsUnderTest(9, e), "a story program with no story object let the mouse in");
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (!std::strcmp(argv[i], "--plant")) g_plant = argv[i + 1];
  Cases();
  GateCases();
  std::printf(g_fail ? "mouse_story_unit: %d FAILED\n" : "mouse_story_unit: all pass\n", g_fail);
  return g_fail ? 1 : 0;
}
