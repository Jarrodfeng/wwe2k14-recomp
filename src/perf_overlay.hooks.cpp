// perf_overlay.hooks.cpp: the strong definitions of perf_overlay.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of perf_overlay.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "perf_overlay.h"

//@ hook_units: mark replaces=1 wrap=1 lines=5
#if defined(__ANDROID__)
// GameActivity.java: Android's battery broadcast (EXTRA_TEMPERATURE, tenths of a degree C), at start and on changes.
extern "C" JNIEXPORT void JNICALL Java_io_github_jarrodfeng_wwe2k14_GameActivity_nativeBatteryTemperature(JNIEnv*, jclass,
                                                                                                         jint tenths) {
  wwe2k14::perf_overlay::D().battery_tenths.store(int(tenths), std::memory_order_relaxed);
}
#endif
