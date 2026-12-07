#pragma once
// Session 73 (Jarrod's idea 10 of the second ten, low memory): Android's memory warnings while the game runs
// (GameActivity.onTrimMemory -> nativeTrimMemory). Each goes into the game's log and the start-up black box
// (src\blackbox.h: "memory low", read by the launcher's LastRun), and from "running low" on, the C library hands the
// memory it holds free back to Android (bionic's M_PURGE). Nothing the game uses is dropped. When Android still closes
// the game, the launcher reads why from Android itself (LauncherActivity.writeLastGameExit, LOW_MEMORY).
#if defined(__ANDROID__)
#include <jni.h>
#include <malloc.h>

#include <rex/logging.h>

#include "blackbox.h"
#include "hang_guard.h"

// hooks: android_memory.hooks.cpp
#endif
