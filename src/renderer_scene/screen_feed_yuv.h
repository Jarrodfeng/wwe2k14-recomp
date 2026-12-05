// The stage screens' live picture feed (S103 lane C2; docs\renderer\STAGE_LIVE_WRITERS.md section 2). Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// rf::c::ScreenFeed (rf_c.h) asks Planes(screen_key, seq) only when a kFxScreen row carries a serial the texture does not hold yet; this feed hands over the movie's DECODED PLANES as they are
// (S112 MOVIEYUV: the renderer turns them to RGBA on the GPU, rdr::Renderer::UpdateImageYuv / rdr_yuv_rgba.comp, with the game's own matrix). Where the planes are is the PlaneSource's business;
// this class owns no guest memory and no GPU object. Render thread only.
// CONTRACT of a PlaneSource (the live one is the next piece, STAGE_LIVE_WRITERS.md section 2): the planes it returns are a COPY taken at the decoder's display-set flush (video_tron.md: a flush means
// "these planes now hold a complete new frame"), never the live guest memory the decoder rewrites (no tearing); they stay valid until the next call. `content_id` names the decoded frame (the movie's
// slot and its frame counter): two screens showing the same movie frame return the same id, so the front end uploads and converts it ONCE (FrontEnd::UpdateScreens shares one image per id).
#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

#include "rf_c.h"
#include "yuv_rgba.h"

namespace rdr_scene::rf::c {

class PlaneSource {
 public:
  virtual ~PlaneSource() = default;
  // The planes shown on screen `screen_key` (800-809) for row serial `serial`, with `content_id` set to the decoded frame's id. false = not (yet) available.
  virtual bool Planes(uint32_t screen_key, uint32_t serial, YuvPlanes& out, uint64_t& content_id) = 0;
};

// S112 MOVIEYUV: planes the GPU pass can take: every plane present, none narrower than the picture, a size of 1..4096 (the screens' own limit, rf_c.h kMaxScreen).
inline bool PlanesUsable(const YuvPlanes& p) {
  const uint32_t cw = (p.w + 1) / 2;
  return p.y && p.cb && p.cr && p.w && p.h && p.w <= 4096 && p.h <= 4096 && p.y_pitch >= p.w && p.cb_pitch >= cw && p.cr_pitch >= cw && (!p.a || p.a_pitch >= p.w);
}

// S112 MOVIEYUV: a copy of the planes packed tight into `buf` (Y, Cb, Cr, then A when there is one); the returned planes point into `buf` (ApplyScreens keeps one per distinct frame of a batch).
inline YuvPlanes PackPlanes(const YuvPlanes& p, std::vector<uint8_t>& buf) {
  const uint32_t cw = (p.w + 1) / 2, ch = (p.h + 1) / 2;
  const size_t yb = size_t(p.w) * p.h, cb = size_t(cw) * ch;
  buf.resize(yb + 2 * cb + (p.a ? yb : 0));
  const auto rows = [](uint8_t* to, const uint8_t* from, uint32_t pitch, uint32_t w, uint32_t h) {
    for (uint32_t r = 0; r < h; ++r) std::memcpy(to + size_t(r) * w, from + size_t(r) * pitch, w);
  };
  YuvPlanes o;
  o.w = p.w, o.h = p.h;
  uint8_t* d = buf.data();
  rows(d, p.y, p.y_pitch, p.w, p.h), o.y = d, o.y_pitch = p.w;
  rows(d + yb, p.cb, p.cb_pitch, cw, ch), o.cb = d + yb, o.cb_pitch = cw;
  rows(d + yb + cb, p.cr, p.cr_pitch, cw, ch), o.cr = d + yb + cb, o.cr_pitch = cw;
  if (p.a) rows(d + yb + 2 * cb, p.a, p.a_pitch, p.w, p.h), o.a = d + yb + 2 * cb, o.a_pitch = p.w;
  return o;
}

// S112 MOVIEYUV: FNV-1a over the planes' visible bytes, from `h` (a feed with no content id: ApplyScreens names the frame by its bytes).
inline uint64_t HashPlanes(const YuvPlanes& p, uint64_t h) {
  const uint32_t cw = (p.w + 1) / 2, ch = (p.h + 1) / 2;
  const auto mix = [&h](const uint8_t* base, uint32_t pitch, uint32_t w, uint32_t rows) {
    for (uint32_t r = 0; r < rows; ++r)
      for (uint32_t x = 0; x < w; ++x) h = (h ^ base[size_t(r) * pitch + x]) * 1099511628211ull;
  };
  mix(p.y, p.y_pitch, p.w, p.h), mix(p.cb, p.cb_pitch, cw, ch), mix(p.cr, p.cr_pitch, cw, ch);
  if (p.a) mix(p.a, p.a_pitch, p.w, p.h);
  return h;
}

class YuvScreenFeed final : public ScreenFeed {
 public:
  explicit YuvScreenFeed(PlaneSource* src) : src_(src) {}
  using ScreenFeed::Picture;   // (the 5-argument form of the base)
  // S112 MOVIEYUV: no RGBA from this feed: nothing on the CPU converts a movie frame for the screens (the planes go to the GPU, Planes below).
  bool Picture(uint32_t, uint32_t, uint32_t&, uint32_t&, const uint8_t*&, uint64_t&) override { return false; }
  // The source's planes and content id, as they are (valid until the source's next call); refused when they are not PlanesUsable.
  bool Planes(uint32_t screen_key, uint32_t seq, YuvPlanes& out, uint64_t& content_id) override {
    YuvPlanes p;
    uint64_t id = 0;
    if (!src_ || !src_->Planes(screen_key, seq, p, id)) {
      no_planes_.fetch_add(1, std::memory_order_relaxed);
      return false;
    }
    if (!PlanesUsable(p)) {
      bad_planes_.fetch_add(1, std::memory_order_relaxed);
      return false;
    }
    out = p, content_id = id;
    handed_.fetch_add(1, std::memory_order_relaxed);
    return true;
  }
  uint64_t handed() const { return handed_.load(std::memory_order_relaxed); }
  uint64_t no_planes() const { return no_planes_.load(std::memory_order_relaxed); }
  uint64_t bad_planes() const { return bad_planes_.load(std::memory_order_relaxed); }

 private:
  PlaneSource* src_;
  std::atomic<uint64_t> handed_{0}, no_planes_{0}, bad_planes_{0};
};

}  // namespace rdr_scene::rf::c
