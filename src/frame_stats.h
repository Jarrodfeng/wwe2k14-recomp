
// wwe2k14 - guest frame timing: FrameStats::OnSwap's declaration (the per-frame bookkeeping, frame_stats.cpp) for the few units that call it or
// read the cvar below. S115 GUESTFRAME: the frame clock and the per-frame counters are src/guest_frame.h, the run's log number and capture
// folder src/run_log.h; the ~95 headers that only wanted those include them instead of this header (S115 HUBSPLIT moved the bodies out).

#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#if defined(_WIN32)  // Session 63 (Android port): Windows / x86 only
#include <share.h>
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "platform/compat.h"  // <windows.h> on Windows (Session 63)
#endif
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#if !defined(_WIN32)
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>

#include <ctime>
#include <map>
#endif

#include <thread>

// Kept here (S115 HUBSPLIT): other headers and units read this cvar and may lean on this declaration; frame_stats.cpp declares the six it alone reads.
REXCVAR_DECLARE(bool, wwe2k14_rdr_owner);  // S112 ENDFREEZE review: the slow-frame line's "made" part comes from our renderer when it owns the window

#include "guest_frame.h"  // S115 GUESTFRAME: g_guest_frame, the per-frame counters, NoteScene (moved there unchanged)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)

namespace wwe2k14 {


// The per-frame bookkeeping (frames csv, slow-frame / hitch lines, summaries, the switch refresh, the scene mode snapshot): FrameStats::OnSwap, defined
// in frame_stats.cpp. VdSwapOverride (kernel_vdswap.cpp) calls it once per guest frame.
class FrameStats {
 public:
  void OnSwap();
};

inline FrameStats g_frame_stats;

}  // namespace wwe2k14
