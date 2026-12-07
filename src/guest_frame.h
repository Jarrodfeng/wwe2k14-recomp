// wwe2k14 - the guest frame clock and the per-frame counters (S115 GUESTFRAME, out of frame_stats.h unchanged): what ~80 headers name and
// nothing else. No project includes, and keep it that way: an edit here recompiles every unit that reads the frame number. The per-frame
// bookkeeping that writes these (FrameStats::OnSwap) is in frame_stats.h / frame_stats.cpp; the run's log number and capture folder in run_log.h.

#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace wwe2k14 {

// Guest frames presented so far (VdSwap calls). Also the clock for input replay later.
inline std::atomic<uint64_t> g_guest_frame{0};

// Session 73: what the game side did in the current frame (the slow-frame lines): files opened (kernel_overrides.h
// file hook), memory pool probes (MmAllocatePhysicalMemoryEx calls), and the scene marker for the CSV
// (session_log.h's scene changes, load_turbo.h's window ends).
inline std::atomic<uint32_t> g_frame_file_opens{0};
inline std::atomic<uint32_t> g_frame_mem_probes{0};
inline std::mutex g_scene_marker_mutex;
inline std::string g_scene_marker;
inline void NoteScene(const std::string& what) {
  std::lock_guard<std::mutex> lock(g_scene_marker_mutex);
  if (!g_scene_marker.empty()) g_scene_marker += " / ";
  g_scene_marker += what;
}

// Session 29: set by harness steps that pause the game on purpose (a memory scan): the next frame's length is not a
// hitch (src/bookmark.h's automatic bookmarks skip it).
// S115 BGFRAME: also set by the Android lifecycle (out of front). FrameStats::OnSwap takes it (exchange) for the swap whose length it measures: that
// frame is no frame sample anywhere (frames csv not_game = 1); g_frame_not_game names it for the bookmark ring, whose interval of that frame carries the same gap.
inline std::atomic<bool> g_frame_time_ignore_next{false};
inline std::atomic<uint64_t> g_frame_not_game{0};

// Windows thread id of the first thread that called VdSwap (the game's main thread, as the profiler's "main thread");
// 0 before the first guest frame. thread_placement.h places it under the pseudo-name "main".
inline std::atomic<uint32_t> g_swap_thread_id{0};

}  // namespace wwe2k14
