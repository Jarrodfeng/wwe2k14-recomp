// S114 MALIDIAG (docs\research\s114\MALIDIAG.md): the stream-free host's boot picture check and its band-aid. The pure rules are rdr::present_probe
// (src\renderer\present_probe.h); the copies are the renderer's (renderer.h ArmPresentProbe / TakePresentProbe). Host thread only (the one that calls RenderFrame).
//
// BAND-AID (named as one): when a check finds F fine but the present pass's output black, or the present failing, the host switches to the conservative present:
//   - wwe2k14_rdr_low_present_noclear=false (the cleared present pass): LIVE, from the next frame (RendererOptions::present_noclear is read by RecordPresent every frame);
//   - wwe2k14_rdr_dynamic_state=0 (every draw state baked): only from the NEXT LAUNCH (Device::Create decides what is set per draw, once): the flag file
//     present_probe.h kFlagFile is written in the phone's files folder and src\present_safe.h applies both switches at the next start.
// It never switches once a check of this run read a picture, nor in a run that started with the flag. The structural fix is the driver-specific cause the
// check's line names; this switch exists only until that cause is known.
// S114 MALIDIAG2: when to look is present_probe.h Looker (from presented frame 30, again every 30 until a reading decides, about 20 s at most), not frame 600 / 10 s;
// a look's F centre is compared through the display curve its present applied (SceneHost curve_, copied when the look is armed: Reading::curve).
#pragma once
#include <algorithm>
#include <array>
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

  // Before the RenderFrame(s) of a presented frame. f_w x f_h = F (the present's source size), game_w x game_h = the centred 2D box's size inside it;
  // picture = this frame puts a picture on F (2D rows or a 3D picture): a look is armed only on such a frame (present_probe.h Looker::Due);
  // curve = the display curve this frame's present applies (256 x RGBA8: SceneHost curve_, set earlier in the same Handle; null = the identity).
  void Before(rdr::Renderer& r, uint32_t f_w, uint32_t f_h, uint32_t game_w, uint32_t game_h, bool picture, const uint8_t* curve) {
    // render-clock: ctl - the looks' window (seconds after the first presented frame), never a picture value
    const auto now = std::chrono::steady_clock::now();
    if (frames_++ == 0) t0_ = now;
    seconds_ = std::chrono::duration<double>(now - t0_).count();
    if (armed_ || !f_w || !f_h || !looker_.Due(frames_, picture)) return;
    const uint32_t bw = std::min(f_w, game_w ? game_w : f_w), bh = std::min(f_h, game_h ? game_h : f_h);
    if (!r.ArmPresentProbe(f_w / 2 - bw / 4, f_h / 2 - bh / 4)) return;   // (a quarter of the box up and left of the centre: inside the box)
    armed_ = true, looker_.Armed(), armed_frame_ = frames_, armed_seconds_ = seconds_;
    armed_curve_set_ = curve != nullptr;   // the curve may change before the reading comes back (2 frames later): the look's own is kept
    if (curve) std::copy(curve, curve + armed_curve_.size(), armed_curve_.begin());
  }

  // After them: a finished reading goes to the Looker; its line is logged when the Looker says so, and the band-aid applied when it switches.
  void After(rdr::Renderer& r, const std::function<void(const std::string&)>& log) {
    if (!armed_) return;
    namespace pp = rdr::present_probe;
    pp::Reading reading;
    if (!r.TakePresentProbe(reading)) return;
    armed_ = false;
    reading.curve = armed_curve_set_ ? armed_curve_.data() : nullptr;
    const pp::Looker::Step step = looker_.Answer(reading, frames_, seconds_, already_safe_);
    const pp::DeviceFacts facts = r.ProbeFacts();
    const std::string line = pp::Line(step.tag, armed_frame_, armed_seconds_, reading, step.res, facts, step.status);
    if (step.log) log(line);
    if (!step.switch_now) return;
    r.SetPresentNoClear(false);   // BAND-AID (live): RecordPresent reads the lever at every present, so the next RenderFrame's present is the cleared one
    bool wrote = false;
    if (!flag_path_.empty()) {   // BAND-AID (next launch): every draw state baked + the cleared present (present_safe.h)
      std::ofstream flag(flag_path_, std::ios::binary | std::ios::trunc);
      if (flag) flag << pp::FlagText(step.res, facts, line), wrote = bool(flag);
    }
    log(std::string("[host][present-safe] BAND-AID: ") + pp::VerdictWord(step.res.verdict) + " at presented frame " + std::to_string((unsigned long long)armed_frame_) +
        ": the cleared present from the next frame (live; it was " + (facts.present_noclear ? "the no-clear present" : "already cleared") +
        "); the next launch's half (every draw state baked, with the cleared present): " +
        (wrote ? std::string("ARMED, flag written (") + flag_path_ + ")" : flag_path_.empty() ? std::string("not armed: no flag on this platform") : std::string("NOT armed: the flag could not be written (") + flag_path_ + ")"));
  }

 private:
  rdr::present_probe::Looker looker_;
  std::string flag_path_;
  bool already_safe_ = false;
  bool armed_ = false;   // a look armed and not answered yet (one at a time)
  bool armed_curve_set_ = false;               // the armed look's present applied a curve the game set (false: the identity)
  std::array<uint8_t, 1024> armed_curve_{};    // that curve (256 x RGBA8)
  uint64_t frames_ = 0, armed_frame_ = 0;
  double seconds_ = 0, armed_seconds_ = 0;
  std::chrono::steady_clock::time_point t0_{};
};

}  // namespace wwe2k14::scene_host
