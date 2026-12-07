#pragma once
// wwe2k14 - S115 C65STALL (docs\research\s115\C65STALL.md; GitHub #584, phone report 006: "audio is also cracking", and the players' AUDIO DESYNC
// reports). The pure part of the audio health line: no SDK, no game, no OS includes (the unit tools\tests\audio_health_unit.cpp drives it; the
// game side is src\audio_health.h, the phone report's section src\launcher_mobile\share_report.h).
//
// Why the numbers below are exact up to the queue (SDK src\audio\sdl\sdl_audio_driver.cpp SDLAudioDriver::SDLCallback / SubmitFrame, and
// src\audio\audio_system.cpp AudioSystem::WorkerThreadMain):
//   * the device pulls 256-sample frames at its own clock (48000 Hz on the phones so far: 187.5 frames a second); when no frame of the game is
//     queued it writes SILENCE for that frame and the stream keeps running (an underrun: a click or a gap; nothing of the game is dropped);
//   * a frame of the game is queued only when the device took one (the client semaphore is released per real frame taken), so the game's audio
//     clock (Wwise's sample count) advances by the frames it renders, never by wall time.
// So, from the first frame the game gave: silence inserted = frames the device asked (wall time x rate / samples) - frames the game gave + the
// frames queued now (0 .. audio_maxqframes). The line reports the running maximum of (asked - given): never above the true silence and at most
// one queue below it (the "+- the queue" of the line).
// The picture's side: the game advances ONE fixed step per frame with no catch-up (docs\systems\frame_pacing.md, "Each update advances a fixed
// step"), so a late frame puts the picture behind the wall clock; the music (a Wwise stream) keeps the device's clock minus its own silences.
// The two drifts are reported side by side; neither is ever re-synced by the game (no code of the game or of ours re-aligns a stream).
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace wwe2k14::audio_health {

// The threads of the audio chain (the 15-character names /proc/self/task/TID/comm shows): Wwise's mixer (the game's AK::EventManager, the one
// that renders the frames), Wwise's stream reader (AK::IOThread: the music and the entrance themes) and the SDK's Audio Worker (pumps the
// game's render callback each time the device took a frame). SDL's own device thread is SDL's: it sets its own priority.
inline constexpr const char* kAudioThreads[] = {"AK::EventManage", "AK::IOThread", "Audio Worker"};
inline constexpr int kAudioThreadCount = int(sizeof(kAudioThreads) / sizeof(kAudioThreads[0]));
// Android's THREAD_PRIORITY_AUDIO (-16), then URGENT_DISPLAY (-8) and DISPLAY (-4) where the phone refuses the first (the line says which held).
inline constexpr int kNiceTries[] = {-16, -8, -4};

// The audio thread `comm` names (a prefix match: the kernel cuts names at 15 characters), or -1.
inline int AudioThreadIndex(const char* comm) {
  if (!comm) return -1;
  for (int i = 0; i < kAudioThreadCount; ++i) {
    const size_t n = std::strlen(kAudioThreads[i]);
    if (std::strncmp(comm, kAudioThreads[i], n) == 0) return i;
  }
  return -1;
}

// The tap side (the SDK's Audio Worker, once per frame the game gave).
struct Meter {
  std::atomic<uint64_t> given{0};
  std::atomic<int64_t> first_ns{0};
  std::atomic<uint32_t> samples{0}, freq{0};
  void OnFrame(uint32_t frame_samples, uint32_t frequency, int64_t now_ns) {
    if (!frame_samples || !frequency || now_ns <= 0) return;
    int64_t zero = 0;
    first_ns.compare_exchange_strong(zero, now_ns, std::memory_order_relaxed);
    samples.store(frame_samples, std::memory_order_relaxed);
    freq.store(frequency, std::memory_order_relaxed);
    given.fetch_add(1, std::memory_order_relaxed);
  }
};

// One line's numbers.
struct Window {
  bool valid = false;
  double t_s = 0;                 // seconds since the reporter started (the swap thread's first call)
  double wall_s = 0, game_s = 0;  // this window: wall time, and the game time the frames stepped (frames x the game's step)
  uint64_t asked = 0, given = 0;  // this window: frames the device asked, frames the game gave
  double silence_ms = 0, silence_total_ms = 0;   // silence inserted: this window, since the first frame
  double drift_ms = 0, drift_total_ms = 0;       // the picture against the wall clock (+ = behind): this window, in all
  uint32_t queue_frames = 0;
  double frame_ms = 0;            // one audio frame's length (256 / 48000 s = 5.33 ms)
  // S115 C65STALL review: the app was out of front in this window. SDL pauses the device then (SDL_androidevents.c Android_OnPause ->
  // AAUDIO_PauseDevices while SDL_HINT_ANDROID_BLOCK_ON_PAUSE keeps its default, true): the device asks nothing, so the wall time is not frames
  // asked, and a parked or blocked guest steps nothing. The window's silence and drift are not counted (the totals keep their level).
  bool away = false;
};

// The swap-thread side: OnSwap once per guest frame with the game's step; Take every period.
struct Reporter {
  int64_t start_ns = 0, last_ns = 0;
  double game_ms = 0;             // the game time stepped since the last take
  double owed_prev = 0;           // frames the device had asked at the last take
  double owed_offset = 0;         // frames of wall time the device did not ask (the windows the app spent out of front)
  uint64_t given_prev = 0;
  double deficit_max = 0;         // the running max of (asked - given), frames
  double deficit_prev = 0;        // its value at the last take
  double drift_total_ms = 0;

  void OnSwap(double step_ms, int64_t now_ns) {
    if (start_ns == 0) start_ns = last_ns = now_ns;
    game_ms += step_ms;
  }
  bool Due(int64_t now_ns, int64_t period_ns) const { return start_ns != 0 && now_ns - last_ns >= period_ns; }
  // `away`: the app was out of front at some point since the last take (audio_health.h OnSwap; Window::away says why that matters).
  Window Take(const Meter& m, int64_t now_ns, uint32_t queue_frames, bool away = false) {
    Window w;
    w.away = away;
    w.t_s = double(now_ns - start_ns) / 1e9;
    w.wall_s = double(now_ns - last_ns) / 1e9;
    w.game_s = game_ms / 1000.0;
    w.drift_ms = away ? 0.0 : w.wall_s * 1000.0 - game_ms;
    drift_total_ms += w.drift_ms;
    w.drift_total_ms = drift_total_ms;
    w.queue_frames = queue_frames;
    last_ns = now_ns;
    game_ms = 0;
    const int64_t first = m.first_ns.load(std::memory_order_relaxed);
    const uint32_t samples = m.samples.load(std::memory_order_relaxed), freq = m.freq.load(std::memory_order_relaxed);
    if (first <= 0 || !samples || !freq || now_ns <= first) return w;   // no audio frame yet: no audio numbers (valid stays false)
    const double owed_wall = double(now_ns - first) / 1e9 * double(freq) / double(samples);
    const uint64_t given = m.given.load(std::memory_order_relaxed);
    // Out of front: (asked - given) is held at its level of the last take, so the paused device's wall time never reads as silence.
    if (away) owed_offset = std::max(owed_offset, owed_wall - double(given) - (owed_prev - double(given_prev)));
    const double owed = owed_wall - owed_offset;
    deficit_max = std::max(deficit_max, owed - double(given));
    w.frame_ms = 1000.0 * double(samples) / double(freq);
    w.asked = uint64_t(std::max(0.0, owed - owed_prev) + 0.5);
    w.given = given - std::min(given, given_prev);
    w.silence_total_ms = std::max(0.0, deficit_max) * w.frame_ms;
    w.silence_ms = std::max(0.0, deficit_max - std::max(0.0, deficit_prev)) * w.frame_ms;
    owed_prev = owed, given_prev = given, deficit_prev = deficit_max;
    w.valid = true;
    return w;
  }
};

inline constexpr const char* kLineKey = "[wwe2k14][audio] t=";
inline constexpr const char* kPrioKey = "[wwe2k14][audio] priority";
inline constexpr const char* kAwayText = "; the app was out of front: this window not counted";

inline std::string FormatLine(const Window& w) {
  char buf[512];
  std::snprintf(buf, sizeof buf,
                "%s%.0f s: the device asked %llu audio frames in %.1f s, the game gave %llu; silence inserted (underruns) %.0f ms this window, %.0f ms since the "
                "first frame (+- the queue, %u frames of %.2f ms); game time %.2f s in %.2f s of wall (picture %+.0f ms against the wall clock this window, %+.0f ms in all)%s",
                kLineKey, w.t_s, (unsigned long long)w.asked, w.wall_s, (unsigned long long)w.given, w.silence_ms, w.silence_total_ms, w.queue_frames, w.frame_ms, w.game_s,
                w.wall_s, w.drift_ms, w.drift_total_ms, w.away ? kAwayText : "");
  return buf;
}

// One line of a log -> its numbers (false: not an audio line). The report reads t, the two silences and the two drifts.
inline bool ParseLine(const std::string& line, Window& w) {
  const size_t at = line.find(kLineKey);
  if (at == std::string::npos) return false;
  unsigned long long asked = 0, given = 0;
  if (std::sscanf(line.c_str() + at + std::strlen(kLineKey),
                  "%lf s: the device asked %llu audio frames in %lf s, the game gave %llu; silence inserted (underruns) %lf ms this window, %lf ms since the first frame",
                  &w.t_s, &asked, &w.wall_s, &given, &w.silence_ms, &w.silence_total_ms) != 6)
    return false;
  w.asked = asked, w.given = given;
  if (const size_t p = line.find("(picture ", at); p != std::string::npos)
    std::sscanf(line.c_str() + p + 9, "%lf ms against the wall clock this window, %lf ms in all", &w.drift_ms, &w.drift_total_ms);
  w.away = line.find(kAwayText, at) != std::string::npos;
  w.valid = true;
  return true;
}

// The phone report's section (share_report.h Build): the silence and the drift over the run, and the audio threads' priority lines.
inline std::string Section(const std::vector<Window>& lines, const std::vector<std::string>& prio_notes) {
  std::string r = "\nAudio\n-----\n";
  char buf[512];
  if (lines.empty()) {
    r += "Audio health lines ([wwe2k14][audio] t=): not in this log\n";
  } else {
    const Window* worst = &lines.front();
    const Window* late = &lines.front();
    int with_silence = 0, away = 0;
    for (const Window& w : lines) {
      if (w.silence_ms > worst->silence_ms) worst = &w;
      if (w.drift_ms > late->drift_ms) late = &w;
      if (w.silence_ms >= 1.0) ++with_silence;
      away += w.away;
    }
    std::snprintf(buf, sizeof buf, "Silence inserted (the game's audio was late: clicks / gaps): %.0f ms over the run; %d of %d windows had some; worst t=%.0f s: %.0f ms\n",
                  lines.back().silence_total_ms, with_silence, int(lines.size()), worst->t_s, worst->silence_ms);
    r += buf;
    if (away) {
      std::snprintf(buf, sizeof buf, "Not counted: %d windows with the app out of front (Android pauses the audio device there)\n", away);
      r += buf;
    }
    std::snprintf(buf, sizeof buf, "Picture against the wall clock (late frames slow the game's own time; the music keeps the device's): %+.0f ms in all; worst t=%.0f s: %+.0f ms\n",
                  lines.back().drift_total_ms, late->t_s, late->drift_ms);
    r += buf;
  }
  if (prio_notes.empty()) r += "Audio thread priority lines: not in this log\n";
  for (const std::string& n : prio_notes) r += n + "\n";
  return r;
}

}  // namespace wwe2k14::audio_health
