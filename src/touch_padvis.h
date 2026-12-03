// wwe2k14 - S114 PADVIS: the Android virtual pad's visibility (docs\research\s114\TOUCH_BRIEF.md item 6; the rules: src\touch_padvis_core.h).
// The ONE writer of src\touch_state.h:
//   - the mode (Menu / Gameplay / Pause), once a guest frame (VdSwap, g_touch_frame_hook), from the facts the mouse already uses to stay
//     out of gameplay and to serve the pause menu: mouse_menu::InMatch (sequence 9), mouse_ingame::Up (the pause menu or its question
//     has the input), mouse_story_gate::MatchHoldsMouse (sequence 9 minus the Create-A-Story editor);
//   - the switch (--wwe2k14_menu_touch, the phone launcher's MENU TOUCH; default on, as the PC mouse);
//   - whether the pad is on the screen (PadToggle.java tells it on every overlay pass: nativePadOnScreen).
// PadToggle.java asks nativePadVis(tap) what to show (the pad, the corner icon) every overlay pass and on an icon tap; the answer comes
// from touch_padvis_core::Machine. Without a touch overlay (the launcher's touch controls OFF, an args.txt test run) nothing asks: the pad
// is never on the screen, the mode and the switch still decide touch_state::MenuTouchLive.
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>

#include <atomic>
#include <cstdint>
#include <mutex>

#include "input_script.h"      // g_touch_frame_hook
#include "mouse_ingame.h"      // mouse_ingame::Up (the pause menu / its question has the input)
#include "mouse_menu.h"        // mouse_menu::InMatch
#include "mouse_story_gate.h"  // mouse_story_gate::MatchHoldsMouse
#include "touch_padvis_core.h"
#include "touch_state.h"

#if defined(__ANDROID__)
#include <jni.h>
#endif

REXCVAR_DECLARE(bool, wwe2k14_menu_touch);

namespace wwe2k14::touch_padvis {

namespace core = touch_padvis_core;

inline const char* ModeName(touch_state::Mode m) {
  return m == touch_state::Mode::Gameplay ? "gameplay" : m == touch_state::Mode::Pause ? "pause" : "menu";
}

struct Vis {
  std::mutex mutex;
  core::Machine machine;
  uint32_t last = ~0u;
};
inline Vis& V() {
  static Vis v;
  return v;
}

// Game thread (VdSwap, kernel_overrides.h): the settled mode into touch_state, and the machine told of the change at once (S114
// review: a mode shorter than one 200 ms poll of the overlay, a short stretch of play between two pauses, is still a transition:
// the next pause opens over the shown pad).
inline void OnFrame(uint64_t /*frame*/) {
  static core::ModeFilter filter;
  const bool in_match = mouse_menu::InMatch();
  const touch_state::Mode raw =
      core::Classify(in_match, in_match && mouse_ingame::Up(), in_match && mouse_story_gate::MatchHoldsMouse());
  const touch_state::Mode settled = filter.Feed(raw);
  if (settled != touch_state::CurrentMode()) {
    touch_state::SetMode(settled);
    {
      Vis& v = V();
      std::lock_guard lock(v.mutex);
      v.machine.Step(settled, touch_state::Enabled(), false);
    }
    REXLOG_INFO("[wwe2k14][touch] mode {} (menu touch {})", ModeName(settled),
                touch_state::MenuTouchLive() ? "live" : "off");
  }
}

// OnPostSetup: the switch, and the frame step (Android only: no touch elsewhere).
inline void Install() {
#if defined(__ANDROID__)
  touch_state::SetEnabled(REXCVAR_GET(wwe2k14_menu_touch));
  g_touch_frame_hook = OnFrame;
  REXLOG_INFO("[wwe2k14][touch] menu touch {} (the virtual pad hides on the menus, the corner icon brings it back)",
              REXCVAR_GET(wwe2k14_menu_touch) ? "on" : "off");
#endif
}

// Android UI thread (PadToggle.java): what the overlay shows now (core::kPad | core::kIcon); tap = the corner icon was tapped.
inline uint32_t Poll(bool tap) {
  Vis& v = V();
  std::lock_guard lock(v.mutex);
  const touch_state::Mode mode = touch_state::CurrentMode();
  const uint32_t out = v.machine.Step(mode, touch_state::Enabled(), tap);
  if (out != v.last) {
    v.last = out;
    REXLOG_INFO("[wwe2k14][touch] {}: pad {}, corner icon {}{}", ModeName(mode), (out & core::kPad) ? "shown" : "hidden",
                (out & core::kIcon) ? "shown" : "hidden", tap ? " (icon tapped)" : "");
  }
  return out;
}

}  // namespace wwe2k14::touch_padvis

#if defined(__ANDROID__)
extern "C" JNIEXPORT jint JNICALL Java_io_github_jarrodfeng_wwe2k14_PadToggle_nativePadVis(JNIEnv*, jclass, jboolean tap) {
  return jint(wwe2k14::touch_padvis::Poll(tap == JNI_TRUE));
}

extern "C" JNIEXPORT void JNICALL Java_io_github_jarrodfeng_wwe2k14_PadToggle_nativePadOnScreen(JNIEnv*, jclass, jboolean on) {
  wwe2k14::touch_state::SetPadShown(on == JNI_TRUE);
}
#endif
