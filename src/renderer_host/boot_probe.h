// S114 MALIDIAG (docs\research\s114\MALIDIAG.md): the stream-free host's boot picture check and its band-aid. The pure rules are rdr::present_probe
// (src\renderer\present_probe.h); the copies are the renderer's (renderer.h ArmPresentProbe / TakePresentProbe). Host thread only (the one that calls RenderFrame).
//
// BAND-AID (named as one): when a check finds F fine but the present pass's output black, or the present failing, the host switches to the conservative present:
//   - wwe2k14_rdr_low_present_noclear=false (the cleared present pass): LIVE, from the next frame (RendererOptions::present_noclear is read by RecordPresent every frame);
//   - wwe2k14_rdr_dynamic_state=0 (every draw state baked): only from the NEXT LAUNCH (Device::Create decides what is set per draw, once): the flag file
//     present_probe.h kFlagFile is written in the phone's files folder and src\present_safe.h applies both switches at the next start.
// It never switches once a check of this run read a picture, nor in a run that started with the flag. The structural fix is the driver-specific cause the
// check's line names; this switch exists only until that cause is known.
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <functional>
#include <string>

#include "../renderer/present_probe.h"
#include "../renderer/renderer.h"

namespace wwe2k14::scene_host {

class BootProbe {
 public:
  // flag_path: where the next launch's flag is written ("" = never: the PC and the rigs); already_safe: this run started with the flag (present_safe.h).
  void Configure(const std::string& flag_path, bool already_safe) { flag_path_ = flag_path, already_safe_ = already_safe; }

  // Before the RenderFrame(s) of a presented frame. f_w x f_h = F (the present's source size), game_w x game_h = the centred 2D box's size inside it.
  void Before(rdr::Renderer& r, uint32_t f_w, uint32_t f_h, uint32_t game_w, uint32_t game_h) {
    // render-clock: ctl - the check's schedule (about 10 s after the first presented frame), never a picture value
    const auto now = std::chrono::steady_clock::now();
    if (frames_++ == 0) t0_ = now;
    if (armed_ >= 0 || !f_w || !f_h) return;
    const double seconds = std::chrono::duration<double>(now - t0_).count();
    const int due = schedule_.Due(frames_, seconds);
    if (due < 0) return;
    const uint32_t bw = std::min(f_w, game_w ? game_w : f_w), bh = std::min(f_h, game_h ? game_h : f_h);
    if (r.ArmPresentProbe(f_w / 2 - bw / 4, f_h / 2 - bh / 4)) armed_ = due, armed_frame_ = frames_, armed_seconds_ = seconds;   // (a quarter of the box up and left of the centre: inside the box)
  }

  // After them: a finished reading is logged (one line) and the band-aid applied.
  void After(rdr::Renderer& r, const std::function<void(const std::string&)>& log) {
    if (armed_ < 0) return;
    namespace pp = rdr::present_probe;
    pp::Reading reading;
    if (!r.TakePresentProbe(reading)) return;
    const int which = armed_;
    armed_ = -1;
    const pp::Result res = pp::Classify(reading);
    schedule_.Answered(which, frames_, res.verdict != pp::Verdict::NotShown);
    const pp::DeviceFacts facts = r.ProbeFacts();
    const std::string line = pp::Line(which, armed_frame_, armed_seconds_, reading, res, facts);
    log(line);
    if (!rule_.Note(res.verdict, already_safe_)) return;
    r.SetPresentNoClear(false);   // BAND-AID (live): the cleared present from the next frame
    bool wrote = false;
    if (!flag_path_.empty()) {   // BAND-AID (next launch): every draw state baked + the cleared present (present_safe.h)
      std::ofstream flag(flag_path_, std::ios::binary | std::ios::trunc);
      if (flag) flag << pp::FlagText(res, facts, line), wrote = bool(flag);
    }
    log(std::string("[host][present-safe] BAND-AID: ") + pp::VerdictWord(res.verdict) + ": the cleared present from now on (live; it was " + (facts.present_noclear ? "the no-clear present" : "already cleared") +
        "); every draw state baked from the next launch: " + (wrote ? std::string("flag written (") + flag_path_ + ")" : flag_path_.empty() ? std::string("no flag on this platform") : std::string("the flag could NOT be written (") + flag_path_ + ")"));
  }

 private:
  rdr::present_probe::Schedule schedule_;
  rdr::present_probe::SwitchRule rule_;
  std::string flag_path_;
  bool already_safe_ = false;
  uint64_t frames_ = 0, armed_frame_ = 0;
  double armed_seconds_ = 0;
  int armed_ = -1;   // the check armed and not answered yet (0 / 1), -1 none
  std::chrono::steady_clock::time_point t0_{};
};

}  // namespace wwe2k14::scene_host
