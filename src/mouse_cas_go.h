// wwe2k14 - S111 WIRE: a click on the Create a Superstar tab bar (docs\research\s111\CASTABS.md "After our last action").
// A click on the LB / RB indicator is ONE press of the game's own LB / RB into the editor host's mixin H+28 (the host's slot 14 / 17
// -> previous / next tab, refused while H+976 != 0 or the tab bar's T+936 == 0); a click on a tab icon walks there with LB / RB
// (mouse_cas_core TabPress) until the tab bar's T+940 is that tab. The boxes are src\mouse_cas_tabs.h's. The press is
// mouse_press's: it runs at the game's own fill of H+28, only while the host is settled (HostIdle), and the player's own press in
// that tick wins (the step ends).
// S114 ARMCORES: the tab and the indicator's press are ONE mouse_ask word (they were separate atomics: a step could pair one click's
// tab with another's indicator bit); the press count is the game thread's own, started over when the word's serial changes.
#pragma once

#include <atomic>
#include <cstdint>

#include "mouse_ask.h"          // the tab / indicator press with who armed it, one word with its serial
#include "mouse_cas.h"
#include "mouse_cas_tabs.h"
#include "mouse_press.h"

namespace wwe2k14::mouse_cas_go {

namespace core = mouse_cas_core;

constexpr uint32_t kHostMixin = 28;
constexpr int kMaxPresses = 2 * mouse_cas_tabs::kTabs;  // a walk never needs more; a refused press ends it

// The act of a tab icon's walk; an indicator's act is its own press (core::kLb / kRb), the target then unused.
constexpr uint32_t kWalk = 1;
static_assert(core::kLb != kWalk && core::kRb != kWalk && core::kLb <= 0xFFFF && core::kRb <= 0xFFFF);  // (mouse_ask: act 16 bits)

struct Ask {
  // UI thread -> game thread: the tab to walk to (act kWalk) or an indicator's single press (act = its press), one word.
  mouse_ask::AskCell ask;
  // Game thread: the presses made for the ask whose serial is `walk` (a new ask starts over).
  uint16_t walk = 0;
  int presses = 0;
};
inline Ask& A() {
  static Ask a;
  return a;
}

// Game thread, at the fill of the host's mixin.
inline uint32_t Step(uint32_t mixin, bool& done) {
  Ask& a = A();
  const uint32_t H = mixin - kHostMixin;
  // not the editor any more / the player pressed / a driver (go-to, pick, row verb) presses the editor: stand down (as mouse_cas ListStep)
  if (mouse_cas::Host() != H || core::Word(mixin + mouse_press::kPressWord) || cas_driver::g_owner != cas_driver::kNone) {
    done = true;
    return 0;
  }
  // a tab change or a page move is still running: wait (each fill of H+28 renews the ask; it lapses when the host mixin stops filling
  // for mouse_press kExpireFrames, at the player's press, or when the mouse arms another action)
  if (!core::HostIdle(H)) return 0;
  const mouse_ask::Ask k = a.ask.Load();  // the tab or the indicator's press, and who armed it, one load
  if (k.serial != a.walk) a.walk = k.serial, a.presses = 0;
  if (k.act != kWalk) {  // an indicator's one press (0: nothing asked)
    done = true;
    return k.act;
  }
  const uint32_t T = core::Word(H + core::kHTabBar);
  const uint32_t bits = core::TabPress(int(core::Word(T + core::kTIndex)), k.target, core::Word(T + core::kTAllowed) != 0, false, done);
  if (bits && a.presses++ >= kMaxPresses) {
    done = true;
    return 0;
  }
  return bits;
}

// UI thread: a tab click's walk / indicator press is still armed while the host is settled (between two of the walk's presses, after
// the page of a tab arrived): a hover then must not replace it (a pending click wins over a hover, as in mouse_cas OnMove), else a
// move onto a row of the new page would stop the walk on the tab between.
inline bool Pending() {
  const uint32_t H = mouse_cas::Host();
  return H && mouse_press::Live(H + kHostMixin) && mouse_press::P().step.load() == &Step && core::HostIdle(H);
}

// UI thread: a left click. True when it hit a tab icon or an LB / RB indicator of the editor's shown page.
inline bool OnClick(float ux, float uy) {
  const uint32_t H = mouse_cas::Host();
  if (!H || !core::HostIdle(H)) return false;
  const uint32_t P = core::Word(H + core::kHPage);
  if (!P) return false;
  Ask& a = A();
  const uint32_t ind = mouse_cas_tabs::IndicatorAt(P, ux, uy);
  const int tab = ind ? -1 : mouse_cas_tabs::TabAt(P, ux, uy);
  if (!ind && tab < 0) return false;
  a.ask.Click(ind ? -1 : tab, mouse_script::ArmedBy(), ind ? ind : kWalk);  // the walk or the press, and its source: one store
  mouse_press::Arm(H + kHostMixin, &Step);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log)) {  // S111 FIXCAS: the take, with the tab the walk starts from (t = the game's T+940 index)
    const uint32_t T = core::Word(H + core::kHTabBar);
    if (ind)
      REXLOG_INFO("[wwe2k14][mouse] cas tab click at ({:.0f}, {:.0f}): the {} indicator (tab now {}, tabs on {})", ux, uy,
                  ind == core::kLb ? "LB" : "RB", core::Word(T + core::kTIndex), core::Word(T + core::kTAllowed));
    else
      REXLOG_INFO("[wwe2k14][mouse] cas tab click at ({:.0f}, {:.0f}): tab {} (walk from tab {}, tabs on {})", ux, uy, tab,
                  core::Word(T + core::kTIndex), core::Word(T + core::kTAllowed));
  }
  return true;
}

}  // namespace wwe2k14::mouse_cas_go
