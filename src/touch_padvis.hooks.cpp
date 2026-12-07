// touch_padvis.hooks.cpp: the strong definitions of touch_padvis.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of touch_padvis.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "touch_padvis.h"

//@ hook_units: mark replaces=1 wrap=1 lines=7
#if defined(__ANDROID__)
extern "C" JNIEXPORT jint JNICALL Java_io_github_jarrodfeng_wwe2k14_PadToggle_nativePadVis(JNIEnv*, jclass, jboolean tap) {
  return jint(wwe2k14::touch_padvis::Poll(tap == JNI_TRUE));
}

extern "C" JNIEXPORT void JNICALL Java_io_github_jarrodfeng_wwe2k14_PadToggle_nativePadOnScreen(JNIEnv*, jclass, jboolean on) {
  wwe2k14::touch_state::SetPadShown(on == JNI_TRUE);
}
#endif
