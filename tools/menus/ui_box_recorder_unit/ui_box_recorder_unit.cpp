// S111 UIBOXREC: host unit for src\ui_box_recorder_core.h (the drawn-box recorder's logic) and one cross-check against
// src\mouse_layout.h LeafBox over a fake guest memory (the stubs of tools\menus\mouse_layout_unit).
//
// 1. The table: records of guest frame 10 are not answered while frame 10 is still being drawn, and are once the frame counter
//    has moved on; a half-built frame 11 is never read (frame 10 answers until frame 11 is complete); an element not drawn in
//    frame 11 has no box then; boxes are told apart by layout, by record, and by draw order (nth); a stale table answers
//    nothing; the topmost box wins a point; past kMaxDrawn records are counted as dropped, the first kMaxDrawn kept.
// 2. The box of one setter call: the six modes as the setters write them (sub_82BC8ED8 .. sub_82BC9458), the mode-3 far x, a
//    flipped picture, the 2D transform (scale on / offset on words).
// 3. Cross-check: a select-screen grid cell picture (anchor 4; the numbers are planted, not read from p13/7000) and the same
//    picture at anchors 0 (flipped in x) and 5: the box from the words the game's setter would leave (the place sub_823C0740
//    computes, the half size of sub_82BC9A28) equals mouse_layout::LeafBox for the same element and context.
// 4. The origin at runtime offset 0 (S111 FIXCOLOUR review): mouse_layout::LeafOrigin (the colour square's layout walk) equals
//    the origin the colour glue reads from the recorder's box (mouse_colour_field OriginFromDrawn) at anchors 0 and 4, and does
//    not move with the offset; the anchor-0 case is the editor layout's circle (MnLayHD p22/7000 element 420 "corsor01": a
//    5 x 5 flat rectangle at (20, 110), anchor 0, in group element 2551 at (60, 0); numbers planted from the offline decode).
// 5. Kinds 5..8 (S114 RECORDER): the box is the drawn quads (the points the 2D objects' vertex mapping sub_82BCAB78 leaves), not
//    the setter's: the Threads catalogue sign (CASI #966, kind 5, size 0 x 0) whose animation frame scales its object by 1.5; two
//    objects of one animation; a turned frame piece; a point not finite / four points at one place give no box; kinds 1..4 keep
//    the setter box.
// `--twin swap`: the lookup reads the frame being built (no complete-frame rule).  `--twin lookup`: the lookup ignores the
// layout.  `--twin anchor4`: the walk's origin only for a centred element (the rule FIXCOLOUR landed with).  `--twin kind5`: a
// kinds-5..8 leaf boxed by its setter calls (the recorder before S114 RECORDER). Each must make checks FAIL
// (tools\menus\ui_box_recorder_selftest.py).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include "mouse_colour_field.h"
#include "mouse_layout.h"
#include "ui_box_recorder_core.h"

namespace ub = wwe2k14::ui_box;
namespace ml = wwe2k14::mouse_layout;
using rex_stub::Mem;

static int g_fails = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++g_fails;
}
static bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }
static bool Same(const ub::Box& b, float x0, float y0, float x1, float y1) {
  return b.set && Near(b.x0, x0) && Near(b.y0, y0) && Near(b.x1, x1) && Near(b.y1, y1);
}

// ---- the twins: the same lookups with one rule broken
static std::string g_twin;
static const ub::Frame* CompleteTwin(const ub::Buffers& B, uint64_t now) {
  if (g_twin == "swap") return B.building->count ? B.building : nullptr;  // reads the frame being built
  return ub::Complete(B, now);
}
static bool FindInTwin(const ub::Frame& f, uint32_t layout, int32_t element, int nth, ub::Drawn& out, int32_t record) {
  if (g_twin != "lookup") return ub::FindIn(f, layout, element, nth, out, record);
  for (int i = 0; i < f.count; ++i)  // ignores the layout
    if (f.d[i].element == element && (record < 0 || f.d[i].record == record) && nth-- == 0) return out = f.d[i], true;
  return false;
}
static bool Lookup(ub::Buffers& B, uint64_t now, uint32_t layout, int32_t element, int nth, ub::Drawn& out, int32_t record = -1) {
  std::lock_guard<std::mutex> lock(B.m);
  const ub::Frame* f = CompleteTwin(B, now);
  return f && FindInTwin(*f, layout, element, nth, out, record);
}

static ub::Drawn D(uint32_t layout, int32_t element, int32_t record, float x0, float y0, float x1, float y1) {
  ub::Drawn d;
  d.layout = layout, d.element = element, d.record = record, d.node = record, d.kind = 3;
  d.box = ub::Box{x0, y0, x1, y1, true};
  return d;
}

static void TableChecks() {
  auto B = std::make_unique<ub::Buffers>();
  constexpr uint32_t L1 = 0x82100000, L2 = 0x82200000;
  ub::Drawn out;
  // frame 10: element 5 of L1 and of L2, element 7 of L1 twice (two records)
  ub::Record(*B, 10, D(L1, 5, 125, 100, 100, 140, 120));
  ub::Record(*B, 10, D(L2, 5, 3, 500, 300, 540, 320));
  ub::Record(*B, 10, D(L1, 7, 119, 10, 10, 20, 20));
  ub::Record(*B, 10, D(L1, 7, 120, 30, 10, 40, 20));
  Check(!Lookup(*B, 10, L1, 5, 0, out), "frame 10 is not answered while it is still being drawn (now = 10)");
  Check(Lookup(*B, 11, L1, 5, 0, out) && Same(out.box, 100, 100, 140, 120), "frame 10 answers once the counter moved on (now = 11)");
  Check(Lookup(*B, 11, L2, 5, 0, out) && Same(out.box, 500, 300, 540, 320), "the same element number in another layout is its own box");
  Check(Lookup(*B, 11, L1, 7, 1, out) && out.record == 120 && Same(out.box, 30, 10, 40, 20), "the second draw of an element is nth 1");
  Check(Lookup(*B, 11, L1, 7, 0, out, 120) && Same(out.box, 30, 10, 40, 20), "a record filter picks the draw under that record");
  Check(!Lookup(*B, 11, L1, 7, 2, out), "no third draw");
  // frame 11, half drawn: L1 element 5 moved; L2 not drawn (hidden)
  const bool closed = ub::Record(*B, 11, D(L1, 5, 125, 200, 100, 240, 120));
  Check(closed, "the first record of frame 11 closes frame 10");
  Check(Lookup(*B, 11, L1, 5, 0, out) && Same(out.box, 100, 100, 140, 120), "frame 10 still answers while frame 11 is being drawn");
  Check(Lookup(*B, 12, L1, 5, 0, out) && Same(out.box, 200, 100, 240, 120), "frame 11 answers once it is complete");
  Check(!Lookup(*B, 12, L2, 5, 0, out), "an element not drawn in frame 11 has no box");
  Check(!Lookup(*B, 20, L1, 5, 0, out), "a table older than kMaxAgeFrames answers nothing");
  {  // the topmost box wins a point
    ub::Record(*B, 30, D(L1, 1, 1, 0, 0, 100, 100));
    ub::Record(*B, 30, D(L1, 2, 1, 50, 50, 150, 150));
    std::lock_guard<std::mutex> lock(B->m);
    const ub::Frame* f = ub::Complete(*B, 31);
    Check(f && ub::HitIn(*f, L1, 60, 60, out) && out.element == 2, "the last-drawn box holding a point wins");
    Check(f && ub::HitIn(*f, L1, 10, 10, out) && out.element == 1, "a point only the first box holds gives it");
    Check(f && !ub::HitIn(*f, L2, 60, 60, out), "a point in another layout's table gives nothing");
  }
  // overflow
  for (int i = 0; i < ub::kMaxDrawn + 5; ++i) ub::Record(*B, 40, D(L1, i, 0, float(i), 0, float(i) + 1, 1));
  uint64_t frame = 0;
  int count = 0;
  uint32_t dropped = 0;
  ub::Record(*B, 41, D(L1, 0, 0, 0, 0, 1, 1));
  ub::ClosedStats(*B, frame, count, dropped);
  Check(frame == 40 && count == ub::kMaxDrawn && dropped == 5, "past kMaxDrawn the records are counted as dropped (5)");
  Check(ub::FindClosed(*B, L1, ub::kMaxDrawn - 1, 0, out) && !ub::FindClosed(*B, L1, ub::kMaxDrawn, 0, out),
        "the first kMaxDrawn records are kept, the rest are not");
}

// ---- the setter words of each mode, as the six setters write them from the place p and the half size h
static ub::SetterWords Words(uint32_t mode, float px, float py, float hx, float hy) {
  ub::SetterWords w;
  w.px = px, w.py = py, w.mode = mode;
  switch (mode) {
    case 0: w.x0 = px - hx, w.y0 = py - hy, w.x1 = px + hx, w.y1 = py + hy; break;          // sub_82BC8ED8
    case 1: w.x0 = px, w.y0 = py, w.x1 = px + 2 * hx, w.y1 = py + 2 * hy; break;            // sub_82BC8FF0
    case 2: w.x0 = px - 2 * hx, w.y0 = py, w.x1 = px, w.y1 = py + 2 * hy; break;            // sub_82BC9108
    case 3: w.x0 = px - hx, w.y0 = py - 2 * hy, w.x1 = px - hx, w.y1 = py; break;           // sub_82BC9220 (x1 = x0)
    case 4: w.x0 = px, w.y0 = py - 2 * hy, w.x1 = px + 2 * hx, w.y1 = py; break;            // sub_82BC9340
    case 5: w.x0 = px - 2 * hx, w.y0 = py - 2 * hy, w.x1 = px, w.y1 = py; break;            // sub_82BC9458
  }
  return w;
}

static void BoxChecks() {
  Check(Same(ub::SetterBox(Words(0, 100, 50, 10, 5)), 90, 45, 110, 55), "mode 0: centred on the place");
  Check(Same(ub::SetterBox(Words(1, 100, 50, 10, 5)), 100, 50, 120, 60), "mode 1: the place is the top-left corner");
  Check(Same(ub::SetterBox(Words(2, 100, 50, 10, 5)), 80, 50, 100, 60), "mode 2: the place is the top-right corner");
  Check(Same(ub::SetterBox(Words(3, 100, 50, 10, 5)), 90, 40, 110, 50), "mode 3: the far x the setter does not keep is completed about the place");
  Check(Same(ub::SetterBox(Words(4, 100, 50, 10, 5)), 100, 40, 120, 50), "mode 4: the place is the bottom-left corner");
  Check(Same(ub::SetterBox(Words(5, 100, 50, 10, 5)), 80, 40, 100, 50), "mode 5: the place is the bottom-right corner");
  Check(Same(ub::SetterBox(Words(0, 100, 50, -10, 5)), 90, 45, 110, 55), "a negative scale (the 180-degree bar art) gives the same box");
  Check(!ub::SetterBox(Words(0, 100, 50, 0, 5)).set, "a 0-wide box is not set");
  Check(!ub::SetterBox(Words(0, NAN, 50, 10, 5)).set, "a NaN box is not set");
  Check(Same(ub::Mirror(ub::Box{100, 50, 120, 60, true}, true, false, 100, 50), 80, 50, 100, 60), "a flip in x mirrors about the place x");
  Check(Same(ub::Mirror(ub::Box{100, 50, 120, 60, true}, false, true, 100, 50), 100, 40, 120, 50), "a flip in y mirrors about the place y");
  const ub::Transform hd = ub::TransformFrom(true, 1, 1, 2, 2, 0, 0);
  Check(Same(ub::ToScreen(ub::Box{10, 20, 30, 40, true}, hd), 20, 40, 60, 80), "the HD transform (scale 2, offset 0) doubles the box");
  const ub::Transform sd = ub::TransformFrom(true, 1, 1, 1.11f, 1.2189542f, -31.71f, 16.89f);
  Check(Same(ub::ToScreen(ub::Box{100, 100, 200, 200, true}, sd), (100 - 31.71f) * 1.11f, (100 + 16.89f) * 1.2189542f,
             (200 - 31.71f) * 1.11f, (200 + 16.89f) * 1.2189542f),
        "the SD transform: (v + offset) x scale");
  Check(Same(ub::ToScreen(ub::Box{10, 20, 30, 40, true}, ub::TransformFrom(true, 0, 0, 2, 2, 5, 5)), 10, 20, 30, 40),
        "scale / offset words not 1: the clip leaves the value as it is");
  Check(Same(ub::ToScreen(ub::Box{10, 20, 30, 40, true}, ub::TransformFrom(false, 1, 1, 2, 2, 0, 0)), 10, 20, 30, 40),
        "no transform object: the value as it is");
}

// ---- cross-check against mouse_layout::LeafBox over fake guest memory
static void PutWord(uint32_t a, uint32_t v) {
  uint8_t* p = Mem().bytes.data() + (a - Mem().heap.base);
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
}
static void PutFloat(uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  PutWord(a, v);
}
static void PutByte(uint32_t a, uint8_t v) { Mem().bytes[a - Mem().heap.base] = v; }

constexpr uint32_t kBase = 0x82000000, kSize = 0x00400000;
constexpr uint32_t kElem = 0x82100000, kItem = 0x82110000;

// A picture element: local (x, y), size w x h, scale s, runtime offset (ox, oy), anchor.
static void PutPicture(float x, float y, float w, float h, float s, float ox, float oy, uint8_t anchor) {
  PutFloat(kElem + ml::kElX, x), PutFloat(kElem + ml::kElY, y);
  PutFloat(kElem + ml::kElSx, s), PutFloat(kElem + ml::kElSy, s);
  PutFloat(kElem + ml::kElW, w), PutFloat(kElem + ml::kElH, h);
  PutFloat(kElem + ml::kElOffX, ox), PutFloat(kElem + ml::kElOffY, oy);
  PutFloat(kElem + ml::kElRunSx, 1), PutFloat(kElem + ml::kElRunSy, 1);
  PutByte(kElem + ml::kElAnchor, anchor);
  PutWord(kElem + ml::kElItem, kItem);
  PutWord(kItem + ml::kItemKind, ml::kKindPicture);
}

// The recorder's box for that picture in context c: the place sub_823C0740 computes (+4FC..+508, then the anchor block's half
// context size), the half size of slot +132 (sub_82BC9A28: size x scale / 2), the setter's words, the flip, the HD transform.
static ub::Box RecorderBox(const ml::Place& c, uint8_t anchor, bool flip_x) {
  const float px = c.x + ml::Float(kElem + ml::kElOffX) + ml::Float(kElem + ml::kElX) * c.sx;
  const float py = c.y + ml::Float(kElem + ml::kElOffY) + ml::Float(kElem + ml::kElY) * c.sy;
  const float w = ml::Float(kElem + ml::kElW) * ml::Float(kElem + ml::kElSx) * c.sx;
  const float h = ml::Float(kElem + ml::kElH) * ml::Float(kElem + ml::kElSy) * c.sy;
  const float cx = c.cw * c.sx * 0.5f, cy = c.ch * c.sy * 0.5f;
  ub::SetterWords wd;
  if (anchor == 4) wd = Words(0, px, py, w / 2, h / 2);
  if (anchor == 0) wd = Words(1, px - cx + (flip_x ? w : 0), py - cy, w / 2, h / 2);  // the flip moves the place by the width
  if (anchor == 5) wd = Words(3, px, py - cy, w / 2, h / 2);
  ub::Box b = ub::Mirror(ub::SetterBox(wd), flip_x, false, wd.px, wd.py);
  return ub::ToScreen(b, ub::TransformFrom(true, 1, 1, 2, 2, 0, 0));
}

static bool Equal(const ub::Box& a, const ml::Rect& r) {
  return a.set && r.set && Near(a.x0, r.x0) && Near(a.y0, r.y0) && Near(a.x1, r.x1) && Near(a.y1, r.y1);
}

static void LeafBoxChecks() {
  rex_stub::Memory& m = Mem();
  m.heap.base = kBase, m.heap.size = kSize;
  m.bytes.assign(kSize, 0);
  // The grid cell's context: record 125's place and its cell group (planted: place (320, 180), scale 0.75, no lent size).
  const ml::Place cells{320, 180, 0.75f, 0.75f, true};
  PutPicture(-120, -40, 48, 64, 1, 0, 0, 4);
  const ml::Rect lb = ml::LeafBox(cells, kElem);
  const ub::Box rb = RecorderBox(cells, 4, false);
  std::printf("     select cell: recorder (%.1f,%.1f)-(%.1f,%.1f) leafbox (%.1f,%.1f)-(%.1f,%.1f)\n", rb.x0, rb.y0, rb.x1, rb.y1, lb.x0,
              lb.y0, lb.x1, lb.y1);
  Check(Equal(rb, lb), "a select grid cell picture (anchor 4): the recorder's box is LeafBox's");
  // The same picture under an anchor-4 group (context size 200 x 100) at anchor 0, flipped in x, and at anchor 5.
  ml::Place g = cells;
  g.cw = 200, g.ch = 100;
  PutPicture(-120, -40, 48, 64, 1, 6, -3, 0);
  Check(Equal(RecorderBox(g, 0, true), ml::LeafBox(g, kElem)), "anchor 0 flipped in x in an anchor-4 group: the box does not move");
  PutPicture(-120, -40, 48, 64, 1, 6, -3, 5);
  Check(Equal(RecorderBox(g, 5, false), ml::LeafBox(g, kElem)), "anchor 5 (mode 3) in an anchor-4 group: the recorder's box is LeafBox's");
}

// The walk's origin as the colour glue takes it (the twin: only a centred element has one).
static bool WalkOrigin(const ml::Place& c, uint32_t e, float& ox, float& oy) {
  if (g_twin == "anchor4" && ml::Byte(e + ml::kElAnchor) != ml::kAnchorCentre) return false;
  return ml::LeafOrigin(c, e, ox, oy);
}
// The origin the glue reads from the recorder's box (src\mouse_colour.h DrawnOrigin).
static bool DrawnOriginOf(const ub::Box& b, uint32_t e, float& ox, float& oy) {
  return wwe2k14::mouse_colour_field::OriginFromDrawn(b.x0, b.y0, b.x1, b.y1, ml::Float(e + ml::kElOffX), ml::Float(e + ml::kElOffY),
                                                       ox, oy);
}

static void OriginChecks() {
  // The circle: context = group element 2551's place (60, 0), scale 1, no lent size (2551 is anchor 0); offset = values (60, 200).
  const ml::Place grp{60, 0, 1, 1, true};
  const float offx = 60 * 0.5294118f, offy = 200 * 0.24705882f;
  PutPicture(20, 110, 5, 5, 1, offx, offy, 0);
  float wx = 0, wy = 0, dx = 0, dy = 0;
  const bool walked = WalkOrigin(grp, kElem, wx, wy);
  const bool drawn = DrawnOriginOf(RecorderBox(grp, 0, false), kElem, dx, dy);
  std::printf("     circle origin: walk %d (%.2f, %.2f) drawn %d (%.2f, %.2f)\n", walked, wx, wy, drawn, dx, dy);
  Check(walked && Near(wx, 82.5f) && Near(wy, 112.5f), "an anchor-0 circle: the walk's origin is its offset-0 centre (82.5, 112.5)");
  Check(walked && drawn && Near(wx, dx) && Near(wy, dy), "an anchor-0 circle: the walk's origin is the drawn box's");
  PutPicture(20, 110, 5, 5, 1, 0, 0, 0);
  float zx = 0, zy = 0;
  Check(WalkOrigin(grp, kElem, zx, zy) && Near(zx, wx) && Near(zy, wy), "the walk's origin does not move with the offset");
  // A centred picture in a scaled context (the select cell's numbers) with an offset.
  const ml::Place cells{320, 180, 0.75f, 0.75f, true};
  PutPicture(-120, -40, 48, 64, 1, 7, -4, 4);
  Check(WalkOrigin(cells, kElem, wx, wy) && DrawnOriginOf(RecorderBox(cells, 4, false), kElem, dx, dy) && Near(wx, dx) && Near(wy, dy) &&
            Near(wx, 320 - 120 * 0.75f) && Near(wy, 180 - 40 * 0.75f),
        "an anchor-4 picture: the walk's origin is the drawn box's (the place at offset 0)");
}

// ---- S114 RECORDER: kinds 5..8, boxed by the quads their objects' draws map (the 2D objects' slot +140, sub_82BCAB78)
// The host copy of sub_82BCAB78 for one point: (x, y, 0, 1) times the object's matrix (four rows of four, the row-vector product
// of its slot +148; row 3 = the translation), then the 2D transform as the clip applies it ((v + offset) x scale).
static void MapPoint(const float m[16], const ub::Transform& t, float x, float y, float& ox, float& oy) {
  const float mx = x * m[0] + y * m[4] + m[12], my = x * m[1] + y * m[5] + m[13];
  ox = (mx + t.ox) * t.sx, oy = (my + t.oy) * t.sy;
}
// The four corners the draw builds for an object of size w x h about its centre (sub_82BCA080 with the pivot 0.5), mapped.
static ub::Box QuadOf(const float m[16], const ub::Transform& t, float w, float h) {
  const float cx[4] = {-w / 2, -w / 2, w / 2, w / 2}, cy[4] = {-h / 2, h / 2, -h / 2, h / 2};
  float xy[8];
  for (int i = 0; i < 4; ++i) MapPoint(m, t, cx[i], cy[i], xy[2 * i], xy[2 * i + 1]);
  return ub::PointsBox(xy, 4);
}
// The box the recorder keeps for one leaf (the twin: a kinds-5..8 leaf boxed by its setter calls, the recorder before RECORDER).
static ub::Box LeafScreen(bool quads, const ub::Box& setters, const ub::Box& quad_box, const ub::Transform& t) {
  return ub::DrawnScreenBox(quads && g_twin != "kind5", setters, quad_box, t);
}

static void QuadChecks() {
  const ub::Transform hd = ub::TransformFrom(true, 1, 1, 2, 2, 0, 0);
  // The Threads catalogue sign (CASI p22/7000 #966 B2_thum01: kind 5, size 0 x 0; q layout 5 --el 966): its art is the
  // animation's object, 64 x 48, placed at (120, 200) by the centre setter, then given its frame's matrix (scale 1.5, translation
  // (120, 200)) before its draw (sub_82BB8AC0 +0x804 the setter, +0x830..+0x83C the matrix). Numbers planted.
  const float frame[16] = {1.5f, 0, 0, 0, 0, 1.5f, 0, 0, 0, 0, 1, 0, 120, 200, 0, 1};
  const ub::Box setters = ub::SetterBox(Words(0, 120, 200, 32, 24));
  ub::Box quads = QuadOf(frame, hd, 64, 48);
  Check(!ub::SetterBox(Words(0, 120, 200, 0, 0)).set, "a kind-5 element's own size (0 x 0) is no box");
  Check(Same(LeafScreen(true, setters, quads, hd), 144, 328, 336, 472),
        "a kind-5 sign: the box is the drawn quad (the frame's scale 1.5 in it), not the setter's unscaled 64 x 48");
  // A second object of the same animation (120 x 40, unscaled at (120, 200)) widens the union in x only.
  const float plain[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 120, 200, 0, 1};
  quads.Add(QuadOf(plain, hd, 120, 40));
  Check(Same(LeafScreen(true, setters, quads, hd), 120, 328, 360, 472), "two objects of one animation: the union of their quads");
  // A frame piece turned 45 degrees (20 x 20 about (100, 100), no 2D transform): the axis-aligned box of its four corners.
  const float c = std::sqrt(0.5f), half = 10 * std::sqrt(2.0f);
  const float turned[16] = {c, c, 0, 0, -c, c, 0, 0, 0, 0, 1, 0, 100, 100, 0, 1};
  Check(Same(QuadOf(turned, ub::Transform{}, 20, 20), 100 - half, 100 - half, 100 + half, 100 + half),
        "a turned piece: the box holds its four mapped corners");
  const float nan_pts[8] = {1, 1, NAN, 2, 3, 3, 4, 4}, one_pt[8] = {5, 5, 5, 5, 5, 5, 5, 5};
  Check(!ub::PointsBox(nan_pts, 4).set, "a point not finite: no box");
  Check(!ub::PointsBox(one_pt, 4).set, "four points at one place: no box");
  // Kinds 1..4 keep the setter box through the 2D transform (the quads their draws also map are not used).
  Check(Same(ub::DrawnScreenBox(false, setters, quads, hd), 176, 352, 304, 448), "a kinds-1..4 leaf: the setter box, as before");
}

int main(int argc, char** argv) {
  if (argc > 2 && std::string(argv[1]) == "--twin") g_twin = argv[2];
  TableChecks();
  BoxChecks();
  LeafBoxChecks();
  OriginChecks();
  QuadChecks();
  std::printf("%s ui_box_recorder_unit (%d failing)\n", g_fails ? "FAIL" : "PASS", g_fails);
  return g_fails ? 1 : 0;
}
