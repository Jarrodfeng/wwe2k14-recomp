// wwe2k14 - S111 UIBOXREC: where the game drew each YXMLBIN layout element this frame, recorded at the game's own draws (the
// mouse asks the game instead of re-deriving the place). docs\research\s111\UIBOXREC.md; the logic is src\ui_box_recorder_core.h.
//
// The leaf draws (each called only by the element draw sub_823C54C8, which skips an element whose +144 is set or whose group
// byte +113 differs; r3 = the layout X, r4 = the element):
//   kind 1 text sub_823C3400, kind 2 sprite sub_823C03C0, kinds 3 / 4 picture sub_823C0740 (boxed by their setter calls, below),
//   kinds 5 / 6 the layout animation sub_823C0FC0 and kinds 7 / 8 the nine-piece frame sub_823C1488 (boxed by their drawn
//   quads: "Kinds 5..8" below). Kinds 9 / 10 (a group: nothing drawn of its own, its children are boxed under its record key),
//   11 (nothing) and 12 (the layout scissor on / off) have no box.
// Each places its drawn object with one of the six position setters (sub_82BC8ED8 / sub_82BC8FF0 / sub_82BC9108 / sub_82BC9220 /
// sub_82BC9340 / sub_82BC9458; the text's slots reach the same ones through sub_82BCDE58 / sub_82BCDED8 / sub_82BCDF58). A setter
// leaves the final box (anchor, context, measured size applied) in the object; its post-hook adds it to the leaf being drawn on
// this thread (a thread-local set by the leaf hook), so a setter called outside a leaf records nothing. Inside one, every setter
// call of the leaf's draw is in the union: each line of a multi-line text, and a text's drop shadow (sub_823C3400's shadow pass,
// sub_82BCF868 / sub_82BCFA00, places the same object once at the shadow offset, then at its own place), so a shadowed text's
// box also holds its shadow. A leaf that draws nothing (alpha 0, no sprite, no font, an empty string) never reaches a setter and
// has no box. The picture's flips are read from its object after its draw (+80 / +84, written by sub_82BC9CD8 after the
// setter); the sprite and the text are drawn with no flip. The z turn (element +28) is not in the box.
// Kinds 5..8 (S114 RECORDER, docs\research\s114\RECORDER.md): a kind-5 / 6 element plays a layout animation (sub_823C0FC0 ->
// sub_823E5A50: the frame is applied to each object, sub_82BB8AC0, which calls the centre setter and THEN replaces the object's
// matrix +96 with the frame's own, scale and turn; the objects are drawn, sub_82BB8740), and the element itself may be 0 x 0 (the
// Threads catalogue sign): a setter box would be wrong. Kinds 7 / 8 draw up to nine frame pieces (sub_823C1488). For these four the
// box is what was DRAWN: each 2D object's draw maps its quad's corners through the shared slot +140 sub_82BCAB78 (its matrix, its
// parent's, the global 2D transform: screen units), whose post-hook adds the points to the kinds-5..8 leaf being drawn (OnQuad).
// An object the animation does not draw is never mapped. The one 2D class that maps on its own (0x82004E48, sub_82296E30) is
// built only by sub_822970C8 (never seen run) and is not hooked.
// A box is where the game PLACED the element, not what survived the layout's scissor: a kind-12 element turns a scissor on
// (sub_823C54C8 -> sub_823BEFD0 -> sub_823C8B30) and off (sub_823C8CE8), and an element placed outside it (a list row
// scrolled out of its window) is recorded with its whole box. Not applied here; a reader that hit-tests clipped lists clips.
// The record node being drawn (sub_823BEE70, r4) is kept on a thread-local stack: the outermost and innermost record keys tag
// each box. The box goes to the 1280 x 720 screen through the global 2D transform [0x8392DD80] as the 2D clip applies it.
// The frame: g_guest_frame (VdSwap); a box recorded in a later frame closes the table (ui_box_recorder_core.h Record).
// Gate: --wwe2k14_mouse_menus on and the mouse not held by a match (mouse_story_gate::MatchHoldsMouse: sequence 9 holds it except
// while the Create-A-Story editor runs there; S111 FIXSTORY), read once per guest frame; off = the hooks only call
// the game's function. Not recorded: our own draw-time copies (src\letter_ui.h: an
// element outside the layout's array). Read by the colour square (src\mouse_colour.h DrawnOrigin: the cursor element's box and the
// runtime offset +120 / +124 each box keeps, Drawn::offx / offy) and the mixin pages' rows (src\mouse_mixin_page.h Env::ElementBox,
// S111 FIXMIXIN; the message box's list rows, S111 FIXSTORY); the other mouse families keep their own arithmetic. The table is
// ui_box_recorder_core.h G(). The first closed frame logs one line; with --wwe2k14_mouse_menus_log one line every
// 300 frames compares the select screen's grid cell (1, 0) with mouse_layout::LeafBox.
#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <atomic>
#include <cmath>
#include <cstdint>

#include "frame_stats.h"   // g_guest_frame
#include "mouse_hit.h"     // Word / Float (page-checked guest reads)
#include "mouse_layout.h"  // the select screen's cross-check (SelectLayout, CellElement, LeafBox)
#include "mouse_menu.h"    // wwe2k14_mouse_menus / _log
#include "mouse_story_gate.h"  // MatchHoldsMouse (S111 FIXSTORY: the recorder also runs while the Create-A-Story editor runs)
#include "ui_box_recorder_core.h"

REX_EXTERN(__imp__sub_823C3400);
REX_EXTERN(__imp__sub_823C03C0);
REX_EXTERN(__imp__sub_823C0740);
REX_EXTERN(__imp__sub_823C0FC0);
REX_EXTERN(__imp__sub_823C1488);
REX_EXTERN(__imp__sub_82BCAB78);
REX_EXTERN(__imp__sub_823BEE70);
REX_EXTERN(__imp__sub_82BC8ED8);
REX_EXTERN(__imp__sub_82BC8FF0);
REX_EXTERN(__imp__sub_82BC9108);
REX_EXTERN(__imp__sub_82BC9220);
REX_EXTERN(__imp__sub_82BC9340);
REX_EXTERN(__imp__sub_82BC9458);

namespace wwe2k14::ui_box {

// The layout X (sub_823BF6B8 / sub_823BF640) and an element (sub_823C54C8).
constexpr uint32_t kLayRecords = 4, kLayElems = 8, kLayRecordCount = 20, kLayElemCount = 24, kLayById = 40;
constexpr uint32_t kRecordStride = 124, kElemStride = 192, kElItem = 140, kItemKind = 4;
constexpr uint32_t kKindPicture = 3, kKindPicture2 = 4;
// The drawn object (the setters; sub_82BC9CD8: +80 / +84 / +88 the turn about x / y / z).
constexpr uint32_t kObjPlaceX = 16, kObjPlaceY = 20, kObjTurnX = 80, kObjTurnY = 84, kObjX0 = 224, kObjY0 = 228,
                   kObjX1 = 240, kObjY1 = 244, kObjMode = 272;
constexpr float kFlipTurn = 1.0f;  // a flip is a half turn (pi, 0x82118560); no flip is 0
// The global 2D transform (sub_823C8B30; sub_827EC000 sets it).
constexpr uint32_t k2dTransformPtr = 0x8392DD80, kTrScale = 0, kTrOffset = 8, kTrScaleOn = 16, kTrOffsetOn = 24;
constexpr int kMaxNodeDepth = 16;
constexpr int kMaxQuadPoints = 16;     // points read from one mapping call (the draws map 4)
constexpr uint32_t kQuadStride = 16;   // sub_82BCAB78: one point per 16 bytes, x / y at +0 / +4
constexpr uint64_t kLogEveryFrames = 300;

// The gate, read once per guest frame (the leaf hooks run hundreds of times a frame).
inline bool Active() {
  static std::atomic<uint64_t> s_frame{~0ull};
  static std::atomic<bool> s_on{false};
  const uint64_t f = g_guest_frame.load(std::memory_order_relaxed);
  if (s_frame.load(std::memory_order_relaxed) != f) {
    s_on.store(REXCVAR_GET(wwe2k14_mouse_menus) && !mouse_story_gate::MatchHoldsMouse(), std::memory_order_relaxed);
    s_frame.store(f, std::memory_order_relaxed);
  }
  return s_on.load(std::memory_order_relaxed);
}

// The leaf being drawn on this thread (null: none, or the gate was off when it started).
struct Leaf {
  uint32_t layout = 0, element = 0, obj = 0;
  float px = 0, py = 0;
  Box box;  // layout units, the union of its setter calls
  bool quads = false;  // kinds 5..8 (DrawQuadLeaf): the box is `screen`, not `box`
  Box screen;          // 1280 x 720 units, the union of the quads its objects' draws mapped (OnQuad)
};
inline thread_local Leaf* t_leaf = nullptr;
inline thread_local uint32_t t_nodes[kMaxNodeDepth];
inline thread_local int t_depth = 0;

// Element e's index in layout X's element array, -1 when it is not one of them.
inline int32_t ElementIndex(uint32_t X, uint32_t e) {
  const uint32_t arr = mouse_hit::Word(X + kLayElems), n = mouse_hit::Word(X + kLayElemCount);
  if (!arr || e < arr || (e - arr) % kElemStride || (e - arr) / kElemStride >= n) return -1;
  return int32_t((e - arr) / kElemStride);
}
// Record node `node`'s key in layout X as sub_823BF640 finds it (its id word +0 when X+40 is set, else its index), -1 when none.
inline int32_t RecordKey(uint32_t X, uint32_t node) {
  const uint32_t arr = mouse_hit::Word(X + kLayRecords), n = mouse_hit::Word(X + kLayRecordCount);
  if (!arr || node < arr || (node - arr) % kRecordStride || (node - arr) / kRecordStride >= n) return -1;
  return mouse_hit::Word(X + kLayById) ? int32_t(mouse_hit::Word(node)) : int32_t((node - arr) / kRecordStride);
}

inline Transform ScreenTransform() {
  const uint32_t t = mouse_hit::Word(k2dTransformPtr);
  if (!t) return Transform{};
  return TransformFrom(true, mouse_hit::Word(t + kTrScaleOn), mouse_hit::Word(t + kTrOffsetOn), mouse_hit::Float(t + kTrScale),
                       mouse_hit::Float(t + kTrScale + 4), mouse_hit::Float(t + kTrOffset), mouse_hit::Float(t + kTrOffset + 4));
}

// Game thread, after one of the six setters ran on object `obj`.
inline void OnSetter(uint32_t obj) {
  Leaf* l = t_leaf;
  if (!l || !obj) return;
  SetterWords w;
  w.x0 = mouse_hit::Float(obj + kObjX0), w.y0 = mouse_hit::Float(obj + kObjY0);
  w.x1 = mouse_hit::Float(obj + kObjX1), w.y1 = mouse_hit::Float(obj + kObjY1);
  w.px = mouse_hit::Float(obj + kObjPlaceX), w.py = mouse_hit::Float(obj + kObjPlaceY);
  w.mode = mouse_hit::Word(obj + kObjMode);
  l->box.Add(SetterBox(w));
  l->obj = obj, l->px = w.px, l->py = w.py;
}

inline void LogClosed(uint64_t frame);

// Game thread, after a leaf draw that placed something.
inline void Finish(const Leaf& l) {
  const int32_t el = ElementIndex(l.layout, l.element);
  if (el < 0) return;  // not one of the layout's elements (src\letter_ui.h's draw-time copies)
  Drawn d;
  d.layout = l.layout, d.element = el;
  d.kind = mouse_hit::Word(mouse_hit::Word(l.element + kElItem) + kItemKind);
  d.offx = mouse_hit::Float(l.element + mouse_layout::kElOffX), d.offy = mouse_hit::Float(l.element + mouse_layout::kElOffY);
  Box b = l.box;
  if ((d.kind == kKindPicture || d.kind == kKindPicture2) && l.obj)
    b = Mirror(b, std::fabs(mouse_hit::Float(l.obj + kObjTurnY)) > kFlipTurn, std::fabs(mouse_hit::Float(l.obj + kObjTurnX)) > kFlipTurn,
               l.px, l.py);
  const int depth = t_depth < kMaxNodeDepth ? t_depth : kMaxNodeDepth;
  d.record = depth > 0 ? RecordKey(l.layout, t_nodes[0]) : -1;
  d.node = depth > 0 ? RecordKey(l.layout, t_nodes[depth - 1]) : -1;
  d.box = DrawnScreenBox(l.quads, b, l.screen, ScreenTransform());
  if (!d.box.set) return;
  const uint64_t frame = g_guest_frame.load(std::memory_order_acquire);
  if (Record(G(), frame, d)) LogClosed(frame);
}

// A leaf draw: the game's function with this thread's leaf set around it.
template <void (*Original)(PPCContext&, uint8_t*)>
inline void DrawLeaf(PPCContext& ctx, uint8_t* base) {
  if (!Active()) {
    Original(ctx, base);
    return;
  }
  Leaf leaf;
  leaf.layout = ctx.r3.u32, leaf.element = ctx.r4.u32;
  Leaf* prev = t_leaf;
  t_leaf = &leaf;
  Original(ctx, base);
  t_leaf = prev;
  if (leaf.box.set) Finish(leaf);
}

// A position setter: the game's function, then its box to the leaf being drawn (if any).
template <void (*Original)(PPCContext&, uint8_t*)>
inline void Setter(PPCContext& ctx, uint8_t* base) {
  const uint32_t obj = ctx.r3.u32;
  Original(ctx, base);
  if (t_leaf) OnSetter(obj);
}

// A kinds-5..8 draw: the game's function with this thread's leaf set around it, boxed by the quads its objects' draws map (OnQuad;
// the setter calls inside it still fill `box`, which Finish does not use for it).
template <void (*Original)(PPCContext&, uint8_t*)>
inline void DrawQuadLeaf(PPCContext& ctx, uint8_t* base) {
  if (!Active()) {
    Original(ctx, base);
    return;
  }
  Leaf leaf;
  leaf.layout = ctx.r3.u32, leaf.element = ctx.r4.u32, leaf.quads = true;
  Leaf* prev = t_leaf;
  t_leaf = &leaf;
  Original(ctx, base);
  t_leaf = prev;
  if (leaf.screen.set) Finish(leaf);
}

// The 2D objects' shared vertex mapping (slot +140, sub_82BCAB78: r3 the object, r4 the points kQuadStride apart, r5 their count,
// mapped in place to the screen): the game's function, then the mapped points to the kinds-5..8 leaf being drawn (if any).
template <void (*Original)(PPCContext&, uint8_t*)>
inline void OnQuad(PPCContext& ctx, uint8_t* base) {
  Leaf* l = t_leaf;
  const uint32_t pts = ctx.r4.u32;
  const int32_t n = int32_t(ctx.r5.u32);
  Original(ctx, base);
  if (!l || !l->quads || !pts || n <= 0) return;
  const int k = n < kMaxQuadPoints ? int(n) : kMaxQuadPoints;
  float xy[2 * kMaxQuadPoints];
  for (int i = 0; i < k; ++i) {
    const uint32_t p = pts + kQuadStride * uint32_t(i);
    xy[2 * i] = mouse_hit::Float(p), xy[2 * i + 1] = mouse_hit::Float(p + 4);
  }
  l->screen.Add(PointsBox(xy, k));
}

// A record node's draw: the node on this thread's stack while its children draw (push and pop both follow one read of the gate).
// The original is a template argument as for DrawLeaf / Setter, so the hook line names the call (tools\lint\hook_original_lint.py).
template <void (*Original)(PPCContext&, uint8_t*)>
inline void DrawNode(PPCContext& ctx, uint8_t* base) {
  const bool on = Active();
  if (on && t_depth < kMaxNodeDepth) t_nodes[t_depth] = ctx.r4.u32;
  if (on) ++t_depth;
  Original(ctx, base);
  if (on) --t_depth;
}

// Any thread: the nth draw of element `element` of layout `layout` in the newest complete frame (record -1 = any).
inline bool DrawnBox(uint32_t layout, int32_t element, int nth, Drawn& out, int32_t record = -1) {
  return Find(G(), g_guest_frame.load(std::memory_order_acquire), layout, element, nth, out, record);
}
// Any thread: the topmost element of `layout` placed under the screen point (x, y) in the newest complete frame (the layout's
// scissor is not applied: see the header comment).
inline bool DrawnAt(uint32_t layout, float x, float y, Drawn& out) {
  return Hit(G(), g_guest_frame.load(std::memory_order_acquire), layout, x, y, out);
}

// Game thread, when a record closed the previous frame: the first closed frame once, then (with --wwe2k14_mouse_menus_log)
// one line every kLogEveryFrames frames with the select screen's grid cell (1, 0): its recorded box and mouse_layout's.
inline void LogClosed(uint64_t frame) {
  static std::atomic<bool> s_first{true};
  static std::atomic<uint64_t> s_last{0};
  const bool first = s_first.exchange(false);
  if (!first && (!REXCVAR_GET(wwe2k14_mouse_menus_log) || frame < s_last.load() + kLogEveryFrames)) return;
  s_last.store(frame);
  uint64_t closed = 0;
  int count = 0;
  uint32_t dropped = 0;
  ClosedStats(G(), closed, count, dropped);
  const uint32_t X = mouse_layout::SelectLayout();
  const int32_t cell = mouse_layout::CellElement(1, 0);
  Drawn d;
  const bool drawn = X && cell >= 0 && FindClosed(G(), X, cell, 0, d);
  mouse_hit::Rect r;
  if (X && cell >= 0) {
    const uint32_t rec = mouse_layout::Record(X, mouse_layout::kFacePanelRecord);
    const uint32_t e = mouse_layout::Element(X, cell);
    r = mouse_layout::LeafBox(mouse_layout::GroupHolding(mouse_layout::EnterNode(mouse_layout::Root(), rec), rec, e), e);
  }
  REXLOG_INFO(
      "[wwe2k14][ui_box] frame {}: {} boxes ({} dropped); select cell (1,0) element {}: drawn {} ({:.1f},{:.1f})-({:.1f},{:.1f}) "
      "record {} node {}, leafbox {} ({:.1f},{:.1f})-({:.1f},{:.1f})",
      closed, count, dropped, cell, drawn ? "yes" : "no", d.box.x0, d.box.y0, d.box.x1, d.box.y1, d.record, d.node,
      r.set ? "yes" : "no", r.x0, r.y0, r.x1, r.y1);
}

}  // namespace wwe2k14::ui_box

// ---- the hooks (each runs the game's function unchanged; see the header comment)
REX_HOOK_RAW(sub_823C3400) { wwe2k14::ui_box::DrawLeaf<__imp__sub_823C3400>(ctx, base); }  // kind 1 text
REX_HOOK_RAW(sub_823C03C0) { wwe2k14::ui_box::DrawLeaf<__imp__sub_823C03C0>(ctx, base); }  // kind 2 sprite
REX_HOOK_RAW(sub_823C0740) { wwe2k14::ui_box::DrawLeaf<__imp__sub_823C0740>(ctx, base); }  // kinds 3 / 4 picture
REX_HOOK_RAW(sub_823C0FC0) { wwe2k14::ui_box::DrawQuadLeaf<__imp__sub_823C0FC0>(ctx, base); }  // kinds 5 / 6 layout animation
REX_HOOK_RAW(sub_823C1488) { wwe2k14::ui_box::DrawQuadLeaf<__imp__sub_823C1488>(ctx, base); }  // kinds 7 / 8 nine-piece frame
REX_HOOK_RAW(sub_82BCAB78) { wwe2k14::ui_box::OnQuad<__imp__sub_82BCAB78>(ctx, base); }  // the 2D objects' vertex mapping (slot +140)
REX_HOOK_RAW(sub_823BEE70) { wwe2k14::ui_box::DrawNode<__imp__sub_823BEE70>(ctx, base); }   // a record node
REX_HOOK_RAW(sub_82BC8ED8) { wwe2k14::ui_box::Setter<__imp__sub_82BC8ED8>(ctx, base); }    // mode 0, centre (slot +20)
REX_HOOK_RAW(sub_82BC8FF0) { wwe2k14::ui_box::Setter<__imp__sub_82BC8FF0>(ctx, base); }    // mode 1, top-left (slot +64)
REX_HOOK_RAW(sub_82BC9108) { wwe2k14::ui_box::Setter<__imp__sub_82BC9108>(ctx, base); }    // mode 2, top-right (slot +72)
REX_HOOK_RAW(sub_82BC9220) { wwe2k14::ui_box::Setter<__imp__sub_82BC9220>(ctx, base); }    // mode 3, bottom-centre (slot +80)
REX_HOOK_RAW(sub_82BC9340) { wwe2k14::ui_box::Setter<__imp__sub_82BC9340>(ctx, base); }    // mode 4, bottom-left (slot +88)
REX_HOOK_RAW(sub_82BC9458) { wwe2k14::ui_box::Setter<__imp__sub_82BC9458>(ctx, base); }    // mode 5, bottom-right (slot +96)
