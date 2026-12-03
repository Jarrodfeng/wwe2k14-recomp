// wwe2k14 - S111 UIBOXREC: the drawn-box recorder's logic, std only (no game memory, no SDK): the box one call of the game's
// sprite position setter leaves in the drawn object, the flip, the 2D transform to the 1280 x 720 screen, and the per-frame table
// (record, swap, lookup, overflow). The game side (the hooks, the guest reads, the gate) is src\ui_box_recorder.h; the host unit is
// tools\menus\ui_box_recorder_unit\ui_box_recorder_unit.cpp (tools\menus\ui_box_recorder_selftest.py). docs\research\s111\UIBOXREC.md.
//
// What the game leaves (the six position setters of the 2D element class, vtable 0x82004E48 slots +20 / +64 / +72 / +80 / +88 /
// +96 = sub_82BC8ED8 / sub_82BC8FF0 / sub_82BC9108 / sub_82BC9220 / sub_82BC9340 / sub_82BC9458): the mode +272 (0..5), the place
// +16 / +20 (the point it was given), and the box: one corner +224 / +228, the other +240 / +244, in layout units, the half size
// coming from the object's own slot +132 (a picture: its size x its scale / 2, sub_82BC9A28; a text: its measured string). The
// mode-3 setter (bottom centre) writes the same x to +224 and +240 (its far x is not kept): that box is completed symmetric about
// the place, as the drawn corners are (sub_82BCA190 mode 3, the pivot 0.5 of sub_82BC9B30).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <utility>

namespace wwe2k14::ui_box {

constexpr uint32_t kModeBottomCentre = 3;  // sub_82BC9220 (+272 = 3)
constexpr int kMaxDrawn = 1536;            // boxes kept per frame; more are counted as dropped
constexpr uint64_t kMaxAgeFrames = 2;      // a complete frame older than this is not answered (nothing drawn lately)
constexpr float kMaxExtent = 8192;         // a box wider / taller than this (layout units) is not believed

struct Box {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
  bool Contains(float x, float y) const { return set && x >= x0 && x < x1 && y >= y0 && y < y1; }
  void Add(const Box& b) {  // the union (a leaf whose draw places more than one object)
    if (!b.set) return;
    if (!set) {
      *this = b;
      return;
    }
    x0 = std::min(x0, b.x0), y0 = std::min(y0, b.y0), x1 = std::max(x1, b.x1), y1 = std::max(y1, b.y1);
  }
};

// The words one setter call left in the drawn object.
struct SetterWords {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // +224 / +228, +240 / +244
  float px = 0, py = 0;                  // +16 / +20
  uint32_t mode = 0;                     // +272
};

// The box (layout units, x0 < x1, y0 < y1) of one setter call; not set when it is empty, not finite or too large.
inline Box SetterBox(const SetterWords& w) {
  float x0 = w.x0, x1 = w.x1;
  if (w.mode == kModeBottomCentre) x1 = 2 * w.px - x0;
  Box b;
  b.x0 = std::min(x0, x1), b.x1 = std::max(x0, x1);
  b.y0 = std::min(w.y0, w.y1), b.y1 = std::max(w.y0, w.y1);
  b.set = std::isfinite(b.x0) && std::isfinite(b.x1) && std::isfinite(b.y0) && std::isfinite(b.y1) && b.x1 > b.x0 &&
          b.y1 > b.y0 && b.x1 - b.x0 < kMaxExtent && b.y1 - b.y0 < kMaxExtent;
  return b;
}

// A picture drawn flipped (sub_823C0740: a half turn about y (+84) moves the place by the width, about x (+80) by the height,
// then sub_82BC9CD8 turns the quad about the place): the box the setter kept, mirrored about the place on each flipped axis.
inline Box Mirror(Box b, bool flip_x, bool flip_y, float px, float py) {
  if (!b.set) return b;
  if (flip_x) b = Box{2 * px - b.x1, b.y0, 2 * px - b.x0, b.y1, true};
  if (flip_y) b = Box{b.x0, 2 * py - b.y1, b.x1, 2 * py - b.y0, true};
  return b;
}

// The global 2D transform [0x8392DD80] as the 2D clip applies it (sub_823C8B30): screen = (v + offset) x scale, the scale
// (+0 / +4) only while its word +16 is 1, the offset (+8 / +12) only while its word +24 is 1.
struct Transform {
  float sx = 1, sy = 1, ox = 0, oy = 0;
};
inline Transform TransformFrom(bool present, uint32_t scale_on, uint32_t offset_on, float s0, float s1, float o0, float o1) {
  Transform t;
  if (!present) return t;
  if (scale_on == 1) t.sx = s0, t.sy = s1;
  if (offset_on == 1) t.ox = o0, t.oy = o1;
  return t;
}
inline Box ToScreen(const Box& b, const Transform& t) {
  if (!b.set) return b;
  Box r;
  const float ax = (b.x0 + t.ox) * t.sx, bx = (b.x1 + t.ox) * t.sx;
  const float ay = (b.y0 + t.oy) * t.sy, by = (b.y1 + t.oy) * t.sy;
  r.x0 = std::min(ax, bx), r.x1 = std::max(ax, bx), r.y0 = std::min(ay, by), r.y1 = std::max(ay, by);
  r.set = std::isfinite(r.x0) && std::isfinite(r.x1) && std::isfinite(r.y0) && std::isfinite(r.y1) && r.x1 > r.x0 && r.y1 > r.y0;
  return r;
}

// S114 RECORDER: the box of the points one vertex mapping left (n x / y pairs). The 2D objects' shared mapping (slot +140,
// sub_82BCAB78) maps each corner of a drawn quad by the object's matrix +96 (times its parent's at +160), then by the global 2D
// transform: the points are already in the 1280 x 720 screen, turn and scale applied. Not set when a point is not finite, or the
// box is empty or larger than kMaxExtent.
inline Box PointsBox(const float* xy, int n) {
  Box b;
  for (int i = 0; i < n; ++i) {
    const float x = xy[2 * i], y = xy[2 * i + 1];
    if (!std::isfinite(x) || !std::isfinite(y)) return Box{};
    if (!b.set) {
      b = Box{x, y, x, y, true};
      continue;
    }
    b.x0 = std::min(b.x0, x), b.y0 = std::min(b.y0, y), b.x1 = std::max(b.x1, x), b.y1 = std::max(b.y1, y);
  }
  b.set = b.set && b.x1 > b.x0 && b.y1 > b.y0 && b.x1 - b.x0 < kMaxExtent && b.y1 - b.y0 < kMaxExtent;
  return b;
}

// The screen box of one drawn element: a leaf of kinds 5..8 (`quads`) keeps the union of the quads its objects' draws mapped
// (already screen units: PointsBox); the other kinds the union of their setter boxes (layout units) through the 2D transform.
inline Box DrawnScreenBox(bool quads, const Box& setter_box, const Box& quad_box, const Transform& t) {
  return quads ? quad_box : ToScreen(setter_box, t);
}

// One drawn element: its layout (the draw's r3), its index in the layout's element array, the record keys of the outermost
// and the innermost record node being drawn (-1 when none), its item kind, and its box in the 1280 x 720 screen.
struct Drawn {
  uint32_t layout = 0;
  int32_t element = -1;
  int32_t record = -1, node = -1;
  uint32_t kind = 0;
  Box box;
  float offx = 0, offy = 0;  // the element's runtime offset (+120 / +124) when it was drawn (S111 FIXCOLOUR: the colour square)
};

struct Frame {
  uint64_t frame = 0;  // the guest frame (g_guest_frame) its draws ran in
  int count = 0;
  uint32_t dropped = 0;
  Drawn d[kMaxDrawn];
};

// Two frames: the one being built (game thread) and the last closed one. One lock for both sides.
struct Buffers {
  std::mutex m;
  Frame a, b;
  Frame* building = &a;
  Frame* closed = &b;
};

// The process's one table: the game side's hooks fill it (src\ui_box_recorder.h), the mouse families read it through Find / Hit
// (src\mouse_colour.h DrawnOrigin; it is included before the hooks' header, so the table lives here).
inline Buffers& G() {
  static Buffers b;
  return b;
}

// Game thread: one drawn element in guest frame `frame`. The first record of a later frame closes the frame being built (it
// becomes the closed one) and starts the new one. True when this call closed a frame.
inline bool Record(Buffers& B, uint64_t frame, const Drawn& d) {
  std::lock_guard<std::mutex> lock(B.m);
  bool closed = false;
  if (B.building->frame != frame) {
    if (B.building->count || B.building->dropped) {
      std::swap(B.building, B.closed);
      closed = true;
    }
    B.building->frame = frame, B.building->count = 0, B.building->dropped = 0;
  }
  Frame& f = *B.building;
  if (f.count < kMaxDrawn)
    f.d[f.count++] = d;
  else
    ++f.dropped;
  return closed;
}

// The newest COMPLETE frame at guest frame `now`: the one being built once the frame counter has moved past it (VdSwap ended
// it), else the closed one; null when there is none or it is older than kMaxAgeFrames. The caller holds B.m.
inline const Frame* Complete(const Buffers& B, uint64_t now) {
  const Frame* f = nullptr;
  if ((B.building->count || B.building->dropped) && B.building->frame < now)
    f = B.building;
  else if (B.closed->count || B.closed->dropped)
    f = B.closed;
  if (!f || f->frame + kMaxAgeFrames < now) return nullptr;
  return f;
}

// The nth draw (0 = the first) of element `element` of layout `layout` in frame f, under record `record` (-1 = any).
inline bool FindIn(const Frame& f, uint32_t layout, int32_t element, int nth, Drawn& out, int32_t record = -1) {
  for (int i = 0; i < f.count; ++i) {
    const Drawn& d = f.d[i];
    if (d.layout != layout || d.element != element || (record >= 0 && d.record != record)) continue;
    if (nth-- == 0) {
      out = d;
      return true;
    }
  }
  return false;
}
inline int CountIn(const Frame& f, uint32_t layout, int32_t element) {
  int n = 0;
  for (int i = 0; i < f.count; ++i) n += f.d[i].layout == layout && f.d[i].element == element;
  return n;
}
// The last-drawn (topmost) element of `layout` whose box holds the screen point (x, y).
inline bool HitIn(const Frame& f, uint32_t layout, float x, float y, Drawn& out) {
  for (int i = f.count - 1; i >= 0; --i)
    if (f.d[i].layout == layout && f.d[i].box.Contains(x, y)) {
      out = f.d[i];
      return true;
    }
  return false;
}

// Any thread: the lookups over the newest complete frame at guest frame `now`.
inline bool Find(Buffers& B, uint64_t now, uint32_t layout, int32_t element, int nth, Drawn& out, int32_t record = -1) {
  std::lock_guard<std::mutex> lock(B.m);
  const Frame* f = Complete(B, now);
  return f && FindIn(*f, layout, element, nth, out, record);
}
inline bool Hit(Buffers& B, uint64_t now, uint32_t layout, float x, float y, Drawn& out) {
  std::lock_guard<std::mutex> lock(B.m);
  const Frame* f = Complete(B, now);
  return f && HitIn(*f, layout, x, y, out);
}
// The closed frame's number, box count and dropped count (the log line).
inline void ClosedStats(Buffers& B, uint64_t& frame, int& count, uint32_t& dropped) {
  std::lock_guard<std::mutex> lock(B.m);
  frame = B.closed->frame, count = B.closed->count, dropped = B.closed->dropped;
}
inline bool FindClosed(Buffers& B, uint32_t layout, int32_t element, int nth, Drawn& out, int32_t record = -1) {
  std::lock_guard<std::mutex> lock(B.m);
  return FindIn(*B.closed, layout, element, nth, out, record);
}

}  // namespace wwe2k14::ui_box
