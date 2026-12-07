// S115 MATCHSPLIT (docs\research\s115\MATCHSPLIT.md): the scene host's frame split, rung 1 of the ladder. rdr_host builds and records frame N+1 (rf::BuildFrame +
// FrontEnd::Record into a FrameBuilder) while the record stage (thread rdr_record, renderer_adapter\stage_split.h RecordStage) runs frame N's Renderer::RenderFrame (the
// Vulkan recording, the submit, the present). A match frame then costs max(build + record, render) instead of their sum (report #559: 3.4 + 8.0 + 6.4 ms serial on a
// 1.2-1.5 GHz phone core). Frames reach the GPU in the order they were built (one stage thread, FIFO); the frame handed over is the frame rendered (FrameHash, the proof).
//
// What stays on rdr_host: everything that reads the renderer's result or touches render-thread-only renderer state (read-backs, shots, scene copies, record saves, the
// portrait, the tween, the TWEENPLANES log, a held start, the precompile boot, the ImGui overlay's new textures). Such a frame runs exactly as before on rdr_host after the
// stage is drained (Decide's reason, counted). Placement: nothing is pinned; the scheduler places rdr_record as it places rdr_host (Rung: any device with 4 or more
// cores, whatever its clusters). Std only + the renderer's api.h (the rig and the unit build it).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <map>
#include <string>
#include <thread>

#include "../renderer/api.h"

namespace wwe2k14::scene_host::host_split {

// ---- the ladder's rung for this device ---------------------------------------------------------------------------------------------------------------------------------
// total = logical cores; fast = cores faster than the slowest cluster (cpufreq cpuinfo_max_freq; the same rule as android_perf_hint.h ReadClusters' big mask), or
// every core when they are alike / unknown: logged (RungLine), not a condition. The landed rungs: 0 = the one-thread frame, 1 = the render stage on its own thread.
// S115 MATCHSPLIT review: every core counts. The split adds no CPU work (the same build, record and render, on two threads) and is never pinned (C65STALL: the
// hint session pins nothing, EAS floats rdr_host over all 8 cores of a 2+6 phone, and under heat its A76s run below its A55s); its critical path
// max(build + record, render) beats the serial sum unless the render's core is ~2.8x slower than the host's (#559: 17.8 / 6.4 ms). A cluster clock rule
// refused the 2+6 phones whose six "slow" cores are big ones (Snapdragon 8 Elite: 6 x 3.53 + 2 x 4.32 GHz, android_perf_hint.h's own note).
struct Cores {
  unsigned total = 0, fast = 0;
  bool clusters = false;   // the cores are of more than one top clock
};
constexpr int kMaxRung = 1;
inline int Rung(const Cores& c) {
  if (c.total < 4) return 0;   // the game's own threads need the cores there
  return kMaxRung;
}
// S115 (main session, after MATCHSPLIT's review): the cores the device HAS, from a Linux CPU list ("0-7", "0-3,4-7", "0-3,6"): the count, 0 for an empty or
// unreadable list. std::thread::hardware_concurrency() counts the cores ONLINE at the moment of the call (libc++: sysconf(_SC_NPROCESSORS_ONLN)), and phones park
// cores when idle or hot, so a start with cores parked read low and could skip the split for the whole run.
inline unsigned CountCpuList(const char* text) {
  unsigned count = 0;
  const char* p = text;
  while (p && *p) {
    while (*p == ',' || *p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') ++p;
    if (*p < '0' || *p > '9') break;
    char* end = nullptr;
    const unsigned long a = std::strtoul(p, &end, 10);
    unsigned long b = a;
    p = end;
    if (*p == '-') {
      b = std::strtoul(p + 1, &end, 10);
      if (end == p + 1 || b < a) return 0;   // a damaged range: not a count
      p = end;
    }
    count += unsigned(b - a + 1);
    if (*p && *p != ',' && *p != '\n' && *p != '\r' && *p != ' ' && *p != '\t') return 0;
  }
  return count;
}
inline Cores ReadCores() {
  Cores c;
  c.total = std::max(1u, std::thread::hardware_concurrency());
#if !defined(_WIN32)
  for (const char* list : {"/sys/devices/system/cpu/possible", "/sys/devices/system/cpu/present"}) {
    if (FILE* f = std::fopen(list, "r")) {
      char text[128] = {};
      const size_t n = std::fread(text, 1, sizeof text - 1, f);
      std::fclose(f);
      text[n] = 0;
      if (const unsigned has = CountCpuList(text); has > 0) {
        c.total = std::max(c.total, std::min(has, 256u));
        break;
      }
    }
  }
#endif
  c.fast = c.total;
#if !defined(_WIN32)
  std::map<unsigned, unsigned> by_khz;   // top clock -> cores (a parked core may have no cpufreq node: left out, the log only)
  for (unsigned cpu = 0; cpu < c.total && cpu < 64; ++cpu) {
    char path[96];
    std::snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%u/cpufreq/cpuinfo_max_freq", cpu);
    unsigned khz = 0;
    if (FILE* f = std::fopen(path, "r")) {
      if (std::fscanf(f, "%u", &khz) != 1) khz = 0;
      std::fclose(f);
    }
    if (khz > 0) ++by_khz[khz];
  }
  if (by_khz.size() > 1 && by_khz.begin()->first > 0) {
    c.clusters = true;
    c.fast = c.total - by_khz.begin()->second;
  }
#endif
  return c;
}
inline std::string RungLine(const Cores& c, int rung) {
  char b[320];
  std::snprintf(b, sizeof b, "[host][split] rung %d of %d on this device (%u cores, %u faster than the slowest cluster%s): %s", rung, kMaxRung, c.total, c.fast, c.clusters ? "" : ", all alike",
                rung >= 1 ? "the render stage (rdr_record) renders frame N while rdr_host builds N+1 whenever wwe2k14_rdr_host_split is on" : "the one-thread frame (fewer than 4 cores)");
  return b;
}

// ---- the per-frame decision -------------------------------------------------------------------------------------------------------------------------------------------------
enum Why : int { kSplit = -1, kOff = 0, kNoRung, kTween, kShots, kPortrait, kHeldStart, kPlaneLog, kPrecompile, kLate, kWhyCount };
inline const char* WhyName(int w) {
  static const char* const k[kWhyCount] = {"switch off", "no rung", "tween", "read-backs", "portrait", "held start", "planes log", "precompile", "late (overlay texture / read-back asked mid-frame)"};
  return w >= 0 && w < kWhyCount ? k[w] : "split";
}
struct Inputs {
  bool on = false;          // wwe2k14_rdr_host_split this frame
  int rung = 0;             // Rung(ReadCores()) at start
  bool tween = false;       // HostOptions::tween_wanted (two renders a tick, the previous tick's Frame kept)
  bool shots = false;       // a screenshot / scene copy / record save / cut watch is active, or a copy is in flight (PollDue)
  bool portrait = false;    // the Create a Superstar portrait is pending (it renders and waits on the GPU itself)
  bool held_start = false;  // a scene start is held (PublishStartDone must follow this frame's RenderFrame)
  bool plane_log = false;   // the TWEENPLANES log reads the renderer's last upload stats after each render
  bool precompile = false;  // the precompile boot (the store builds and flushes on this thread)
};
// Pure (tools\scene\host_split_unit.cpp). kSplit, or the reason the frame stays on rdr_host.
inline int Decide(const Inputs& in) {
  if (!in.on) return kOff;
  if (in.rung < 1) return kNoRung;
  if (in.tween) return kTween;
  if (in.precompile) return kPrecompile;
  if (in.shots) return kShots;
  if (in.portrait) return kPortrait;
  if (in.held_start) return kHeldStart;
  if (in.plane_log) return kPlaneLog;
  return kSplit;
}

// ---- the census (rdr_host only; one line with the [host][cpu] census) -----------------------------------------------------------------------------------------------------
struct Census {
  uint64_t split = 0, by[kWhyCount] = {};
  uint64_t mark_split = 0, mark_by[kWhyCount] = {};
  void Note(int why) {
    if (why == kSplit) ++split;
    else if (why >= 0 && why < kWhyCount) ++by[why];
  }
  std::string Line() {
    std::string b = "[host][split] last window: frames rendered on the record stage " + std::to_string((unsigned long long)(split - mark_split)) + ", on rdr_host ";
    uint64_t rest = 0;
    std::string why;
    for (int i = 0; i < kWhyCount; ++i)
      if (const uint64_t d = by[i] - mark_by[i]) rest += d, why += std::string(why.empty() ? "" : ", ") + WhyName(i) + " " + std::to_string((unsigned long long)d);
    b += std::to_string((unsigned long long)rest) + (why.empty() ? "" : " (" + why + ")");
    mark_split = split;
    std::copy(std::begin(by), std::end(by), std::begin(mark_by));
    return b;
  }
};

// ---- the proof's hash: what a Frame tells the renderer (its spans' bytes, in order), not where it lives -----------------------------------------------------------------
// upload_seal and direct_record are left out (the hand-over sets the seal; the direct-record serial is a renderer counter). Tests only (the seam's frame_hash).
inline uint64_t HashBytes(uint64_t h, const void* data, size_t n) {
  const auto* p = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
  return h;
}
template <class T>
inline uint64_t HashSpan(uint64_t h, const rdr::Span<T>& s) {
  h = HashBytes(h, &s.count, sizeof s.count);
  return s.count ? HashBytes(h, s.data, size_t(s.count) * sizeof(T)) : h;
}
inline uint64_t FrameHash(const rdr::Frame& f) {
  uint64_t h = 0xcbf29ce484222325ull;
  h = HashBytes(h, &f.tick, sizeof f.tick);
  h = HashSpan(h, f.ops), h = HashSpan(h, f.targets), h = HashSpan(h, f.clears), h = HashSpan(h, f.draws), h = HashSpan(h, f.copies), h = HashSpan(h, f.presents);
  h = HashSpan(h, f.computes), h = HashSpan(h, f.states), h = HashSpan(h, f.dynamics), h = HashSpan(h, f.samplers), h = HashSpan(h, f.texture_sets);
  h = HashSpan(h, f.blend_ranges), h = HashSpan(h, f.constants), h = HashSpan(h, f.geometry), h = HashSpan(h, f.prev_constants), h = HashSpan(h, f.draw_groups);
  const uint32_t flags = uint32_t(f.keep_contents) | uint32_t(f.out_bilinear) << 1 | uint32_t(f.present_fetch) << 2 | uint32_t(f.arena_overdraw) << 3 | uint32_t(f.half_transparents) << 4 | uint32_t(f.halfway) << 5;
  const uint32_t words[7] = {f.out_cap_h, f.arena_fragments, f.colour_cuts, f.tick_copy, flags, f.group_min_run, 0};
  return HashBytes(h, words, sizeof words);
}

}  // namespace wwe2k14::scene_host::host_split
