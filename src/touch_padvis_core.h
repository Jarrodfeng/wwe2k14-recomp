// wwe2k14 - S114 PADVIS: the Android virtual pad's visibility, the pure part (no SDK, no JNI: tools\android\padvis_unit.cpp drives it).
// docs\research\s114\TOUCH_BRIEF.md item 6 (Jarrod, 2026-12-02 22:0x): "with this, we should have the virtual gamepad hidden. [As a]
// fallback, we'll have a low opacity bottom right corner controller icon in a circle, which you can tap to turn the virtual input touch
// controls on and off while on the menus. For the pause menu, we'll do the same ... however by default with pausing in game leave the
// controls where they are, if a player wants to unpause they quickly can with the same button, same position."
//
//   Classify    the game's mode from the facts the mouse already uses to stay out of gameplay and to serve the pause menu
//               (src\touch_padvis.h reads them: mouse_menu::InMatch, mouse_ingame::Up, mouse_story_gate::MatchHoldsMouse).
//   ModeFilter  a mode must hold kSettleFrames frames before it counts (the pause menu and a question it opens hand the input over
//               within a few frames; a one-frame gap must not pop a hidden pad back).
//   Machine     what the overlay shows: the pad (menus: hidden until the corner icon is tapped; gameplay: shown; pause: shown on
//               entry, the icon hides it) and the corner icon (menus and pause, never in gameplay). Switched off (the phone
//               launcher's MENU TOUCH): the pad as before this lane (shown everywhere), no icon.
#pragma once

#include <cstdint>

#include "touch_state.h"  // Mode

namespace wwe2k14::touch_padvis_core {

using Mode = touch_state::Mode;

// in_match: the sequence is the in-game one (mouse_menu::InMatch). pause_up: the pause menu or a question it opened has the input
// (mouse_ingame::Up). match_holds: a match holds the mouse (mouse_story_gate::MatchHoldsMouse: false while the Create-A-Story editor,
// which runs in the same sequence, is up: that editor is a menu).
inline Mode Classify(bool in_match, bool pause_up, bool match_holds) {
  if (!in_match) return Mode::Menu;
  if (pause_up) return Mode::Pause;
  return match_holds ? Mode::Gameplay : Mode::Menu;
}

inline constexpr int kSettleFrames = 6;

struct ModeFilter {
  Mode current = Mode::Menu, pending = Mode::Menu;
  int count = 0;
  // Game thread, once a frame: the raw mode; returns the settled one.
  Mode Feed(Mode raw) {
    if (raw == current) {
      count = 0;
    } else if (raw == pending && count > 0) {
      if (++count >= kSettleFrames) current = raw, count = 0;
    } else {
      pending = raw, count = 1;
      if (kSettleFrames <= 1) current = raw, count = 0;
    }
    return current;
  }
};

// The overlay's answer: bits of Vis.
enum Vis : uint32_t { kPad = 1u, kIcon = 2u };

struct Machine {
  Mode last = Mode::Menu;
  bool menu_pad = false;  // menus: the pad shown by an icon tap (hidden by default)
  bool pause_pad = true;  // pause: the pad as it was in gameplay (shown) until the icon hides it
  // mode: the settled mode; enabled: the MENU TOUCH switch; tap: the corner icon was tapped (since the last call).
  uint32_t Step(Mode mode, bool enabled, bool tap) {
    if (mode != last) {
      if (mode == Mode::Pause) pause_pad = true;                     // every pause opens over the pad as gameplay left it
      if (mode == Mode::Menu && last != Mode::Menu) menu_pad = false;  // back on the menus from a match: hidden again
      last = mode;
    }
    if (!enabled) return kPad;  // MENU TOUCH off: the pad shows everywhere, as before, and no icon
    if (tap) {
      if (mode == Mode::Menu) menu_pad = !menu_pad;
      if (mode == Mode::Pause) pause_pad = !pause_pad;
    }
    switch (mode) {
      case Mode::Gameplay: return kPad;
      case Mode::Pause: return (pause_pad ? kPad : 0u) | kIcon;
      case Mode::Menu:
      default: return (menu_pad ? kPad : 0u) | kIcon;
    }
  }
};

}  // namespace wwe2k14::touch_padvis_core
