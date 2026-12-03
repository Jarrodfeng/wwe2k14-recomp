// S114 FRONTMISC: unit for the frontend_b family (src\mouse_rules\frontend_b.h / .inc): the highlight-reel pages that draw no cell
// under the pointer (the picture viewer, the picture page, the save page and the camera sub-pages): a click anywhere = the page's A
// once, a hover aims nothing; the picture page's wheel steps the picture (one UP / DOWN per notch). Note: docs\research\s114\FRONTMISC.md.
// Pure: planted guest words, no game, no SDK. Build: pwsh -NoProfile -File tools\input_scripts\build_mouse_frontend_b_unit.ps1;
// run .\out\tools\mouse_frontend_b_unit.exe (exit 0 = all pass). `mouse_frontend_b_unit.exe plant` drops the picture page's Shown
// answer from a copy of its row: the wheel check must then FAIL (exit 1).
// S114 PRESSSTART (docs\research\s114\PRESSSTART.md): the title's PRESS START host row (phase 2 only), its fill step (START once
// while +440 is 1) and the touch rule (a tap starts, a swipe does not; START passes the tap policy). `mouse_frontend_b_unit.exe
// plant_title` drops the row's phase gate from a copy: the gate check must then FAIL (exit 1).
// S114 STARTP1: the click is the keyboard player's START under its title rule (src\keyboard_title.h Flips, src\keyboard_player.h
// TitleStart): with the keyboard on P2 and a controller connected, a click makes the keyboard / mouse P1 and START lands as P1.
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"
#include "../../src/keyboard_title.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace fb = wwe2k14::mouse_frontend_b;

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
  uint64_t frame = 100;
  uint32_t Rd(uint32_t a) const {
    auto it = w.find(a);
    return it == w.end() ? 0u : it->second;
  }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return false; }
  bool ScriptBusy() const { return false; }
  mr::Box ElementBox(const mr::Rule&, uint32_t, int32_t) const { return {}; }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const {
    return mr::DrawnCellBox(*this, r, page, col, row);
  }
  mr::Box TabBox(const mr::Rule&, uint32_t, uint32_t, bool) const { return {}; }
};

static int RuleIndex(uint32_t vt) {
  int found = -1, n = 0;
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].page_vt == vt) found = i, ++n;
  return n == 1 ? found : -1;
}

// A page of class vt with its mixin at +28: the mixin's row axis has `rows` entries, on (the game moves it).
static uint32_t Plant(Env& e, uint32_t base, uint32_t vt, uint32_t rows) {
  const uint32_t obj = base + fb::kMixinOff;
  e.w[base] = vt;
  e.w[obj + mr::kMRow] = 0, e.w[obj + mr::kMRows] = rows, e.w[obj + mr::kMRowWrap] = 1, e.w[obj + mr::kMRowOn] = 1;
  return obj;
}

int main(int argc, char** argv) {
  const bool plant = argc > 1 && std::strcmp(argv[1], "plant") == 0;
  const bool plant_title = argc > 1 && std::strcmp(argv[1], "plant_title") == 0;
  const uint32_t vts[] = {fb::kPictureViewerVt, fb::kPicturePageVt, fb::kSavePageVt, fb::kCameraSubVt, fb::kCameraLeafVt};
  for (uint32_t vt : vts) {
    const int i = RuleIndex(vt);
    CHECK(i >= 0, "page %08x: not exactly one row", vt);
    if (i < 0) continue;
    const mr::Rule& r = mr::kRules[i];
    CHECK(r.page_off == 28 && r.whole_screen && r.hook == mr::Hook::MixinFill && !r.accept_elsewhere,
          "page %08x: mixin +28, whole screen", vt);
    Env e;
    const uint32_t obj = Plant(e, 0x40000000u, vt, 3);
    CHECK(mr::Find(e, obj) == i, "page %08x: not found by its class (%d, want %d)", vt, mr::Find(e, obj), i);
    // A click anywhere = A once (no walk); a hover aims nothing.
    mr::State s;
    CHECK(mr::NoteFill(s, e, obj) == i, "page %08x: the fill did not note it", vt);
    CHECK(mr::Hover(s, e, 640, 360) && !mr::Unpack(s.want.load()).valid, "page %08x: a hover aimed a cell", vt);
    CHECK(mr::Click(s, e, 640, 360), "page %08x: a click was not taken", vt);
    CHECK(mr::Unpack(s.want.load()).click, "page %08x: the click armed no accept", vt);
  }

  // The wheel: only the picture page steps (its row = the picture, Shown 1 < [+452] pictures); the others have no row axis.
  {
    const int pi = RuleIndex(fb::kPicturePageVt);
    if (pi >= 0) {
      mr::Rule copy[1] = {mr::kRules[pi]};
      if (plant) copy[0].adapter = nullptr;
      Env e;
      const uint32_t obj = Plant(e, 0x41000000u, fb::kPicturePageVt, 5);
      mr::State s;
      s.table = copy, s.table_count = 1;
      CHECK(mr::NoteFill(s, e, obj) == 0, "picture page: the fill did not note it");
      CHECK(mr::Wheel(s, e, 1), "picture page: a notch was not taken (Shown %d of %d)", mr::AskShown(e, copy[0], obj, false),
            mr::AskCount(e, copy[0], obj, false));
      // One picture only: nothing to step.
      e.w[obj + mr::kMRows] = 1;
      mr::State s1;
      s1.table = copy, s1.table_count = 1;
      mr::NoteFill(s1, e, obj);
      CHECK(!mr::Wheel(s1, e, 1), "picture page with one picture took the wheel");
    }
    const int vi = RuleIndex(fb::kPictureViewerVt);
    if (vi >= 0) {
      Env e;
      const uint32_t obj = Plant(e, 0x42000000u, fb::kPictureViewerVt, 5);
      mr::State s;
      mr::NoteFill(s, e, obj);
      CHECK(!mr::Wheel(s, e, 1), "picture viewer (no row axis in its row) took the wheel");
    }
  }

  // S114 PRESSSTART: the title's PRESS START (frontend_b.h StartAt / ClickStarts, the row title_press_start).
  {
    const int ti = RuleIndex(fb::kTitleVt);
    CHECK(ti >= 0, "title: not exactly one row");
    if (ti >= 0) {
      mr::Rule copy[1] = {mr::kRules[ti]};
      if (plant_title) copy[0].gate_states = 0;  // the plant: no phase gate, so the row would hold in the save machine too
      const mr::Rule& r = copy[0];
      CHECK(std::strcmp(r.name, fb::kTitleRowName) == 0 && r.page_off == fb::kTitleMixinOff && r.hook == mr::Hook::MixinFill &&
                !r.whole_screen && !r.accept_elsewhere && !r.row.cur && !r.col.cur && r.gate_off == fb::kTitlePhase,
            "title: a host row at mixin +200 gated on +2576 (no axis, no whole-screen accept)");
      Env e;
      const uint32_t page = 0x43000000u, m = page + fb::kTitleMixinOff;
      e.w[page] = fb::kTitleVt;
      // The gate: phase 2 only (0 / 1 the intro, 3 / 4 the press-start fade, 5 the save machine).
      for (uint32_t ph = 0; ph <= 5; ++ph) {
        e.w[page + fb::kTitlePhase] = ph;
        const int want = ph == fb::kPhasePressStart ? 0 : -1;
        const int got = mr::Find(e, m, mr::Hook::MixinFill, copy, 1);
        CHECK(got == want, "title phase %u: found %d, want %d", ph, got, want);
      }
      // A phase-2 fill notes the title; the host row takes no click itself; a fill after the phase left 2 drops it.
      mr::State s;
      s.table = copy, s.table_count = 1;
      e.w[page + fb::kTitlePhase] = fb::kPhasePressStart;
      CHECK(mr::NoteFill(s, e, m) == 0 && mr::Up(s, e) && s.obj.load() == m, "title: the phase-2 fill was not noted");
      CHECK(!mr::Click(s, e, 640, 360), "title: the host row took a click itself (the family hook owns it)");
      e.w[page + fb::kTitlePhase] = 3;
      mr::NoteFill(s, e, m);
      CHECK(!mr::Up(s, e) && s.rule.load() < 0, "title: still up after the phase left 2");
      // The fill's answer: START only in phase 2 with +440 = 1.
      const auto rd = [&e](uint32_t a) { return e.Rd(a); };
      e.w[page + fb::kTitlePhase] = fb::kPhasePressStart, e.w[page + fb::kTitleReady] = 1;
      CHECK(fb::StartAt(rd, m, 0, false) == fb::StartPress::kPress, "title: phase 2 with +440 = 1 did not press START");
      // S114 STARTP1: the keyboard is P2 (one controller on P1: keyboard_player Assign gives the keyboard user 1, so the mouse's
      // user is 1). The click is the keyboard's START under its title rule: it flips the order (the keyboard first) ...
      namespace kt = wwe2k14::keyboard_title;
      {
        // keyboard_player Assign's order, through its pure rule: one controller (ordinal 0) and the keyboard player.
        const auto assign = [](bool first, int prev, int& pad_user) {
          bool pad_on[4] = {};
          pad_user = kt::PadUser(0, true, first);
          pad_on[pad_user] = true;
          return kt::Slot(true, 1, first, prev, pad_on, 4);
        };
        bool first = false;
        int pad_user = -1;
        int slot = assign(first, -1, pad_user);
        int mouse_user = kt::MouseUser(slot);
        CHECK(pad_user == 0 && slot == 1 && mouse_user == 1, "title: the start state is not keyboard P2, controller P1 (%d %d %d)",
              pad_user, slot, mouse_user);
        const bool flipped = kt::Flips(uint32_t(mouse_user), slot, /*own=*/true, first, /*on_title=*/true, 4);
        CHECK(flipped, "title: the click did not put the keyboard / mouse first (keyboard on P2, a controller on P1)");
        if (flipped) first = !first;
        // ... no START lands while the mouse is still P2 (the order changes at the next input read) ...
        CHECK(fb::StartAt(rd, m, mouse_user, first) == fb::StartPress::kWait, "title: START landed as P2 before the order changed");
        // ... then the next input read assigns again: the keyboard (and its mouse) P1, the controller P2; START lands as P1.
        slot = assign(first, slot, pad_user);
        mouse_user = kt::MouseUser(slot);
        CHECK(pad_user == 1 && slot == 0 && mouse_user == 0, "title: the order did not change to keyboard P1 (%d %d %d)", pad_user,
              slot, mouse_user);
        CHECK(fb::StartAt(rd, m, mouse_user, first) == fb::StartPress::kPress, "title: START did not land as P1");
        // A controller's START while the keyboard is first puts the controllers first again (the rule TitlePadFilter keeps); the
        // mouse is P2 again with the keyboard not first: no START from the mouse as P2.
        CHECK(kt::Flips(1, 0, true, true, true, 4), "title: a controller's START did not put the controllers first again");
        CHECK(fb::StartAt(rd, m, 1, false) == fb::StartPress::kDrop, "title: START pressed as P2 with the keyboard not first");
        // Unchanged: a second controller (not the keyboard), player 1 itself, the keyboard sharing P1 or not its own player, off the
        // title.
        CHECK(!kt::Flips(2, 1, true, false, true, 4) && !kt::Flips(0, 1, true, false, true, 4) && !kt::Flips(1, -1, true, false, true, 4) &&
                  !kt::Flips(1, 1, false, false, true, 4) && !kt::Flips(1, 1, true, false, false, 4) && !kt::Flips(4, 1, true, true, true, 4),
              "title: the keyboard rule flipped where TitlePadFilter does not");
        // Android / no keyboard player (g_mouse_user 0): no flip, START as P1 as before.
        CHECK(!kt::Flips(0, -1, true, false, true, 4) && fb::StartAt(rd, m, 0, false) == fb::StartPress::kPress,
              "title: the mouse on P1 changed");
      }
      e.w[page + fb::kTitleReady] = 0;
      CHECK(fb::StartAt(rd, m, 0, false) == fb::StartPress::kWait, "title: phase 2 with +440 = 0 did not wait");
      e.w[page + fb::kTitlePhase] = 5, e.w[page + fb::kTitleReady] = 1;
      CHECK(fb::StartAt(rd, m, 0, false) == fb::StartPress::kDrop, "title: the save machine (phase 5) was pressed");
      CHECK(fb::StartAt(rd, m, 1, true) == fb::StartPress::kDrop, "title: the save machine (phase 5) waited for the order change");
      e.w[page] = fb::kPictureViewerVt, e.w[page + fb::kTitlePhase] = fb::kPhasePressStart;
      CHECK(fb::StartAt(rd, m, 0, false) == fb::StartPress::kDrop, "title: another class was pressed");
      // Touch: a tap (or an OS click) starts, a swipe's button-down does not; START passes the tap policy (a single tap acts).
      namespace tt = wwe2k14::touch_tap;
      CHECK(fb::ClickStarts(false, tt::kOff) && fb::ClickStarts(true, tt::kArmed) && fb::ClickStarts(false, tt::kDrag) &&
                !fb::ClickStarts(true, tt::kDrag),
            "title: the click / tap / swipe rule");
      const uint8_t tap_states[] = {tt::kArmed, tt::kMoved};
      for (const uint8_t st : tap_states) {
        tt::Publish(st);  // (S114 ARMCORES: the tap state is a CountCell word, set through its arm)
        CHECK(tt::Filter(fb::kStartBit, tt::kMoveBits, tt::kAcceptBit) == fb::kStartBit, "title: the tap policy dropped START (state %u)",
              unsigned(st));
      }
      tt::Disarm();
    }
  }

  if (g_fail) {
    std::printf("mouse_frontend_b_unit: %d FAIL\n", g_fail);
    return 1;
  }
  std::printf("mouse_frontend_b_unit: all pass\n");
  return 0;
}
