// S112 SCROLLFEEL: host unit for src\kinetic_scroll.h (the finger scroll's fling on the phone). 0 game runs, no phone.
//   pwsh -NoProfile -File tools\tests\kinetic_scroll_test.ps1
// Every check runs on the real Scroller, then on planted twins (a per-frame decay, no clamp at the ends, a Stop that does nothing, no
// "finger rested" rule, no speed cap): each twin must FAIL the check written for it, so a check that cannot see its fault fails the unit.
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "kinetic_scroll.h"

namespace {

int g_fail = 0, g_pass = 0;
void Expect(bool ok, const std::string& what) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL: %s\n", what.c_str());
}

struct Model {
  virtual ~Model() = default;
  virtual void SetDp(float dp) = 0;
  virtual void Down() = 0;
  virtual void Drag(double t, float y) = 0;
  virtual bool Release(double t, float pos) = 0;
  virtual void Stop() = 0;
  virtual bool Moving() const = 0;
  virtual float Step(double dt, float max) = 0;
};
struct Real : Model {
  kinetic::Scroller s;
  void SetDp(float dp) override { s.SetDp(dp); }
  void Down() override { s.Down(); }
  void Drag(double t, float y) override { s.Drag(t, y); }
  bool Release(double t, float pos) override { return s.Release(t, pos); }
  void Stop() override { s.Stop(); }
  bool Moving() const override { return s.Moving(); }
  float Step(double dt, float max) override { return s.Step(dt, max); }
};
// Twin 1: the usual hand-rolled momentum: velocity times a fixed factor every frame (fast at 120 Hz, slow at 60).
struct TwinPerFrame : Real {
  float p = 0, v = 0;
  bool on = false;
  bool Release(double t, float pos) override {
    Real::Release(t, pos);
    v = -s.ReleaseSpeed(), p = pos, on = std::fabs(v) > 1;
    return on;
  }
  void Stop() override { on = false; }
  bool Moving() const override { return on; }
  float Step(double dt, float max) override {
    p += v * float(dt), v *= 0.95f;
    if (std::fabs(v) < 5) on = false;
    if (p < 0) p = 0, on = false;
    if (p > max) p = max, on = false;
    return p;
  }
};
struct TwinNoClamp : Real {  // Twin 2: runs past the list's ends
  float Step(double dt, float) override { return Real::Step(dt, 1e9f); }
};
struct TwinNoStop : Real {  // Twin 3: a new touch does not stop it
  void Stop() override {}
  void Down() override {}
};
struct TwinNoRest : Real {  // Twin 4: a finger that rested before it lifted still throws
  double last = 0;
  void Drag(double t, float y) override { last = t, Real::Drag(t, y); }
  bool Release(double, float pos) override { return Real::Release(last, pos); }
};
struct TwinNoCap : Model {  // Twin 5: no 8000 dp/s cap (the same curve, any speed)
  Real r;
  float dp = 1;
  void SetDp(float d) override { dp = d, r.SetDp(d); }
  void Down() override { r.Down(); }
  void Drag(double t, float y) override { r.Drag(t, y); }
  bool Release(double t, float pos) override {
    // read the speed, then throw at the same speed through a Scroller whose dp is scaled so 8000 dp/s is never reached
    kinetic::Scroller probe = r.s;
    probe.Release(t, pos);
    const float speed = std::fabs(probe.ReleaseSpeed());
    const float scale = speed > kinetic::kMaxFlingDpS * dp ? speed / (kinetic::kMaxFlingDpS * dp) * 1.01f : 1.f;
    r.s.SetDp(dp * scale);
    return r.s.Release(t, pos);
  }
  void Stop() override { r.Stop(); }
  bool Moving() const override { return r.Moving(); }
  float Step(double dt, float max) override { return r.Step(dt, max); }
};

struct TwinEveryFrame : Real {  // Twin 6: every drawn frame counts as a finger movement, a still finger's frames included
  int k = 0;
  void Drag(double t, float y) override { Real::Drag(t, y + ((++k & 1) ? 1e-3f : 0.f)); }
};

constexpr float kDp = 3.5f;  // the Find X8 Ultra's density (560 dpi)

// A finger moving at `speed` units / s (negative = up) for 150 ms, sampled at `hz`, lifting one frame after its last sample.
double Throw(Model& m, float speed, double hz, double rest = 0) {
  m.SetDp(kDp);
  m.Down();
  double t = 10.0;
  float y = 2000;
  const int n = int(0.150 * hz);
  for (int i = 0; i <= n; ++i) m.Drag(t, y), t += 1 / hz, y += float(speed / hz);
  return t + rest;  // (t is already one frame past the last sample)
}
// Runs the fling to its end at `hz` frames a second; returns the place it rests.
float RunOut(Model& m, double hz, float max, std::vector<float>* path = nullptr) {
  float p = 0;
  for (int i = 0; i < int(10 * hz) && m.Moving(); ++i) {
    p = m.Step(1 / hz, max);
    if (path) path->push_back(p);
  }
  return p;
}

// ---- the checks; each returns true when the model behaves
bool FrameRateFree(Model& a, Model& b, Model& c) {  // the same throw rests at the same place at 60, 90 and 120 frames a second
  const float speed = -3000 * kDp / 3.5f * 2;
  Model* ms[3] = {&a, &b, &c};
  const double hz[3] = {60, 90, 120};
  float rest[3];
  for (int i = 0; i < 3; ++i) {
    const double t = Throw(*ms[i], speed, hz[i]);
    ms[i]->Release(t, 1000);
    rest[i] = RunOut(*ms[i], hz[i], 1e6f);
  }
  return std::fabs(rest[0] - rest[2]) < 1.0f && std::fabs(rest[1] - rest[2]) < 1.0f && rest[2] > 1000 + 100;
}
bool ClampsAtEnds(Model& m) {  // a throw toward an end stops exactly there
  double t = Throw(m, -6000, 120);
  m.Release(t, 450);
  bool ok = true;
  float p = 0;
  for (int i = 0; i < 1200 && m.Moving(); ++i) {
    p = m.Step(1 / 120.0, 500);
    ok = ok && p >= 0 && p <= 500;
  }
  ok = ok && p == 500 && !m.Moving();
  t = Throw(m, 6000, 120);
  m.Release(t, 30);
  for (int i = 0; i < 1200 && m.Moving(); ++i) {
    p = m.Step(1 / 120.0, 500);
    ok = ok && p >= 0 && p <= 500;
  }
  return ok && p == 0 && !m.Moving();
}
bool TouchStops(Model& m) {  // a new touch ends the fling where it is
  const double t = Throw(m, -5000, 120);
  if (!m.Release(t, 1000)) return false;
  for (int i = 0; i < 12; ++i) m.Step(1 / 120.0, 1e6f);
  m.Stop();
  bool ok = !m.Moving();
  const double t2 = Throw(m, -5000, 120);
  m.Release(t2, 1000);
  m.Step(1 / 120.0, 1e6f);
  m.Down();
  return ok && !m.Moving();
}
bool RestedThrowsNothing(Model& m) {  // still for 60 ms before lifting: no fling
  const double t = Throw(m, -5000, 120, 0.060);
  return !m.Release(t, 1000);
}
// The finger stops for 66 ms while frames go on being drawn (the launcher's settle frames, the viewer's every frame: each calls Drag
// with the same place), then lifts: no fling (the rest is counted from the last MOVEMENT, as Android counts it from the last motion event).
bool StoppedThrowsNothing(Model& m) {
  m.SetDp(kDp);
  m.Down();
  double t = 10.0;
  float y = 2000;
  for (int i = 0; i < 18; ++i) m.Drag(t, y), t += 1 / 120.0, y -= 5000 / 120.f;
  for (int i = 0; i < 8; ++i) m.Drag(t, y), t += 1 / 120.0;
  return !m.Release(t, 1000);
}
bool SpeedCapped(Model& m) {  // past 8000 dp/s the throw goes no further
  Real ref;
  double t = Throw(ref, -8000 * kDp, 120);
  ref.Release(t, 0);
  const float capped = RunOut(ref, 120, 1e9f);
  t = Throw(m, -16000 * kDp, 120);
  m.Release(t, 0);
  const float fast = RunOut(m, 120, 1e9f);
  return std::fabs(fast - capped) < 1.0f;
}

template <class T>
bool Run3(const std::function<bool(Model&, Model&, Model&)>& f) {
  T a, b, c;
  return f(a, b, c);
}

}  // namespace

int main() {
  // The curve itself: 0 at the start, 1 at the end, never back, steeper at first (an ease-out).
  {
    const auto& sp = kinetic::TheSpline();
    bool mono = true;
    for (int i = 1; i <= kinetic::Spline::kSamples; ++i) mono = mono && sp.pos[i] >= sp.pos[i - 1];
    Expect(sp.At(0) == 0 && sp.At(1) == 1, "spline ends at 0 and 1");
    Expect(mono, "spline never goes back");
    Expect(sp.At(0.1f) - sp.At(0) > 3 * (sp.At(1) - sp.At(0.9f)), "spline eases out (the first tenth covers far more than the last)");
  }
  // A throw: moves on after the finger lifts, the steps shrink (eases out), and the speed read is the finger's (60 and 120 Hz samples agree).
  {
    Real m;
    double t = Throw(m, -4000, 60);
    Expect(m.Release(t, 1000), "a fast throw flings");
    const float v60 = m.s.ReleaseSpeed();
    std::vector<float> path;
    const float rest = RunOut(m, 120, 1e6f, &path);
    Expect(rest > 1000 && std::fabs(rest - (1000 + m.s.Distance())) < 0.5f, "the fling covers its whole distance, in the thrown direction");
    bool shrinking = path.size() > 10;
    float prev = 1000, last_step = 1e9f;
    for (float q : path) shrinking = shrinking && (q - prev) <= last_step + 0.05f, last_step = q - prev, prev = q;
    Expect(shrinking, "each frame moves no more than the one before (ease-out)");
    Real m2;
    t = Throw(m2, -4000, 120);
    m2.Release(t, 1000);
    Expect(std::fabs(m2.s.ReleaseSpeed() - v60) < 0.01f * 4000 && std::fabs(v60 + 4000) < 0.01f * 4000,
           "the finger's speed reads the same from 60 and 120 Hz samples");
    Expect(m2.s.Duration() > 0.2 && m2.s.Duration() < 4, "a throw lasts a fraction of a second to a few seconds");
    Real slow;
    t = Throw(slow, -20 * kDp, 120);
    Expect(!slow.Release(t, 1000), "a slow lift (under 50 dp/s) does not fling");
  }

  struct Case {
    const char* name;
    std::function<bool()> real, twin;
  };
  const std::vector<Case> cases = {
      {"frame-rate free (60 / 90 / 120)", [] { return Run3<Real>(FrameRateFree); }, [] { return Run3<TwinPerFrame>(FrameRateFree); }},
      {"clamps at both ends", [] { Real m; return ClampsAtEnds(m); }, [] { TwinNoClamp m; return ClampsAtEnds(m); }},
      {"a new touch stops it", [] { Real m; return TouchStops(m); }, [] { TwinNoStop m; return TouchStops(m); }},
      {"a rested finger throws nothing", [] { Real m; return RestedThrowsNothing(m); }, [] { TwinNoRest m; return RestedThrowsNothing(m); }},
      {"a finger stopped while frames are drawn throws nothing", [] { Real m; return StoppedThrowsNothing(m); },
       [] { TwinEveryFrame m; return StoppedThrowsNothing(m); }},
      {"speed capped at 8000 dp/s", [] { Real m; return SpeedCapped(m); }, [] { TwinNoCap m; return SpeedCapped(m); }},
  };
  for (const Case& c : cases) {
    Expect(c.real(), std::string("real: ") + c.name);
    Expect(!c.twin(), std::string("planted twin caught: ") + c.name);
  }

  std::printf("kinetic_scroll_test: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
