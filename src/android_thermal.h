#pragma once
// wwe2k14 - Session 93, idea 14 (Android only): the phone's thermal headroom (ADPF thermal API).
//
// AThermal_acquireManager / AThermal_getThermalHeadroom / AThermal_getCurrentThermalStatus (android/thermal.h, API 30+ / 31+;
// looked up in libandroid.so by dlsym, so the game still starts on older phones: no reading then). The headroom is a number the
// system forecasts: 0.0 = a cool device, 1.0 = the point where it throttles (severe), above 1.0 = throttling. NaN = no reading
// (the NDK: when the device does not support it, or when called significantly faster than once per second).
//
// S115 HEADROOM: Reader::Read() is the ONE place that asks the system (the headroom and the status), at most once a second;
// every user takes its cached Sample: Tick() below and FrameStats::LogThermal's "[wwe2k14][thermal]" line (frame_stats.cpp).
// Before, LogThermal made its own headroom call beside Tick's, sometimes in the same frame (inside the system's rate limit).
//
// --wwe2k14_android_thermal=true (default false: no heat hold; LogThermal still reads through Read() at each summary):
// - Tick() runs once per guest frame (src\android_pace.h OnFrame, from frame_stats.cpp) and judges each new reading (~1 s);
//   a [pace][thermal] line every 5 readings with a headroom number says what was read.
// - Headroom() is the latest headroom number for any other code (NaN until the first one, or when the phone has none).
// - Dynamic resolution (dynamic_res.h) is told the phone is hot by the rules in android_thermal_hold.h (Hold): headroom above
//   0.85 for 3 readings in a row, cool again under 0.75. Session 95: that no longer steps the picture down (r048 slid to 60%
//   with frames on time); it only holds dynamic resolution from probing back up (for at most 120 s after its last step).
// - S115 HEADROOM (report 025, a Xiaomi SM8250 on Android 14: headroom NaN all run, so the hold never ran): when the headroom
//   stays NaN for the first Hold::kNanReadings readings, the thermal STATUS drives the hold (hot at moderate or above for 3
//   readings, cool below it); one "[pace][thermal] heat hold driven by ..." line names the signal.

#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>

#include "android_thermal_hold.h"  // S115 HEADROOM: Sample, Hold (which signal drives the heat hold, hot / cool)
#include "dynamic_res.h"

REXCVAR_DECLARE(bool, wwe2k14_android_thermal);

#if defined(__ANDROID__)
#include <dlfcn.h>
#endif

namespace wwe2k14::android_thermal {

inline std::atomic<float> g_headroom{std::nanf("")};

// The latest headroom reading: 0 cool, 1 throttling point, NaN = none (switch off, API missing, or no reading yet).
inline float Headroom() { return g_headroom.load(std::memory_order_relaxed); }

// S115 HEADROOM: the one reader of the thermal API. Read() asks the system at most once a second (android/thermal.h: a headroom
// call "significantly faster than once per second" may return NaN) and every user takes its cached Sample. Both users run on the
// guest's swap thread inside FrameStats::OnSwap (android_pace::OnFrame -> Tick, then FrameStats::LogThermal), so no lock.
class Reader {
 public:
  const Sample& Read() {
    const auto now = std::chrono::steady_clock::now();
    if (now < next_) return last_;
    next_ = now + std::chrono::seconds(1);
    if (!loaded_) {
      loaded_ = true;
      Load();
    }
    last_.headroom = manager_ && get_headroom_ ? get_headroom_(manager_, 0) : std::nanf("");
    last_.has_status = manager_ && get_status_;
    last_.status = last_.has_status ? get_status_(manager_) : -1;
    if (!std::isnan(last_.headroom)) g_headroom.store(last_.headroom, std::memory_order_relaxed);
    ++readings_;
    return last_;
  }

  // The heat hold (--wwe2k14_android_thermal): once per guest frame; judges each new reading.
  void Tick() {
    if (state_ == State::kOff) return;
    if (state_ == State::kUnset) {
      state_ = REXCVAR_GET(wwe2k14_android_thermal) ? State::kOn : State::kOff;
      if (state_ == State::kOff) return;
    }
    const Sample s = Read();
    // Every reading is judged once, also one that FrameStats::LogThermal's Read() took (its summary runs after this Tick in
    // the same OnSwap, so a second boundary that falls between the two is read there, and this Tick judges it next frame).
    if (readings_ == judged_) return;
    judged_ = readings_;
    if (!manager_ || (!get_headroom_ && !get_status_)) {
      state_ = State::kOff;
      REXLOG_INFO("[pace][thermal] heat hold off: no thermal manager, headroom or status call");
      return;
    }
    if (std::isnan(s.headroom)) {
      if (!nan_logged_) {
        nan_logged_ = true;
        REXLOG_INFO("[pace][thermal] no headroom reading yet (the system returned NaN)");
      }
    } else {
      ++reads_;
      max_ = std::max(max_, s.headroom);
      if (reads_ % 5 == 1) {
        REXLOG_INFO("[pace][thermal] headroom {:.2f} (max so far {:.2f}, {} reads, hot={})", s.headroom, max_, reads_,
                    hold_.hot() ? "yes" : "no");
      }
    }
    const Hold::Step step = hold_.Feed(s);
    if (step.source_changed) LogSource(s);
    if (step.hot_changed) Tell(s);
  }

 private:
  enum class State { kUnset, kOn, kOff };

  using AcquireFn = void* (*)();
  using HeadroomFn = float (*)(void*, int);
  using StatusFn = int (*)(void*);

  void Load() {
#if defined(__ANDROID__)
    void* lib = dlopen("libandroid.so", RTLD_NOW);
    auto acquire = lib ? reinterpret_cast<AcquireFn>(dlsym(lib, "AThermal_acquireManager")) : nullptr;
    get_headroom_ = lib ? reinterpret_cast<HeadroomFn>(dlsym(lib, "AThermal_getThermalHeadroom")) : nullptr;
    get_status_ = lib ? reinterpret_cast<StatusFn>(dlsym(lib, "AThermal_getCurrentThermalStatus")) : nullptr;
    if (acquire && (get_headroom_ || get_status_)) manager_ = acquire();
    REXLOG_INFO(
        "[pace][thermal] thermal API: AThermal_acquireManager {}, AThermal_getThermalHeadroom {}, "
        "AThermal_getCurrentThermalStatus {}, manager {}",
        acquire ? "found" : "missing", get_headroom_ ? "found" : "missing", get_status_ ? "found" : "missing",
        manager_ ? "yes" : "no");
#else
    REXLOG_INFO("[pace][thermal] --wwe2k14_android_thermal ignored: not Android");
#endif
  }

  // Once per change of the signal that drives the hold (android_thermal_hold.h Hold::Feed).
  void LogSource(const Sample& s) {
    switch (hold_.source()) {
      case Source::kHeadroom:
        REXLOG_INFO("[pace][thermal] heat hold driven by the headroom: hot above {:.2f} for {} s, cool under {:.2f}", Hold::kHot,
                    Hold::kHotSeconds, Hold::kCool);
        break;
      case Source::kStatus:
        REXLOG_INFO(
            "[pace][thermal] heat hold driven by the thermal status (headroom NaN for the first {} readings): hot at status {} "
            "(moderate) or above for {} s, cool below it; status now {}",
            Hold::kNanReadings, Hold::kHotStatus, Hold::kHotSeconds, s.status);
        break;
      case Source::kNone:
        REXLOG_INFO("[pace][thermal] heat hold off: headroom NaN for the first {} readings and no thermal status ({})",
                    Hold::kNanReadings, s.has_status ? "the status call returned an error" : "no status call");
        break;
      case Source::kWaiting:
        break;
    }
  }

  // The hold turned hot or cool: say on which signal, tell dynamic resolution.
  void Tell(const Sample& s) {
    const bool hot = hold_.hot();
    if (hold_.source() == Source::kHeadroom) {
      if (hot) {
        REXLOG_INFO("[pace][thermal] hot: headroom above {:.2f} for {} s", Hold::kHot, Hold::kHotSeconds);
      } else {
        REXLOG_INFO("[pace][thermal] cool again: headroom {:.2f}", s.headroom);
      }
    } else if (hot) {
      REXLOG_INFO("[pace][thermal] hot: thermal status {} (moderate or above) for {} s", s.status, Hold::kHotSeconds);
    } else {
      REXLOG_INFO("[pace][thermal] cool again: thermal status {}", s.status);
    }
    dynres::g_controller.OnThermal(hot, s.headroom);
  }

  State state_ = State::kUnset;
  bool loaded_ = false;
  void* manager_ = nullptr;
  HeadroomFn get_headroom_ = nullptr;
  StatusFn get_status_ = nullptr;
  std::chrono::steady_clock::time_point next_{};
  Sample last_{};
  uint64_t readings_ = 0, judged_ = 0;  // readings taken by Read(); the last one Tick() fed to the hold
  Hold hold_;
  bool nan_logged_ = false;
  uint32_t reads_ = 0;
  float max_ = 0.0f;
};

inline Reader g_reader;

}  // namespace wwe2k14::android_thermal
