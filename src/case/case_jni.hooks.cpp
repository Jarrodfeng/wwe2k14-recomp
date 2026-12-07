// case_jni.hooks.cpp: the strong definitions of case_jni.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of case_jni.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "case_jni.h"

//@ hook_units: mark replaces=1 wrap=1 lines=1
#if defined(__ANDROID__)
extern "C" JNIEXPORT void JNICALL Java_io_github_jarrodfeng_wwe2k14_CaseButton_nativeCaseTap(JNIEnv*, jclass) { case_hook::RequestTap(); }
#endif
