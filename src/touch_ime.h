// wwe2k14 - S114 TOUCHIME (docs\research\s114\TOUCHIME.md): on the phone, a tap on the game keyboard's INPUT TEXT opens Android's
// own keyboard. Jarrod (2026-12-02 22:4x): "Add, 1, bit explicitly based around tapping the input text, otherwise tapping game keyboard
// is the way to go".
//   - Where: the keyboard family's click (src\mouse_rules\frontend_sdk.h KbdClick) asks TapInputText first; every other tap on the
//     screen stays the game keyboard's (one tap per key). Which elements are the input text: src\touch_ime_core.h.
//   - What the phone keyboard types goes through the PC typing path (src\keyboard_typing.h), never a second text path: on Android SDL's
//     text input IS the phone keyboard (SDL registers no keyboard there, so SDL_StartTextInput shows it), and its characters arrive as
//     the same key downs and text events the PC keys send (the typing Listener: OnKeyDown / OnKeyChar -> Push -> the widget's frame).
//     So keyboard_typing no longer starts text input by itself on Android (it popped the phone keyboard whenever the game's opened).
//   - The phone's Enter / Done closes the phone keyboard (SDL_HINT_RETURN_KEY_HIDES_IME), it does not press the game's ENTER; the game's
//     keyboard closing closes it too (keyboard_typing PadFilter). The game's own ENTER / BACK keys keep their meaning.
//   - Only while touch_state::MenuTouchLive() (menu touch on, the virtual pad hidden); the PC never reaches it.
#pragma once

#include <rex/logging.h>
#include <rex/ui/window.h>

#include <atomic>
#include <cstdint>

#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "keyboard_typing.h"        // typing::S(): the window and the text-input flag of the PC typing path
#include "touch_ime_core.h"
#include "touch_state.h"
#include "ui_box_recorder_core.h"   // ui_box::G / Find: where the game drew an element

#if defined(__ANDROID__)
#include <SDL3/SDL.h>
#endif

namespace wwe2k14::touch_ime {

// UI thread: open the phone keyboard through the typing path's text input. SDL switches the text input off by itself when the phone
// keyboard's Done or the back gesture closes it, while the window still holds it as on, so it is switched off and on again here.
inline void ShowPhoneKeyboard() {
#if defined(__ANDROID__)
  typing::State& s = typing::S();
  rex::ui::Window* const window = s.window;
  if (!window) return;  // the typing path is not installed (--wwe2k14_keyboard_typing off): nothing would take the characters
  s.text_input = true;  // keyboard_typing's PadFilter switches it off when the game's keyboard closes
  window->app_context().CallInUIThreadDeferred([window] {
    SDL_Window* const focus = SDL_GetKeyboardFocus();
    if (focus && SDL_ScreenKeyboardShown(focus)) return;  // already up
    SDL_SetHint(SDL_HINT_RETURN_KEY_HIDES_IME, "1");      // the phone's Enter / Done closes it (no RETURN reaches the game)
    window->SetTextInputActive(false);
    window->SetTextInputActive(true);
  });
#endif
}

// UI thread, the keyboard family's click: true when (ux, uy) (1280 x 720 game-screen units) is on the drawn input text of the keyboard
// layout `layout` and the phone keyboard opens; false otherwise (the PC always: the click is the game keyboard's).
inline bool TapInputText(uint32_t layout, float ux, float uy) {
#if defined(__ANDROID__)
  if (!layout || !touch_state::MenuTouchLive()) return false;
  const uint64_t now = g_guest_frame.load(std::memory_order_acquire);
  const bool on = OnInputText(
      [&](int e, ui_box::Box& b) {
        ui_box::Drawn d;
        if (!ui_box::Find(ui_box::G(), now, layout, e, 0, d)) return false;
        b = d.box;
        return true;
      },
      ux, uy);
  if (!on) return false;
  REXLOG_INFO("[wwe2k14][touch] input text tapped at {:.0f},{:.0f}: the phone's keyboard opens", ux, uy);
  ShowPhoneKeyboard();
  return true;
#else
  (void)layout, (void)ux, (void)uy;
  return false;
#endif
}

}  // namespace wwe2k14::touch_ime
