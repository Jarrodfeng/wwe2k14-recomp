// wwe2k14 - S114 T0: the shared state of the Android menu touch (docs\research\s114\TOUCH_BRIEF.md). ONE owner writes it (lane PADVIS:
// the virtual pad's visibility state machine: the game's mode, whether the pad is on screen, the phone launcher's switch); the menu
// touch (lane TOUCHMENU) and the phone keyboard (lane TOUCHIME) read MenuTouchLive() before they act on a touch. Pure (no SDK), so a host
// unit can drive it. Jarrod (2026-12-02 22:0x): "We should disable this menu touch input if the virtual controls are on screen as well";
// "This will also be a default, like it is on PC with mouse controls already".
#pragma once

#include <atomic>
#include <cstdint>

namespace wwe2k14::touch_state {

// Menu = the front end's menus (pad hidden by default, the corner toggle shown); Gameplay = a match being played (pad shown, no toggle,
// menu touch never acts); Pause = a menu shown during a match (pad as it was in gameplay, the toggle shown).
enum class Mode : uint8_t { Menu = 0, Gameplay = 1, Pause = 2 };

struct State {
  std::atomic<uint8_t> mode{uint8_t(Mode::Menu)};
  std::atomic<bool> pad_shown{false};  // the virtual pad is on screen
  std::atomic<bool> enabled{true};     // the phone launcher's switch: menu touch on (the default, as the PC mouse)
};

inline State& S() {
  static State s;
  return s;
}

inline Mode CurrentMode() { return Mode(S().mode.load(std::memory_order_relaxed)); }
inline void SetMode(Mode m) { S().mode.store(uint8_t(m), std::memory_order_relaxed); }
inline bool PadShown() { return S().pad_shown.load(std::memory_order_relaxed); }
inline void SetPadShown(bool shown) { S().pad_shown.store(shown, std::memory_order_relaxed); }
inline bool Enabled() { return S().enabled.load(std::memory_order_relaxed); }
inline void SetEnabled(bool on) { S().enabled.store(on, std::memory_order_relaxed); }

// Menu touch acts only while it is switched on, the virtual pad is off the screen and no match is being played.
inline bool MenuTouchLive() { return Enabled() && !PadShown() && CurrentMode() != Mode::Gameplay; }

}  // namespace wwe2k14::touch_state
