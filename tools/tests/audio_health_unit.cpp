// S115 C65STALL: the audio health line's arithmetic (src/audio_health_core.h, the code src/audio_health.h and the phone report run) against a model of
// the SDK's audio pull (sdl_audio_driver.cpp SDLCallback: the device takes one 256-sample frame per step at 48 kHz, silence when none is queued;
// audio_system.cpp: the game renders a frame only into a free queue slot) on a virtual clock. Build + run: py -I tools\tests\audio_health_unit.py.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../../src/audio_health_core.h"

namespace ah = wwe2k14::audio_health;

static int g_fail = 0;
static void Check(bool ok, const char* name, const std::string& detail) {
  std::printf("%s  %-36s %s\n", ok ? "PASS" : "FAIL", name, detail.c_str());
  g_fail += !ok;
}

// The pull model: `stall_from` .. `stall_to` (ns) the game renders nothing (its mixer starved); the true silence is counted where the device found
// the queue empty. The reporter takes a window every 10 s; returns every window.
struct Pull {
  static constexpr uint32_t kSamples = 256, kFreq = 48000, kQueue = 8;
  ah::Meter meter;
  ah::Reporter rep;
  double true_silence_ms = 0;
  std::vector<ah::Window> lines;
  // S115 C65STALL review: `away_from` .. `away_to` the app is out of front: the device asks nothing (SDL paused it), the game gives nothing; the
  // reporter is told (`tell_away`, as audio_health.h OnSwap does from android_lifecycle) or not (the code before the review).
  int64_t away_from = -1, away_to = -1;
  bool tell_away = true;
  void Run(int64_t until_ns, int64_t stall_from, int64_t stall_to, double step_ms, double fps) {
    bool away_seen = false;
    const int64_t frame_ns = int64_t(1e9 * kSamples / kFreq);
    const int64_t swap_ns = int64_t(1e9 / fps);
    uint32_t queued = kQueue;
    for (uint32_t i = 0; i < kQueue; ++i) meter.OnFrame(kSamples, kFreq, 1);  // primed at t = 1 ns
    int64_t next_swap = 1;
    for (int64_t t = frame_ns; t <= until_ns; t += frame_ns) {
      const bool away = t >= away_from && t < away_to;
      away_seen = away_seen || away;
      while (next_swap <= t) {
        if (!away) {   // (a blocked guest swaps nothing while away: no OnSwap, no take)
          rep.OnSwap(step_ms, next_swap);
          if (rep.Due(next_swap, 10'000'000'000ll)) lines.push_back(rep.Take(meter, next_swap, kQueue, tell_away && away_seen)), away_seen = false;
        }
        next_swap += swap_ns;
      }
      if (away) continue;   // the paused device asks nothing; nothing is rendered
      if (queued) --queued;
      else true_silence_ms += 1000.0 * kSamples / kFreq;
      const bool stalled = t >= stall_from && t < stall_to;
      while (!stalled && queued < kQueue) meter.OnFrame(kSamples, kFreq, t), ++queued;   // the worker refills every free slot
    }
  }
};

int main() {
  const double frame_ms = 1000.0 * 256 / 48000;
  {  // a healthy run: no silence, no drift at 60 fps with the 60 fps step
    Pull p;
    p.Run(30'000'000'000ll, -1, -1, 1000.0 / 60.0, 60.0);
    const ah::Window& w = p.lines.back();
    Check(p.true_silence_ms == 0 && w.valid && w.silence_total_ms < frame_ms * 1.01, "audio.healthy_no_silence",
          "true " + std::to_string(p.true_silence_ms) + " ms, reported " + std::to_string(w.silence_total_ms) + " ms (want 0 .. one frame)");
    Check(std::fabs(w.drift_total_ms) < 40.0, "picture.on_time_no_drift", "drift " + std::to_string(w.drift_total_ms) + " ms (want ~0)");
    Check(w.asked >= 1870 && w.asked <= 1880 && w.given >= 1870 && w.given <= 1880, "audio.window_counts", "asked " + std::to_string(w.asked) + ", given " + std::to_string(w.given) + " (want ~1875 in 10 s)");
  }
  {  // a 250 ms starve of the mixer at 12 s: the device inserts ~250 - 43 ms of silence; the line reports it within one queue
    Pull p;
    // (S115 C65STALL review: 40 s, not 30: a 30 s run takes only 2 windows, and the check below read lines[2] past the vector's end)
    p.Run(40'000'000'000ll, 12'000'000'000ll, 12'250'000'000ll, 1000.0 / 60.0, 60.0);
    if (p.lines.size() < 3) {
      Check(false, "audio.silence_in_its_window", "only " + std::to_string(p.lines.size()) + " windows (want >= 3)");
      return 1;
    }
    const ah::Window& w = p.lines.back();
    const double q = 8 * frame_ms;
    Check(p.true_silence_ms > 150 && w.silence_total_ms <= p.true_silence_ms + 0.01 && w.silence_total_ms >= p.true_silence_ms - q - 0.01, "audio.starve_counted_within_queue",
          "true " + std::to_string(p.true_silence_ms) + " ms, reported " + std::to_string(w.silence_total_ms) + " ms (want true - " + std::to_string(q) + " .. true)");
    double before = 0;
    bool monotone = true;
    std::string totals;
    for (const ah::Window& x : p.lines) monotone = monotone && x.silence_total_ms + 1e-9 >= before, before = x.silence_total_ms, totals += " " + std::to_string(x.silence_total_ms);
    Check(monotone && p.lines[1].silence_ms > 150 && p.lines[2].silence_ms < 1.0, "audio.silence_in_its_window", "window 2 (10-20 s) " + std::to_string(p.lines[1].silence_ms) + " ms, window 3 " +
          std::to_string(p.lines[2].silence_ms) + " ms; total never falls when the queue refills (totals" + totals + ")");
  }
  {  // 54 fps with the 60 fps step: the picture falls ~1 s behind the wall clock in 10 s (the game's fixed step, no catch-up)
    Pull p;
    p.Run(20'000'000'000ll, -1, -1, 1000.0 / 60.0, 54.0);
    const ah::Window& w = p.lines.front();
    Check(w.drift_ms > 900 && w.drift_ms < 1100, "picture.late_frames_drift", "drift in 10 s at 54 fps: " + std::to_string(w.drift_ms) + " ms (want ~1000)");
  }
  {  // S115 C65STALL review: 30 s out of front (SDL pauses the device, the guest blocked) is not silence and not drift; the twin below is the code before the review
    Pull p;
    p.away_from = 12'000'000'000ll, p.away_to = 42'000'000'000ll;
    p.Run(70'000'000'000ll, -1, -1, 1000.0 / 60.0, 60.0);
    const ah::Window& w = p.lines.back();
    int away = 0;
    for (const ah::Window& x : p.lines) away += x.away;
    Check(p.true_silence_ms == 0 && w.silence_total_ms < frame_ms * 1.01 && std::fabs(w.drift_total_ms) < 40.0 && away >= 1, "audio.away_not_silence",
          "true " + std::to_string(p.true_silence_ms) + " ms, reported silence " + std::to_string(w.silence_total_ms) + " ms, drift " + std::to_string(w.drift_total_ms) +
              " ms, windows marked away " + std::to_string(away) + " (want 0 .. one frame, ~0, >= 1)");
    Pull twin;
    twin.away_from = 12'000'000'000ll, twin.away_to = 42'000'000'000ll, twin.tell_away = false;
    twin.Run(70'000'000'000ll, -1, -1, 1000.0 / 60.0, 60.0);
    Check(twin.lines.back().silence_total_ms > 20000.0, "audio.away_twin_bites",
          "untold, the 30 s away reads as " + std::to_string(twin.lines.back().silence_total_ms) + " ms of silence (want > 20000: the scenario is real)");
    const std::string line = ah::FormatLine(p.lines[1]);
    ah::Window r;
    Check(ah::ParseLine(line, r) && r.away == p.lines[1].away && p.lines[1].away && ah::Section(p.lines, {}).find("Not counted: ") != std::string::npos, "report.away_round_trip", line);
  }
  {  // the line round-trips through the report's parser
    Pull p;
    p.Run(30'000'000'000ll, 12'000'000'000ll, 12'250'000'000ll, 1000.0 / 60.0, 54.0);
    const ah::Window& w = p.lines.back();
    const std::string line = "[2026-12-07 17:19:25.664] [info] [core] [t17099] " + ah::FormatLine(w);
    ah::Window r;
    const bool ok = ah::ParseLine(line, r);
    Check(ok && std::fabs(r.silence_total_ms - std::round(w.silence_total_ms)) < 0.6 && std::fabs(r.drift_total_ms - std::round(w.drift_total_ms)) < 0.6 && r.asked == w.asked,
          "report.parse_round_trip", line);
    ah::Window junk;
    Check(!ah::ParseLine("[wwe2k14][frames] t=25 s, frames 1-2", junk), "report.parse_ignores_other_lines", "a frames line is not an audio line");
    std::vector<ah::Window> lines = {r};
    const std::string sec = ah::Section(lines, {"[wwe2k14][audio] priority: thread 'AK::EventManage' (17117) nice 0 -> -16 (Android's audio priority)"});
    Check(sec.find("Silence inserted") != std::string::npos && sec.find("priority: thread") != std::string::npos && ah::Section({}, {}).find("not in this log") != std::string::npos,
          "report.section", sec);
  }
  Check(ah::AudioThreadIndex("AK::EventManage") == 0 && ah::AudioThreadIndex("AK::IOThread") == 1 && ah::AudioThreadIndex("Audio Worker") == 2 &&
            ah::AudioThreadIndex("XThread9FEE0480") == -1 && ah::AudioThreadIndex("rdr_host") == -1 && ah::AudioThreadIndex(nullptr) == -1,
        "threads.names", "the three audio threads by their /proc comm names; the game's other threads are not");
  std::printf("%s\n", g_fail ? "FAIL" : "PASS");
  return g_fail ? 1 : 0;
}
