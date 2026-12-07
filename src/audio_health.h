#pragma once
// wwe2k14 - S115 C65STALL (docs\research\s115\C65STALL.md; GitHub #584, phone report 006: crackling audio, and the players' audio desync reports).
//   1. The audio health line, every 10 s of the swap thread: frames the device asked, frames the game gave, the silence the SDK inserted
//      (underruns), and the picture's drift against the wall clock (src\audio_health_core.h says why each number is what it says). The count
//      rides the SDK's audio tap (rex/perf/audio_tap.h, one slot): when --wwe2k14_audio_capture holds it, the line is off (said once).
//      A window in which the app was out of front is not counted (SDL pauses the device there: Window::away in audio_health_core.h).
//   2. Android: the audio chain's threads (Wwise's mixer and stream reader, the SDK's Audio Worker) run at Android's audio priority, never pinned
//      to a core (the scheduler keeps them where a core is free; the phone of report 006 has 2 big + 6 little cores and our busy threads on both).
//      A thread is set once; the scan runs every 5 s until the three are found or 2 minutes passed. Each result is one line (the report shows it).
#include <rex/logging.h>
#include <rex/perf/audio_tap.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <string>

#include <rex/cvar.h>

#include "android_lifecycle.h"  // InFront / g_left_count: the windows the app spent out of front are not counted
#include "audio_health_core.h"
#include "frame_word.h"  // TargetFrameMs: the game's own step

#if defined(__ANDROID__)
#include <dirent.h>
#include <sys/resource.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <set>
#endif

namespace wwe2k14::audio_health {

inline Meter g_meter;
inline std::atomic<bool> g_tap_on{false};

inline int64_t SteadyNs() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// OnPostSetup (app_run_wiring.cpp), after audio_capture::Install: capture_armed = --wwe2k14_audio_capture holds the tap.
inline void Install(bool capture_armed) {
  if (capture_armed) {
    REXLOG_INFO("[wwe2k14][audio] health line off this run: --wwe2k14_audio_capture holds the SDK's audio tap");
    return;
  }
  rex::perf::audio::SetTap([](void*, const void*, uint32_t samples, uint32_t, uint32_t frequency) { g_meter.OnFrame(samples, frequency, SteadyNs()); }, &g_meter);
  g_tap_on.store(true, std::memory_order_relaxed);
}

#if defined(__ANDROID__)
struct PrioScan {
  std::set<int> done;            // tids set (or refused) once
  bool found[kAudioThreadCount] = {};
  int64_t next_ns = 0, first_ns = 0;
  bool over = false;
};
// One look at /proc/self/task: every audio thread not seen yet gets the audio priority (the first nice value the phone accepts).
inline void ScanAudioThreads(PrioScan& s) {
  DIR* d = opendir("/proc/self/task");
  if (!d) return;
  while (dirent* e = readdir(d)) {
    const int tid = std::atoi(e->d_name);
    if (tid <= 0 || s.done.count(tid)) continue;
    char path[64], comm[32] = {};
    std::snprintf(path, sizeof path, "/proc/self/task/%d/comm", tid);
    FILE* f = std::fopen(path, "r");
    if (!f) continue;
    const size_t n = std::fread(comm, 1, sizeof comm - 1, f);
    std::fclose(f);
    comm[n] = 0;
    if (char* nl = std::strchr(comm, '\n')) *nl = 0;
    const int which = AudioThreadIndex(comm);
    if (which < 0) continue;
    s.done.insert(tid);
    s.found[which] = true;
    const int before = getpriority(PRIO_PROCESS, tid);
    int took = 0, err = 0;
    for (int nice : kNiceTries) {
      if (setpriority(PRIO_PROCESS, tid, nice) == 0) {
        took = nice;
        break;
      }
      err = errno;
    }
    if (took)
      REXLOG_INFO("[wwe2k14][audio] priority: thread '{}' ({}) nice {} -> {}{}", comm, tid, before, took, took == kNiceTries[0] ? " (Android's audio priority)" : " (the audio priority was refused)");
    else
      REXLOG_INFO("[wwe2k14][audio] priority: thread '{}' ({}) stays at nice {}: every raise refused ({})", comm, tid, before, std::strerror(err));
  }
  closedir(d);
}
#endif

// The swap thread, once per guest frame (kernel_vdswap.cpp VdSwapOverride).
inline void OnSwap() {
  static Reporter rep;
  static uint32_t left_seen = 0;  // android_lifecycle::g_left_count at the last look
  static bool away = false;       // out of front since the last take (seen at a swap, or a leave counted while this thread was blocked)
  const int64_t now = SteadyNs();
  rep.OnSwap(TargetFrameMs(), now);
  if (const uint32_t left = android_lifecycle::g_left_count.load(std::memory_order_relaxed); left != left_seen) left_seen = left, away = true;
  if (!android_lifecycle::InFront()) away = true;
  if (g_tap_on.load(std::memory_order_relaxed) && rep.Due(now, 10'000'000'000ll)) {
    const uint32_t queue = uint32_t(std::max(0L, std::strtol(rex::cvar::GetFlagByName("audio_maxqframes").c_str(), nullptr, 10)));
    const Window w = rep.Take(g_meter, now, queue, away);
    away = false;
    if (w.valid) REXLOG_INFO("{}", FormatLine(w));
  }
#if defined(__ANDROID__)
  static PrioScan scan;
  if (scan.over || now < scan.next_ns) return;
  if (!scan.first_ns) scan.first_ns = now;
  scan.next_ns = now + 5'000'000'000ll;
  ScanAudioThreads(scan);
  bool all = true;
  for (bool f : scan.found) all = all && f;
  if (all || now - scan.first_ns > 120'000'000'000ll) {
    scan.over = true;
    // S115 C65STALL review: a thread never found is said, so the report tells "not raised" from "not looked for"
    std::string missing;
    for (int i = 0; i < kAudioThreadCount; ++i)
      if (!scan.found[i]) missing += std::string(missing.empty() ? "'" : ", '") + kAudioThreads[i] + "'";
    if (!missing.empty()) REXLOG_INFO("[wwe2k14][audio] priority: no thread named {} after 120 s: left at its own priority", missing);
  }
#endif
}

}  // namespace wwe2k14::audio_health
