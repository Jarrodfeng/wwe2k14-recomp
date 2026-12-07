// android_memory.hooks.cpp: the strong definitions of android_memory.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of android_memory.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "android_memory.h"

//@ hook_units: mark replaces=1 wrap=1 lines=13
#if defined(__ANDROID__)
extern "C" JNIEXPORT void JNICALL Java_io_github_jarrodfeng_wwe2k14_GameActivity_nativeTrimMemory(JNIEnv*, jclass,
                                                                                                 jint level) {
  // ComponentCallbacks2: 5 running moderate, 10 running low, 15 running critical, 20 UI hidden, 40+ in the background.
  const char* what = level >= 40 ? "in the background" : level >= 20 ? "UI hidden"
                     : level >= 15 ? "running critical" : level >= 10 ? "running low" : "running moderate";
  const bool purge = level >= 10;
  if (purge) mallopt(M_PURGE, 0);
  REXLOG_WARN("[wwe2k14][memory] Android: memory low (trim level {}, {}){}", int(level), what,
              purge ? "; freed memory handed back" : "");
  wwe2k14::blackbox::Note("memory low (Android trim level %d, %s)%s", int(level), what,
                          purge ? "; freed memory handed back" : "");
  wwe2k14::hang_guard::NoteTrim();  // Session 95
}
#endif
