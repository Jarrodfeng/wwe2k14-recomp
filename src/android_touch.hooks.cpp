// android_touch.hooks.cpp: the strong definitions of android_touch.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of android_touch.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "android_touch.h"

//@ hook_units: mark replaces=1 wrap=1 lines=34
#if defined(__ANDROID__)
// Session 95 (LADDER, plan item 13): how many real pads the game's input driver (the SDK's sdl_input_driver.cpp) has OPENED, -1 =
// the driver has not seen a pad event yet (or this build has no such function). TouchOverlay hides the touch controls only when this is
// above 0: a pad Android lists but SDL cannot open used to leave the player with no controls at all. Looked up with dlsym so a library
// without the function still loads.
extern "C" JNIEXPORT jint JNICALL Java_io_github_jarrodfeng_wwe2k14_TouchOverlay_nativeRealPads(JNIEnv*, jclass) {
  using Fn = int (*)();
  static Fn fn = reinterpret_cast<Fn>(dlsym(RTLD_DEFAULT, "rex_input_real_pad_count"));
  return fn ? jint(fn()) : jint(-1);
}

extern "C" JNIEXPORT jboolean JNICALL Java_io_github_jarrodfeng_wwe2k14_TouchOverlay_nativeSetActive(JNIEnv*, jclass,
                                                                                                   jboolean on) {
  std::lock_guard lock(wwe2k14::android_touch::g_mutex);
  return wwe2k14::android_touch::SetActiveLocked(on) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_io_github_jarrodfeng_wwe2k14_TouchOverlay_nativeUpdate(
    JNIEnv*, jclass, jint buttons, jfloat lx, jfloat ly, jfloat rx, jfloat ry, jfloat lt, jfloat rt) {
  using namespace wwe2k14::android_touch;
  std::lock_guard lock(g_mutex);
  if (!g_joy) return;
  for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
    if (kButtons & (1u << b)) SDL_SetJoystickVirtualButton(g_joy, b, (uint32_t(buttons) >> b) & 1);
  SDL_SetJoystickVirtualAxis(g_joy, SDL_GAMEPAD_AXIS_LEFTX, Axis(lx));
  SDL_SetJoystickVirtualAxis(g_joy, SDL_GAMEPAD_AXIS_LEFTY, Axis(ly));
  SDL_SetJoystickVirtualAxis(g_joy, SDL_GAMEPAD_AXIS_RIGHTX, Axis(rx));
  SDL_SetJoystickVirtualAxis(g_joy, SDL_GAMEPAD_AXIS_RIGHTY, Axis(ry));
  // Triggers: a virtual pad's trigger axis is read over the whole joystick range, -32768 released .. 32767 fully
  // pressed (SDL_gamepad.c sets the trigger's zero to the input minimum). 0 would be half pressed (b42 sent that).
  auto trigger = [](float t) { return Sint16(-32768 + int(std::clamp(t, 0.f, 1.f) * 65535.f)); };
  SDL_SetJoystickVirtualAxis(g_joy, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, trigger(lt));
  SDL_SetJoystickVirtualAxis(g_joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, trigger(rt));
}

#endif
