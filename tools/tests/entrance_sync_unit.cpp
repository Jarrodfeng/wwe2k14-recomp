// S115 ENTRSYNC: the drift check. Simulated entrances through the shipped rule (src/entrance_sync_core.h): a device with a fixed frame cost, paced as the
// game paces it (present interval 1 at the word 60, 2 at 30; a late frame flips when ready, our late-frame threshold 100), the game's step per update
// read from the block the rule's switch writes. Asserts the picture's drift behind the wall (the music and the tron) stays bounded.
// Build and run: py -I tools\tests\entrance_sync_unit.py
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/entrance_sync_core.h"

namespace es = wwe2k14::entrance_sync;

static int g_fail = 0;
static void Check(bool ok, const char* name, const std::string& detail) {
  std::printf("%s %s: %s\n", ok ? "PASS" : "FAIL", name, detail.c_str());
  if (!ok) ++g_fail;
}

// The game's block as the rule sees it: the word and the step fields (60 at the start; the switch writes kHalve30).
struct Block {
  uint32_t word = 60;
  float step_s = 1.0f / 60.0f;
  float tick = 1.0f;
  void Apply30() {
    for (const es::HalveWrite& w : es::kHalve30) {
      if (w.off == es::kOffWord) word = w.u;
      if (w.off == es::kOffStepS) step_s = w.f;
      if (w.off == es::kOffTick) tick = w.f;
    }
  }
};

struct Run {
  double end_drift = 0, max_drift = 0, switch_at_s = -1;
  bool switched = false;
  es::Start start = es::Start::kThirtyOwn;
};

// One scene of `seconds` wall time. cost_ms(i) = the device's time to make frame i. scaled = a step rate of ours holds the block (word not the own 60).
// jitter_ms (S115 ENTR30) = the hook's wake error on the game's render thread, uniform in +-jitter_ms: dt = the paced time + e(i) - e(i-1).
template <class Cost>
// held (S115 ENTR30 review) = frames between the halve call and the part's first update (the loading card our start wait holds up while our scene
// loads; 80 ms each here): the rule must not count them.
static Run Scene(es::Clock& c, bool lever, bool follow, double seconds, Cost cost_ms, bool scaled = false, double jitter_ms = 0.0,
                 unsigned seed = 1u, int held = 0) {
  Block b;
  const bool skip = es::OnStart(c, lever, follow);
  if (!skip) b.Apply30();  // the game's halve ran
  if (scaled) b.tick = 2.0f;  // e.g. step 30 keeping the word at 60 (step_rate.h keep_word)
  Run r;
  r.start = c.start;
  for (int i = 0; i < held; ++i) {
    if (es::OnFrame(c, 0.080, double(b.step_s), b.word == 60 && b.tick == 1.0f, follow)) {
      b.Apply30();
      r.switched = true;
      r.switch_at_s = 0.0;  // switched before the entrance started
    }
  }
  es::OnBegin(c);  // the part's first update: the entrance's own clock starts
  // The drift is summed HERE, independently of the rule's own clock (review: a reference fed from the rule's sums cannot catch a wrong sum).
  double wall = 0, picture = 0, max_drift = 0, e_prev = 0;
  for (int i = 0; wall < seconds; ++i) {
    const double vblank = b.word == 30 ? 1.0 / 30.0 : 1.0 / 60.0;
    double dt = std::fmax(vblank, cost_ms(i) / 1000.0);
    if (jitter_ms > 0.0) {
      seed = seed * 1664525u + 1013904223u;
      const double e = jitter_ms / 1000.0 * (double(seed >> 8) / double(1u << 24) * 2.0 - 1.0);
      dt += e - e_prev;
      e_prev = e;
    }
    wall += dt;
    picture += double(b.step_s);  // the game time of the update this frame shows (the block's step before any switch at its end)
    max_drift = std::fmax(max_drift, wall - picture);
    const bool own60 = b.word == 60 && b.tick == 1.0f;
    if (es::OnFrame(c, dt, double(b.step_s), own60, follow)) {
      b.Apply30();
      r.switched = true;
      r.switch_at_s = wall;
    }
  }
  r.end_drift = wall - picture;
  r.max_drift = max_drift;
  // The rule's own clock (the log lines' numbers) must agree with the simulation.
  if (std::fabs((c.wall_s - c.picture_s) - r.end_drift) > 1e-6 || std::fabs(c.max_drift_s - max_drift) > 1e-6) {
    std::printf("FAIL clock.agrees: rule %.6f / %.6f, simulation %.6f / %.6f\n", c.wall_s - c.picture_s, c.max_drift_s, r.end_drift, max_drift);
    ++g_fail;
  }
  es::OnEnd(c);
  return r;
}

static std::string Fmt(const Run& r) {
  char s[200];
  std::snprintf(s, sizeof s, "end drift %.3f s, most %.3f s, switched %d at %.2f s, start %d", r.end_drift, r.max_drift, int(r.switched), r.switch_at_s,
                int(r.start));
  return s;
}

int main() {
  // The halve's words: the listing's values (q branches sub_82BB6D50: 33.333332, 33, 0.033333335, 30, 0.5, 2, 30).
  {
    bool ok = true;
    uint32_t bits[7];
    for (int i = 0; i < 7; ++i) bits[i] = es::kHalve30[i].Bits();
    float f;
    std::memcpy(&f, &bits[0], 4);
    ok = ok && std::fabs(f - 33.333332f) < 1e-5f && es::kHalve30[0].off == 0x24;
    ok = ok && bits[1] == 33 && es::kHalve30[1].off == 0x28;
    std::memcpy(&f, &bits[2], 4);
    ok = ok && f == 1.0f / 30.0f && es::kHalve30[2].off == 0x1C;
    ok = ok && bits[3] == 30 && es::kHalve30[3].off == 0x08;
    std::memcpy(&f, &bits[4], 4);
    ok = ok && f == 0.5f && es::kHalve30[4].off == 0x40;
    std::memcpy(&f, &bits[5], 4);
    ok = ok && f == 2.0f && es::kHalve30[5].off == 0x3C;
    std::memcpy(&f, &bits[6], 4);
    ok = ok && f == 30.0f && es::kHalve30[6].off == 0x20;
    Check(ok, "halve.words", "the seven words and offsets of sub_82BB6D50's 60 -> 30 branch");
  }

  // Today (the rule off): a 54 fps phone, a 60 s entrance at our 60: the picture ends ~6 s behind the music and the tron.
  {
    es::Clock c;
    const Run r = Scene(c, true, false, 60.0, [](int) { return 1000.0 / 54.0; });
    Check(!r.switched && r.end_drift > 5.0 && r.end_drift < 7.0, "drift.today_54fps", Fmt(r) + " (want ~6 s: the report's desync)");
  }

  // The rule on: 45, 50, 54 fps phones. The first entrance switches to the game's 30 within the bound; the second starts at 30 and stays in sync.
  for (double fps : {45.0, 50.0, 54.0}) {
    es::Clock c;
    const double ms = 1000.0 / fps;
    const Run a = Scene(c, true, true, 60.0, [ms](int) { return ms; });
    const Run b = Scene(c, true, true, 60.0, [ms](int) { return ms; });
    char name[64];
    std::snprintf(name, sizeof name, "drift.bounded_%dfps", int(fps));
    Check(a.switched && a.end_drift <= 0.2 && a.switch_at_s < 3.0 && b.start == es::Start::kThirtyHeld && !b.switched && std::fabs(b.end_drift) < 0.01,
          name, "first " + Fmt(a) + " | second " + Fmt(b) + " (want: first switched, drift <= 0.2 s; second at 30 from the start, drift ~0)");
  }

  // A device near 30 (32 ms frames): switched within a few frames, at most the bound plus one frame's lateness behind; at 30 nothing more is lost.
  {
    es::Clock c;
    const Run r = Scene(c, true, true, 60.0, [](int) { return 32.0; });
    Check(r.switched && r.end_drift <= 0.12 && r.end_drift >= 0.1, "drift.near30", Fmt(r) + " (want switched, 0.10..0.12 s)");
  }

  // A device that holds 60 but for one 1 s load hitch: never switched (the hitch counts only the one vblank 30 would have absorbed). Its drift is the
  // hitch, which no rate could have prevented; the next scene starts at 60 again.
  {
    es::Clock c;
    const Run r = Scene(c, true, true, 60.0, [](int i) { return i == 600 ? 1000.0 : 12.0; });
    Check(!r.switched && r.start == es::Start::kSixty && r.end_drift > 0.95 && r.end_drift < 1.0, "hold60.hitch_no_switch",
          Fmt(r) + " (want no switch, the hitch's ~0.98 s)");
    const Run r2 = Scene(c, true, true, 10.0, [](int) { return 12.0; });
    Check(r2.start == es::Start::kSixty && std::fabs(r2.end_drift) < 0.01, "hold60.next_scene_60", Fmt(r2) + " (want 60 again, drift ~0)");
  }

  // A device that holds 60 (12 ms frames) but has 7 hitches of 50 ms after its first second (first-session pipeline builds): the drift passes 0.1 s, so
  // THIS scene switches, but its sustained rate is 60: no hold, the next scene starts at 60 again (the main session's decision, 2026-12-07).
  {
    es::Clock c;
    const Run r = Scene(c, true, true, 30.0, [](int i) { return (i >= 100 && i <= 280 && i % 30 == 10) ? 50.0 : 12.0; });
    const bool held = c.hold30;
    const Run r2 = Scene(c, true, true, 10.0, [](int) { return 12.0; });
    Check(r.switched && !held && r2.start == es::Start::kSixty && !r2.switched, "hitchy_fast.switch_no_hold",
          "first " + Fmt(r) + " | hold " + std::to_string(int(held)) + " | second " + Fmt(r2) + " (want: first switched, no hold, second at 60)");
  }

  // The slow phones learn the hold (the bounded cases above check the second scene starts at 30); the sustained rate is the device's.
  {
    es::Clock c;
    const Run r = Scene(c, true, true, 20.0, [](int) { return 1000.0 / 54.0; });
    Check(r.switched && c.hold30 && c.steady_fps_at_switch > 53.0 && c.steady_fps_at_switch < 55.0, "slow54.hold",
          Fmt(r) + " sustained " + std::to_string(c.steady_fps_at_switch) + " (want hold, ~54)");
  }

  // A device that misses one vblank every 40th frame (2.5 % lost: 1.5 s over a 60 s entrance at 60): switched once 0.1 s was lost, then in sync.
  {
    es::Clock c;
    const Run r = Scene(c, true, true, 60.0, [](int i) { return i % 40 == 0 ? 33.0 : 12.0; });
    Check(r.switched && r.end_drift <= 0.12, "late_frames.switch", Fmt(r) + " (want switched, drift <= 0.12 s)");
  }

  // Our lever off (FRAME RATE classic / 30): the game's 30 from the start; nothing switches; in sync on a 54 fps phone.
  {
    es::Clock c;
    const Run r = Scene(c, false, true, 60.0, [](int) { return 1000.0 / 54.0; });
    Check(r.start == es::Start::kThirtyOwn && !r.switched && std::fabs(r.end_drift) < 0.01, "lever_off.own30", Fmt(r));
  }

  // A step rate of ours holds the block (not the own 60): never written.
  {
    es::Clock c;
    const Run r = Scene(c, true, true, 20.0, [](int) { return 1000.0 / 54.0; }, true);
    Check(!r.switched, "scaled.never_written", Fmt(r));
  }

  // The rule off keeps the run at 60 for later scenes too (no hold learned).
  {
    es::Clock c;
    Scene(c, true, false, 20.0, [](int) { return 1000.0 / 45.0; });
    const Run r = Scene(c, true, false, 5.0, [](int) { return 1000.0 / 45.0; });
    Check(r.start == es::Start::kSixty && !c.hold30, "off.no_hold", Fmt(r));
  }

  // S115 ENTR30 (players, v0.5.4.1: "entrances now appear to be stuck on 30fps"): a device that holds 60, its frame times read on the game's render
  // thread with a wake error of +-1.5 ms (and +-6 ms: a bursty wake), over a 60 s entrance: never switched, drift ~0, the next scene at 60 again.
  // Planted twin: the v0.5.4.1 rule (only the late halves summed) switches both a few seconds in.
  for (double jit : {1.5, 6.0}) {
    es::Clock c;
    const Run r = Scene(c, true, true, 60.0, [](int) { return 12.0; }, false, jit, 7u);
    const Run r2 = Scene(c, true, true, 10.0, [](int) { return 12.0; }, false, jit, 11u);
    char name[64];
    std::snprintf(name, sizeof name, "hold60.jitter_%.1fms_no_switch", jit);
    Check(!r.switched && std::fabs(r.end_drift) < 0.02 && r2.start == es::Start::kSixty && !r2.switched, name,
          Fmt(r) + " | next " + Fmt(r2) + " (want: no switch, drift ~0, next scene at 60)");
  }
  // The same wake error does not hide a slow phone: 54 fps still switches early and holds.
  {
    es::Clock c;
    const Run r = Scene(c, true, true, 20.0, [](int) { return 1000.0 / 54.0; }, false, 1.5, 5u);
    Check(r.switched && c.hold30 && r.switch_at_s < 3.0 && r.end_drift <= 0.13, "slow54.jitter_switch_hold", Fmt(r) + " (want switched, held)");
  }

  // S115 ENTR30 review: the first entrance of a match load waits behind the loading card for our scene (src\scene_start_wait_hooks.h), its frames slow
  // with our loads (here 25 frames of 80 ms, 2 s). The entrance's own clock (its cues: the theme, the tron, the choreography) starts with its part, so
  // a device that holds 60 is not switched, and a slow phone still is, from its own frames. Planted twin: a rule that counts from the halve call switches
  // the 60 fps device before its entrance has started.
  {
    es::Clock c;
    const Run r = Scene(c, true, true, 30.0, [](int) { return 12.0; }, false, 1.5, 3u, 25);
    Check(!r.switched && r.start == es::Start::kSixty && std::fabs(r.end_drift) < 0.02 && c.frames_before == 25, "held_start.hold60_no_switch",
          Fmt(r) + " frames before the start " + std::to_string(c.frames_before) + " (want: no switch, drift ~0, 25 frames not counted)");
    es::Clock d;
    const Run s = Scene(d, true, true, 20.0, [](int) { return 1000.0 / 54.0; }, false, 0.0, 1u, 25);
    Check(s.switched && s.switch_at_s > 0.0 && s.switch_at_s < 3.0 && d.hold30, "held_start.slow54_switch_hold",
          Fmt(s) + " (want: switched from its own frames after the start, held)");
  }

  std::printf("%s: %d failed\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
