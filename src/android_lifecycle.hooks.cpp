// android_lifecycle.hooks.cpp: the strong definitions of android_lifecycle.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of android_lifecycle.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "android_lifecycle.h"

//@ hook_units: mark replaces=1 wrap=1 lines=4
#if defined(__ANDROID__)
extern "C" JNIEXPORT void JNICALL Java_io_github_jarrodfeng_wwe2k14_GameActivity_nativeAppInFront(JNIEnv*, jclass,
                                                                                                 jboolean front) {
  wwe2k14::android_lifecycle::SetInFront(front != JNI_FALSE);
}
#endif
