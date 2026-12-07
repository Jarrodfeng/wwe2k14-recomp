#pragma once
// S115 HEATCLOCK (Android; docs\research\s115\HEATCLOCK.md): what the performance hint session is told one frame's WORK took.
//
// Before: the swap-to-swap length (FrameStats::OnSwap's frame_ms). That length holds the swap thread's wait for our vblank tick (the
// game's GPU fence wait, which our "Owner timing" thread releases on the 60 Hz clock: gpu_timeline.hooks.cpp wwe2k14_gpu_wait_begin /
// _end, frame_split TakeWaits().fence), so a 60 fps frame reported about 16.7 ms against a 16.7 ms target (33.3 against 33.3 at 30 fps)
// however little CPU it used. The system read that as a frame that fills its whole budget: no reason to lower the clocks, and every
// late frame (only late ones exist: the tick never lets a frame end early) a reason to raise them.
//
// Now: the frame's length minus that wait (what is left is the game's own work on the swap thread: the barrier wait for the update
// threads, the walk, the scene end), never less than the CPU the render host thread spent since the last swap (rdr_host: build / record
// / submit of the picture; the swap thread never waits for it, its mailbox drops a tick instead, host_core.h Mailbox::Post) or the
// record stage's CPU (rdr::g_record_thread_ns_total, when that stage runs). The target is unchanged (frame_word.h TargetFrameMs).
// --wwe2k14_android_perf_hint_work=false reports the frame's length again (the A/B on a phone).

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#if defined(__ANDROID__) || defined(__linux__)
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#endif

#include <rex/cvar.h>

REXCVAR_DECLARE(bool, wwe2k14_android_perf_hint_work);

namespace wwe2k14::perf_hint_work {

// The duration to report, ms (> 0). frame_ms = swap to swap; fence_wait_ms = the swap thread's GPU fence waits in that frame (the tick);
// host_cpu_ms / record_cpu_ms = those threads' CPU in the same span, < 0 = not known.
inline double WorkMs(double frame_ms, double fence_wait_ms, double host_cpu_ms, double record_cpu_ms) {
  double work = frame_ms - std::max(0.0, fence_wait_ms);
  work = std::max(work, host_cpu_ms);
  work = std::max(work, record_cpu_ms);
  return std::max(work, 0.1);
}

// One thread's CPU time by its name (/proc/self/task/TID/comm), from its schedstat (ns on a CPU). Looked for every 300 calls until
// found; a thread that has gone (the read fails) is looked for again.
class ThreadCpu {
 public:
  explicit ThreadCpu(const char* name) : name_(name) {}
  // The thread's CPU since the last call, ms; -1 = unknown (not found yet, or the first reading).
  double TakeMs() {
#if defined(__ANDROID__) || defined(__linux__)
    if (fd_ < 0 && !Find()) return -1.0;
    char buf[96];
    const ssize_t n = ::pread(fd_, buf, sizeof(buf) - 1, 0);
    if (n <= 0) {
      ::close(fd_);
      fd_ = -1, last_ns_ = 0;
      return -1.0;
    }
    buf[n] = 0;
    const uint64_t ns = std::strtoull(buf, nullptr, 10);
    const double ms = last_ns_ != 0 && ns >= last_ns_ ? double(ns - last_ns_) / 1e6 : -1.0;
    last_ns_ = ns;
    return ms;
#else
    return -1.0;
#endif
  }

 private:
#if defined(__ANDROID__) || defined(__linux__)
  bool Find() {
    if (calls_++ % 300 != 0) return false;
    DIR* dir = opendir("/proc/self/task");
    if (!dir) return false;
    while (dirent* e = readdir(dir)) {
      const int tid = std::atoi(e->d_name);
      if (tid <= 0) continue;
      char path[64], name[32] = {};
      std::snprintf(path, sizeof(path), "/proc/self/task/%d/comm", tid);
      if (FILE* f = std::fopen(path, "r")) {
        if (!std::fgets(name, sizeof(name), f)) name[0] = 0;
        std::fclose(f);
      }
      name[std::strcspn(name, "\n")] = 0;
      if (std::strcmp(name, name_) != 0) continue;
      std::snprintf(path, sizeof(path), "/proc/self/task/%d/schedstat", tid);
      fd_ = ::open(path, O_RDONLY | O_CLOEXEC);
      break;
    }
    closedir(dir);
    last_ns_ = 0;
    return fd_ >= 0;
  }
  int fd_ = -1;
  uint32_t calls_ = 0;
  uint64_t last_ns_ = 0;
#endif
  const char* name_;
};

// FrameStats::OnSwap, once per guest frame while the hint session reports (PerfHint::Reporting; the ignored frames too, so each reading
// covers one frame).
class Work {
 public:
  double Take(double frame_ms, double fence_wait_ms, double record_cpu_ms) {
    if (!REXCVAR_GET(wwe2k14_android_perf_hint_work)) return frame_ms;
    return WorkMs(frame_ms, fence_wait_ms, host_.TakeMs(), record_cpu_ms);
  }

 private:
  ThreadCpu host_{"rdr_host"};
};

inline Work g_work;

}  // namespace wwe2k14::perf_hint_work
