// wwe2k14 - S111 WIRE: a click on the Create a Superstar tab bar (docs\research\s111\CASTABS.md "After our last action").
// A click on the LB / RB indicator is ONE press of the game's own LB / RB into the editor host's mixin H+28 (the host's slot 14 / 17
// -> previous / next tab, refused while H+976 != 0 or the tab bar's T+936 == 0); a click on a tab icon walks there with LB / RB
// (mouse_cas_core TabPress) until the tab bar's T+940 is that tab. The boxes are src\mouse_cas_tabs.h's. The press is
// mouse_press's: it runs at the game's own fill of H+28, only while the host is settled (HostIdle), and the player's own press in
// that tick wins (the step ends).
#pragma once

#include <atomic>
#include <cstdint>

#include "mouse_cas.h"
#include "mouse_cas_tabs.h"
#include "mouse_press.h"

namespace wwe2k14::mouse_cas_go {

namespace core = mouse_cas_core;

constexpr uint32_t kHostMixin = 28;
constexpr int kMaxPresses = 2 * mouse_cas_tabs::kTabs;  // a walk never needs more; a refused press ends it

struct Ask {
  std::atomic<int> tab{-1};        // the tab to walk to, -1 = a single indicator press
  std::atomic<uint32_t> bit{0};    // the indicator's press (core::kLb / kRb)
  std::atomic<int> presses{0};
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
  if (a.tab.load() < 0) {
    done = true;
    return a.bit.load();
  }
  const uint32_t T = core::Word(H + core::kHTabBar);
  const uint32_t bits = core::TabPress(int(core::Word(T + core::kTIndex)), a.tab.load(), core::Word(T + core::kTAllowed) != 0, false, done);
  if (bits && a.presses.fetch_add(1) >= kMaxPresses) {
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
  a.tab = tab, a.bit = ind, a.presses = 0;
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
