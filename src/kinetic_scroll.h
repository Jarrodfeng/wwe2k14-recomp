// S112 SCROLLFEEL: the finger scroll's momentum (fling) after the finger lifts, the one rule every finger-scrolled list on the phone uses
// (the phone launcher's page, the Arena Viewer's panels and the Superstar Importer's columns: src\kinetic_scroll_imgui.h wires it to Dear ImGui).
// Jarrod (2026-12-03): "In most apps, a browser for instance, if you rapidly scroll, it continues zooming down or up a little after your
// touch input ends, where as in our launcher it just stops".
//
// Pure maths, no ImGui / SDL (host unit: tools\tests\kinetic_scroll_test.cpp). The model is Android's own fling (android.widget.OverScroller's
// spline, AOSP defaults): the finger's speed over its last 100 ms (a least-squares line; a finger that rested 40 ms before it lifted
// throws nothing), clamped to 50 .. 8000 dp/s, gives a distance and a duration (scroll friction 0.015 on a 160 * dp "ppi"), and the
// position follows Android's ease-out curve over that time. Position is a function of the time since the release, so the motion is the
// same at 60, 90 or 120 frames a second. A new touch stops it; it stops at either end of the list (no overscroll bounce).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace kinetic {

// Android's fling curve: share of the fling's distance covered at a share of its duration (Scroller / OverScroller's SPLINE_POSITION,
// built the same way: 100 samples of a cubic with tensions 0.5 / 1.0 and inflexion 0.35, linear between samples).
struct Spline {
  static constexpr int kSamples = 100;
  std::array<float, kSamples + 1> pos{};
  Spline() {
    constexpr float kInflexion = 0.35f, kStartTension = 0.5f, kEndTension = 1.0f;
    constexpr float kP1 = kStartTension * kInflexion, kP2 = 1.0f - kEndTension * (1.0f - kInflexion);
    float x_min = 0;
    for (int i = 0; i < kSamples; ++i) {
      const float alpha = float(i) / kSamples;
      float x_max = 1, x = 0, coef = 0;
      for (int it = 0; it < 64; ++it) {
        x = x_min + (x_max - x_min) / 2;
        coef = 3 * x * (1 - x);
        const float tx = coef * ((1 - x) * kP1 + x * kP2) + x * x * x;
        if (std::fabs(tx - alpha) < 1e-5f) break;
        if (tx > alpha) x_max = x;
        else x_min = x;
      }
      pos[i] = coef * ((1 - x) * kStartTension + x) + x * x * x;
    }
    pos[kSamples] = 1;
  }
  float At(float t) const {  // t = time since the release / the fling's duration
    if (!(t > 0)) return 0;
    if (t >= 1) return 1;
    const int i = std::min(int(kSamples * t), kSamples - 1);
    const float t0 = float(i) / kSamples;
    return pos[i] + (t - t0) * kSamples * (pos[i + 1] - pos[i]);
  }
};
inline const Spline& TheSpline() {
  static const Spline s;
  return s;
}

// Android's defaults (ViewConfiguration / OverScroller), in dp.
constexpr float kMinFlingDpS = 50, kMaxFlingDpS = 8000;
constexpr float kScrollFriction = 0.015f;
constexpr double kTrackWindowS = 0.100;   // the speed is read over the finger's last 100 ms
constexpr double kRestedS = 0.040;        // a finger still for 40 ms before it lifted throws nothing

// One list's fling. Units are the list's scroll units (ImGui pixels); dp = those units per dp (the screen density).
class Scroller {
 public:
  void SetDp(float dp) { dp_ = dp > 0 ? dp : 1; }

  // A drag starts: forget the old finger samples, stop any fling.
  void Down() { n_ = 0, head_ = 0, moving_ = false; }
  // The finger is at height y (screen units, down = larger) at time t (seconds, any steady clock).
  // A frame drawn while the finger rests (the launcher's settle frames, the viewer's every frame) brings the same place again: that is
  // no movement and no sample (Android tracks motion events only), so a finger that stopped before it lifted reads as rested.
  void Drag(double t, float y) {
    if (n_) {
      Sample& newest = samples_[(head_ + kRing - 1) % kRing];
      if (y == newest.y) return;
      if (t <= newest.t) {  // the same moment again: keep the newest place
        newest.y = y;
        return;
      }
    }
    samples_[head_] = {t, y};
    head_ = (head_ + 1) % kRing;
    n_ = std::min(n_ + 1, kRing);
  }
  // The finger lifted at time t with the list at scroll position pos: a fast enough throw starts a fling. Returns true if it does.
  bool Release(double t, float pos) {
    moving_ = false;
    velocity_ = FingerSpeed(t);  // finger units / s, down = positive
    const float v = -velocity_;  // the list scrolls against the finger: a finger thrown up scrolls down the list
    const float speed = std::fabs(v);
    if (speed < kMinFlingDpS * dp_) return false;
    const float clamped = std::min(speed, kMaxFlingDpS * dp_);
    const double phys = 9.80665 * 39.37 * (160.0 * dp_) * 0.84;  // OverScroller's physical coefficient on a 160 * dp "ppi"
    const double decel = std::log(0.78) / std::log(0.9);
    const double l = std::log(0.35 * clamped / (kScrollFriction * phys));
    duration_ = std::exp(l / (decel - 1.0));                                 // seconds
    distance_ = float(kScrollFriction * phys * std::exp(decel / (decel - 1.0) * l));
    dir_ = v > 0 ? 1.f : -1.f;
    start_ = pos, elapsed_ = 0;
    moving_ = duration_ > 0 && distance_ > 0;
    return moving_;
  }
  // A new touch (or the page changed): the fling ends where it is.
  void Stop() { moving_ = false; }
  bool Moving() const { return moving_; }
  // Advance the fling by dt seconds; returns the new scroll position, kept inside 0 .. max (an end reached stops the fling).
  float Step(double dt, float max) {
    if (!moving_) return start_;
    elapsed_ += std::max(dt, 0.0);
    const float share = TheSpline().At(float(elapsed_ / duration_));
    float p = start_ + dir_ * distance_ * share;
    if (elapsed_ >= duration_) moving_ = false;
    const float hi = std::max(max, 0.f);
    if (p <= 0) p = 0, moving_ = false;
    else if (p >= hi) p = hi, moving_ = false;
    return p;
  }
  // For the unit and the log: the finger's speed the last Release read, and the fling it made.
  float ReleaseSpeed() const { return velocity_; }
  float Distance() const { return distance_; }
  double Duration() const { return duration_; }

 private:
  static constexpr int kRing = 32;
  struct Sample {
    double t = 0;
    float y = 0;
  };
  // Least-squares slope of the samples in the last kTrackWindowS before the newest one; 0 if the finger rested before t.
  float FingerSpeed(double t) const {
    if (n_ < 2) return 0;
    const Sample& last = samples_[(head_ + kRing - 1) % kRing];
    if (t - last.t > kRestedS) return 0;
    double st = 0, sy = 0, stt = 0, sty = 0;
    int k = 0;
    for (int i = 0; i < n_; ++i) {
      const Sample& s = samples_[(head_ + kRing - 1 - i) % kRing];
      if (last.t - s.t > kTrackWindowS) break;
      const double x = s.t - last.t;
      st += x, sy += s.y, stt += x * x, sty += x * s.y, ++k;
    }
    if (k < 2) return 0;
    const double den = k * stt - st * st;
    if (!(den > 1e-12)) return 0;
    return float((k * sty - st * sy) / den);
  }
  std::array<Sample, kRing> samples_{};
  int n_ = 0, head_ = 0;
  float dp_ = 1;
  bool moving_ = false;
  float velocity_ = 0, distance_ = 0, dir_ = 1, start_ = 0;
  double duration_ = 0, elapsed_ = 0;
};

}  // namespace kinetic
