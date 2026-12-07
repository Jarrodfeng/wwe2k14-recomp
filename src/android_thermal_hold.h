#pragma once
// wwe2k14 - S115 HEADROOM: the heat hold's rules, apart from the system calls (src\android_thermal.h Reader feeds it one reading a
// second and logs what it says). Pure: no SDK, no Android; the unit is tools\android\cpu_semantics\thermal_hold_test.cpp
// (pwsh -NoProfile -File tools\android\cpu_semantics\run_thermal_hold_test.ps1).
//
// Which signal drives the hold:
// - the headroom (AThermal_getThermalHeadroom) as soon as it gives a number: hot when above kHot for kHotSeconds readings in a
//   row, cool again under kCool (the Session 93 / 95 rule, unchanged);
// - the thermal status (AThermal_getCurrentThermalStatus) when the headroom stayed NaN for the first kNanReadings readings
//   (report 025: a Xiaomi SM8250 on Android 14 gave NaN for the whole run while its status was readable): hot at kHotStatus
//   (moderate) or above for kHotSeconds readings in a row, cool again below it. A headroom number later takes over again.
// - none, when the headroom stayed NaN that long and the status cannot be read either (the hold is off; a status that later
//   reads hands it to the status).

#include <cmath>

namespace wwe2k14::android_thermal {

// One reading of the system (android_thermal.h Reader::Read). headroom NaN = no number; has_status false = no status call.
struct Sample {
  float headroom = std::nanf("");
  int status = -1;  // AThermalStatus: -1 error, 0 none, 1 light, 2 moderate, 3 severe, 4 critical, 5 emergency, 6 shutdown
  bool has_status = false;
};

enum class Source { kWaiting, kHeadroom, kStatus, kNone };

inline const char* SourceName(Source s) {
  switch (s) {
    case Source::kWaiting: return "waiting";
    case Source::kHeadroom: return "headroom";
    case Source::kStatus: return "status";
    case Source::kNone: return "none";
  }
  return "?";
}

class Hold {
 public:
  static constexpr float kHot = 0.85f, kCool = 0.75f;  // headroom (Session 93 / 95)
  static constexpr int kHotSeconds = 3;                 // readings in a row (one a second)
  static constexpr int kNanReadings = 10;               // headroom NaN this many readings from the start: the status drives the hold
  static constexpr int kHotStatus = 2;                  // ATHERMAL_STATUS_MODERATE (1.0 headroom = ATHERMAL_STATUS_SEVERE, 3)

  // What one reading changed; the caller logs it and tells dynamic resolution.
  struct Step {
    bool source_changed = false;  // source() is new
    bool hot_changed = false;     // hot() flipped
  };

  Step Feed(const Sample& s) {
    Step step;
    const bool status_ok = s.has_status && s.status >= 0;
    if (!std::isnan(s.headroom)) {
      if (source_ != Source::kHeadroom) {
        source_ = Source::kHeadroom;
        above_ = 0;
        step.source_changed = true;
      }
      Judge(s.headroom > kHot, s.headroom < kCool, step);
      return step;
    }
    // No headroom number this reading.
    switch (source_) {
      case Source::kHeadroom:
        return step;  // a gap between numbers: wait for the next one (as before S115)
      case Source::kWaiting:
        if (++nan_readings_ < kNanReadings) return step;
        source_ = status_ok ? Source::kStatus : Source::kNone;
        above_ = 0;
        step.source_changed = true;
        break;
      case Source::kNone:
        if (!status_ok) return step;
        source_ = Source::kStatus;
        above_ = 0;
        step.source_changed = true;
        break;
      case Source::kStatus:
        break;
    }
    if (source_ == Source::kStatus && status_ok) Judge(s.status >= kHotStatus, s.status < kHotStatus, step);
    return step;
  }

  Source source() const { return source_; }
  bool hot() const { return hot_; }

 private:
  void Judge(bool above_hot, bool below_cool, Step& step) {
    above_ = above_hot ? above_ + 1 : 0;
    if (!hot_ && above_ >= kHotSeconds) {
      hot_ = true;
      step.hot_changed = true;
    } else if (hot_ && below_cool) {
      hot_ = false;
      step.hot_changed = true;
    }
  }

  Source source_ = Source::kWaiting;
  int nan_readings_ = 0, above_ = 0;
  bool hot_ = false;
};

}  // namespace wwe2k14::android_thermal
