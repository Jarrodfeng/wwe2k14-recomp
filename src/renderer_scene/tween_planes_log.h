// S115 TWEENPLANES (docs\research\s115\TWEENPLANES.md; item (5) of docs\research\s115\TRON_TIMING.md "The 120 tween"): LOG ONLY, behind the dev switch
// --wwe2k14_timing_log (host_start.cpp BuildOptions stores it into g_on once, at the host's start). What each render of a drawn tick binds as a playing
// movie's display plane, read off the very Frame the renderer is handed, one line per render of a tick that bound one:
//   [wwe2k14][tween] planes tick J render R halfway H uploads I img B bytes: row SEQ set S flush F|- y IMG draws D; screen KEY shows N row N2 img IMG draws D; ...
// R = halfway (TickBlender::Blend of the tick's built frame, rendered Full, FIRST) / display (the tick's own frame, DisplayOnly) / single (the tween gate
// said no: one Full render) / plain (no tween). H = Frame::halfway. I / B = that render's own applied uploads (Renderer::LastUploadStats: every image
// upload the render applied, movie or not). The bindings are noted while the tick is BUILT:
//   row     a 2D movie row (SceneHost::PlaneOf, the 2D rows on F and the in-scene rows): its seq, the row's plane-set hint and flush stamp (- = the row
//           carries none), the Y plane image served;
//   screen  a stage screen showing a movie (rf_screens.cpp ApplyScreens): its key, the serial its texture shows, the serial of this tick's row, the
//           image its texture is bound to (FrontEnd::TextureImage).
// D = how many draws of THAT frame bind the image. A tick with no binding logs nothing. Notes and lines are made on the host thread (guarded anyway).
// Nothing here changes what is drawn. No game, no REX include: the rigs build it.
#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include "../renderer/api.h"

namespace rdr_scene::tween_planes {

inline std::atomic<bool> g_on{false};
inline bool On() { return g_on.load(std::memory_order_relaxed); }

struct Bind {
  bool screen = false;
  uint32_t who = 0;         // row: its seq; screen: its key (800..809)
  uint32_t a = 0, b = 0;    // row: plane-set hint, flush stamp; screen: the serial the texture shows, this tick's row serial
  bool has_flush = true;    // row: the row carries a flush stamp
  uint64_t image = 0;       // row: the Y plane image; screen: the image its texture is bound to
};

struct Notes {
  std::mutex mu;
  std::vector<Bind> binds;
};
inline Notes& State() {
  static Notes n;
  return n;
}

// The start of a tick's build (SceneHost::Handle, at fb.Begin): the last tick's notes are dropped.
inline void Begin() {
  if (!On()) return;
  Notes& n = State();
  std::lock_guard<std::mutex> lock(n.mu);
  n.binds.clear();
}

inline void Add(const Bind& b) {
  Notes& n = State();
  std::lock_guard<std::mutex> lock(n.mu);
  for (const Bind& x : n.binds)
    if (x.screen == b.screen && x.who == b.who && x.image == b.image) return;   // (a row's planes are asked once per slot and per pass; 805 is in both screen models)
  if (n.binds.size() < 32) n.binds.push_back(b);
}

inline void NoteRow(uint32_t seq, uint32_t plane_set, uint32_t flush_seq, bool has_flush, uint64_t y_image) {
  if (!On()) return;
  Bind b;
  b.who = seq, b.a = plane_set, b.b = flush_seq, b.has_flush = has_flush, b.image = y_image;
  Add(b);
}

inline void NoteScreen(uint32_t key, uint32_t serial_shown, uint32_t row_serial, uint64_t image) {
  if (!On()) return;
  Bind b;
  b.screen = true, b.who = key, b.a = serial_shown, b.b = row_serial, b.image = image;
  Add(b);
}

// How many draws of `f` bind `image` in any texture slot.
inline uint32_t DrawsBinding(const rdr::Frame& f, uint64_t image) {
  if (!image) return 0;
  uint32_t n = 0;
  for (uint32_t i = 0; i < f.draws.count; ++i) {
    const uint32_t t = f.draws[i].textures;
    if (t >= f.texture_sets.count) continue;
    for (int s = 0; s < rdr::kMaxTextures; ++s)
      if (uint64_t(f.texture_sets[t].slots[s].image) == image) {
        ++n;
        break;
      }
  }
  return n;
}

// The line for one render of tick `tick` ("" = the switch is off or the tick bound no movie plane).
inline std::string Line(uint64_t tick, const char* render, const rdr::Frame& f, uint32_t up_images, uint64_t up_bytes) {
  if (!On()) return {};
  Notes& n = State();
  std::lock_guard<std::mutex> lock(n.mu);
  if (n.binds.empty()) return {};
  char part[200];
  std::snprintf(part, sizeof part, "[wwe2k14][tween] planes tick %llu render %s halfway %d uploads %u img %llu bytes:", (unsigned long long)tick, render, f.halfway ? 1 : 0, up_images,
                (unsigned long long)up_bytes);
  std::string line = part;
  for (size_t i = 0; i < n.binds.size(); ++i) {
    const Bind& b = n.binds[i];
    const char* sep = i ? ";" : "";
    if (b.screen) {
      std::snprintf(part, sizeof part, "%s screen %u shows %u row %u img %llu draws %u", sep, b.who, b.a, b.b, (unsigned long long)b.image, DrawsBinding(f, b.image));
    } else if (b.has_flush) {
      std::snprintf(part, sizeof part, "%s row %u set %u flush %u y %llu draws %u", sep, b.who, b.a, b.b, (unsigned long long)b.image, DrawsBinding(f, b.image));
    } else {
      std::snprintf(part, sizeof part, "%s row %u set - flush - y %llu draws %u", sep, b.who, (unsigned long long)b.image, DrawsBinding(f, b.image));
    }
    line += part;
  }
  return line;
}

}  // namespace rdr_scene::tween_planes
