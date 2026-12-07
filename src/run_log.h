// wwe2k14 - this run's log number and capture folder (S115 GUESTFRAME, out of frame_stats.h unchanged). The headers that name a run's own
// files (captures, csvs, reports) include this; the frame clock is guest_frame.h. Only platform/compat.h of ours (windows.h for the process id).

#pragma once

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "platform/compat.h"  // <windows.h> on Windows (Session 63)
#else
#include <unistd.h>
#endif

namespace wwe2k14 {

// This run's log number: the newest logs/wwe2k14_NNN.log, which ReXGlue creates at startup. Our own files
// use it (frames_NNN.csv, captures/NNN_*.bmp) but never the "wwe2k14_" prefix, which ReXGlue's sequential
// log naming scans (core/logging.cpp NextSequentialLogPath). -1 if none.
// Session 8 task 0: taken ONCE and kept (CurrentLogNumber, primed in OnPostInitLogging right after ReXGlue created
// the log). With the run lock's shared mode up to 3 instances run at once, and a later scan would see another
// instance's newer log (runs 384/385 saved their screenshots as 386_*). run_and_triage serializes launches until
// the new log exists, so at priming time the newest log is this run's. One instance: same number as before.
inline int ScanNewestLogNumber() {
  int newest = -1;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::current_path() / "logs", ec)) {
    const std::string stem = entry.path().stem().string();
    if (entry.path().extension() != ".log" || stem.rfind("wwe2k14_", 0) != 0) continue;
    const std::string digits = stem.substr(8);
    if (digits.empty() || digits.find_first_not_of("0123456789") != std::string::npos) continue;
    newest = std::max(newest, std::stoi(digits));
  }
  return newest;
}
inline int CurrentLogNumber() {
  static std::atomic<int> cached{-1};
  int v = cached.load(std::memory_order_acquire);
  if (v >= 0) return v;
  v = ScanNewestLogNumber();
  if (v < 0) return v;
  int expected = -1;
  cached.compare_exchange_strong(expected, v, std::memory_order_acq_rel);
  return cached.load(std::memory_order_acquire);
}

// S108 SHOT-A (docs\research\s108\SHOT_plan.md 5): this run's own folder for the subject-shot outputs: captures\NNN_pPID (NNN = the log number, PID = the process id the run logs as
// "run log number: NNN (pid P)"). A run is told apart by its folder, never by a bare number. Fixed on first use (the verb runs long after start). Not created here.
inline std::filesystem::path RunCaptureDir() {
  static const std::filesystem::path dir = [] {
#ifdef _WIN32
    const unsigned long pid = GetCurrentProcessId();
#else
    const unsigned long pid = static_cast<unsigned long>(getpid());
#endif
    char name[48];
    std::snprintf(name, sizeof name, "%03d_p%lu", std::max(CurrentLogNumber(), 0), pid);
    return std::filesystem::current_path() / "captures" / name;
  }();
  return dir;
}

}  // namespace wwe2k14
