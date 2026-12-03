// S114 PADVIS: unit for src/touch_padvis_core.h (the virtual pad's visibility on the menus / in a match / in the pause) and the
// touch_state.h answer it feeds (MenuTouchLive). Pure: no game, no SDK.
//   padvis_unit               run every case (exit 0 = all pass)
//   padvis_unit --plant NAME  a planted twin; the checks must SEE it, so it reports failures (prove: expect-fail):
//     no_pause_reset   the machine is fed Gameplay -> Pause without the pause's reset (as if the pause kept a hidden pad from before)
//     unsettled        the mode filter is bypassed (a one-frame gap between the pause menu and its question counts)
//     pad_shown_live   the pad is reported on the screen on the menus and MenuTouchLive is expected live anyway
#include <cstdio>
#include <cstring>
#include <string>

#include "../../../src/touch_padvis_core.h"

namespace {

int g_fail = 0;
std::string g_plant;

void Check(const char* what, bool ok) {
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++g_fail;
}

using wwe2k14::touch_padvis_core::Classify;
using wwe2k14::touch_padvis_core::kIcon;
using wwe2k14::touch_padvis_core::kPad;
using wwe2k14::touch_padvis_core::kSettleFrames;
using wwe2k14::touch_padvis_core::Machine;
using wwe2k14::touch_padvis_core::ModeFilter;
using Mode = wwe2k14::touch_state::Mode;
namespace ts = wwe2k14::touch_state;

void ClassifyCases() {
  Check("front end (sequence not 9) = menu", Classify(false, false, false) == Mode::Menu);
  Check("front end ignores a stale pause flag", Classify(false, true, true) == Mode::Menu);
  Check("sequence 9, the match holds the mouse = gameplay", Classify(true, false, true) == Mode::Gameplay);
  Check("sequence 9, the pause menu has the input = pause", Classify(true, true, true) == Mode::Pause);
  Check("sequence 9, Create-A-Story editor (the match does not hold the mouse) = menu", Classify(true, false, false) == Mode::Menu);
}

void FilterCases() {
  ModeFilter f;
  // Planted twin (S114 review): the filter bypassed, every raw mode counts at once (the checks below must see it).
  auto feed = [&f](Mode raw) { return g_plant == "unsettled" ? raw : f.Feed(raw); };
  Check("filter starts on menu", feed(Mode::Menu) == Mode::Menu);
  Mode m = Mode::Menu;
  for (int i = 0; i < kSettleFrames - 1; ++i) m = feed(Mode::Gameplay);
  Check("gameplay not taken before it settles", m == Mode::Menu);
  m = feed(Mode::Gameplay);
  Check("gameplay taken once it held kSettleFrames frames", m == Mode::Gameplay);
  for (int i = 0; i < kSettleFrames; ++i) m = feed(Mode::Pause);
  Check("pause taken once it held", m == Mode::Pause);
  // The pause menu hands the input to a question: one frame where neither reads as up. The gap frame itself must still
  // read as the pause (the frame after it reads as the pause with or without a filter).
  const Mode gap = feed(Mode::Gameplay);
  m = feed(Mode::Pause);
  Check("a one-frame gap in the pause does not leave the pause", gap == Mode::Pause && m == Mode::Pause);
}

void MachineCases() {
  Machine v;
  uint32_t o = v.Step(Mode::Menu, true, false);
  Check("menus: pad hidden, icon shown", o == kIcon);
  o = v.Step(Mode::Menu, true, true);
  Check("menus: a tap on the icon shows the pad (icon stays)", o == (kPad | kIcon));
  o = v.Step(Mode::Menu, true, true);
  Check("menus: a second tap hides it again", o == kIcon);
  o = v.Step(Mode::Gameplay, true, false);
  Check("gameplay: pad shown, no icon", o == kPad);
  o = v.Step(Mode::Gameplay, true, true);
  Check("gameplay: a stray tap changes nothing", o == kPad);
  o = v.Step(Mode::Pause, true, false);
  Check("pause: the pad stays as in gameplay (shown), icon shown", o == (kPad | kIcon));
  o = v.Step(Mode::Pause, true, true);
  Check("pause: a tap hides the pad", o == kIcon);
  o = v.Step(Mode::Gameplay, true, false);
  Check("leaving the pause: gameplay with the pad shown", o == kPad);
  if (g_plant == "no_pause_reset") {
    v.last = Mode::Pause;  // planted: the second pause is not seen as a new one
    v.pause_pad = false;
  }
  o = v.Step(Mode::Pause, true, false);
  Check("a second pause opens over the shown pad again", o == (kPad | kIcon));
  v.Step(Mode::Menu, true, false);
  o = v.Step(Mode::Menu, true, true);
  Check("back on the menus: the icon shows the pad", o == (kPad | kIcon));
  v.Step(Mode::Gameplay, true, false);
  o = v.Step(Mode::Menu, true, false);
  Check("a match in between: the menus start hidden again", o == kIcon);
  // MENU TOUCH off: the pad as before (shown everywhere), no icon, taps ignored.
  Machine off;
  Check("switch off, menus: pad shown, no icon", off.Step(Mode::Menu, false, false) == kPad);
  Check("switch off, a tap: still shown", off.Step(Mode::Menu, false, true) == kPad);
  Check("switch off, pause: pad shown, no icon", off.Step(Mode::Pause, false, false) == kPad);
}

void LiveCases() {
  ts::SetEnabled(true);
  ts::SetMode(Mode::Menu);
  ts::SetPadShown(g_plant == "pad_shown_live");
  Check("menus, pad hidden, switch on: menu touch live", ts::MenuTouchLive());
  ts::SetPadShown(true);
  Check("menus, pad shown: menu touch off", !ts::MenuTouchLive());
  ts::SetPadShown(false);
  ts::SetMode(Mode::Gameplay);
  Check("gameplay: menu touch off", !ts::MenuTouchLive());
  ts::SetMode(Mode::Pause);
  Check("pause, pad hidden by the icon: menu touch live", ts::MenuTouchLive());
  ts::SetEnabled(false);
  Check("switch off: menu touch off", !ts::MenuTouchLive());
  ts::SetEnabled(true);
  ts::SetMode(Mode::Menu);
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (!std::strcmp(argv[i], "--plant")) g_plant = argv[i + 1];
  if (!g_plant.empty() && g_plant != "no_pause_reset" && g_plant != "unsettled" && g_plant != "pad_shown_live") {
    std::printf("padvis_unit: unknown plant %s\n", g_plant.c_str());
    return 2;
  }
  ClassifyCases();
  FilterCases();
  MachineCases();
  LiveCases();
  if (g_fail) std::printf("padvis_unit: FAIL (%d failed)\n", g_fail);
  else std::printf("padvis_unit: all pass\n");
  return g_fail ? 1 : 0;
}
