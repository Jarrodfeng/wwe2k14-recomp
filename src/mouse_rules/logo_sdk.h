// wwe2k14 - S114 PAINTPICK: the Paint Tool's hue / saturation picker by mouse and touch (SDK side; the numbers are
// src\mouse_rules\logo.h, docs\research\s114\PAINTPICK.md). Included by src\mouse_creation.h when present; the row is
// src\mouse_rules\logo_hooks.inc.
//   The picker has the input while the paint colour object C = [[0x839BFC8C] + 20] (class 0x821BA400, an input mixin) holds
//   +216 == 2 and the paint page P = [[0x839BFC8C] + 8] is in its picker state (P+15676 == 3: the draw places the cursor).
//   A left click on the hue / saturation field (the cursor's travel, PTLI 183, plus a small margin) sets both under the pointer; a
//   drag that started there keeps setting them (held to the edges); the wheel steps the value (brightness) +264 by 8 a notch.
//   Nothing is pressed: the values reach the game at C's own fill (mouse_press::Arm, game thread), as the game's own steps store
//   them (sub_833AA2B0 stores +256 / +260; sub_833AA4F0 stores +264 then rebuilds the square's texture with sub_833A9DD0, so the
//   wheel's step does the same). The game's per-frame sub_833AA900 then blends the colour and hands it to the paint page
//   (sub_833AA148 -> P+15768 / +15772), and its draw moves the cursor: the same frames as a stick step.
#pragma once

#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include <atomic>
#include <cstdint>

#include "../mouse_ask.h"  // S114 CLEANUP: the wheel's notches with who turned them, one word (CountCell)

namespace wwe2k14::mouse_logo_pick {

namespace ml = ::wwe2k14::mouse_logo;
namespace mr = ::wwe2k14::mouse_mixin_page_rules;
namespace lay = ::wwe2k14::mouse_layout;

inline uint32_t Rd(uint32_t a) { return mouse_hit::Word(a); }
inline void Wr(uint32_t a, uint32_t v) {
  rex::memory::store_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(a), v);
}

// The colour object while the picker has the input, else 0 (`page`: the paint page P).
inline uint32_t Colour(uint32_t* page = nullptr) {
  const uint32_t mgr = Rd(ml::kPaintMgr);
  const uint32_t c = mgr ? Rd(mgr + ml::kColourMgr) : 0, p = mgr ? Rd(mgr + ml::kPaintMgrPage) : 0;
  if (!c || !p || Rd(c) != ml::kColourVtable || Rd(c + ml::kColourInput) != ml::kColourInputOn ||
      Rd(p + ml::kPaintState) != ml::kPaintStatePicker)
    return 0;
  if (page) *page = p;
  return c;
}

// The travel from the cursor the game drew in the newest complete frame (src\ui_box_recorder.h) and the paint page's hue /
// saturation now: the values that draw used, except in the frame or two after they change (a stick step, or a click landing
// before the next drawn frame closes), when the origin is off by the change (S114 PAINTPICK review: the recorder keeps no place).
inline ml::PickerGeo DrawnGeo(uint32_t p) {
  const uint32_t X = Rd(p + ml::kPaintLayout);
  mouse_mixin_page::Env e;
  const int32_t i = X ? mr::LayoutIndex(e, X, ml::kPickerCursor, mr::kRemapKey) : -1;
  ui_box::Drawn d;
  if (i < 0 || !ui_box::Find(ui_box::G(), g_guest_frame.load(std::memory_order_acquire), X, i, 0, d) || !d.box.set) return {};
  const uint32_t el = Rd(X + mr::kLayElems) + mr::kLayElemStride * uint32_t(i);
  const float lw = lay::Float(el + lay::kElW) * lay::Float(el + lay::kElSx) * lay::Float(el + lay::kElRunSx);
  const float lh = lay::Float(el + lay::kElH) * lay::Float(el + lay::kElSy) * lay::Float(el + lay::kElRunSy);
  return ml::PickerGeoFrom(d.box.x0, d.box.y0, d.box.x1, d.box.y1, lw, lh, int32_t(Rd(p + ml::kPaintHue)),
                           int32_t(Rd(p + ml::kPaintSat)));
}

// The request the game thread carries out at C's next fill: hue / saturation (target h << 8 | s, act 1 = a request) and the
// wheel's notches still to apply, each ONE mouse_ask word with who armed it and its serial (S114 CLEANUP / ARMSERIAL,
// tools\lint\mouse_arm_lint.py). The step spends the words it read (a request stored after its read stays for the next fill);
// only Fresh (UI thread) drops unspent ones. The colour object they are for is the armed mixin (mouse_press::Arm(c, &PickStep)).
struct Want {
  mouse_ask::AskCell hs;
  mouse_ask::CountCell wheel;
};
inline Want& W() {
  static Want w;
  return w;
}

// Game thread (mouse_press::OnFill, after the game's fill of C): store the request as the game's steps do. Presses nothing.
inline uint32_t PickStep(PPCContext& ctx, uint8_t* base, uint32_t m, bool& done) {
  done = true;
  Want& w = W();
  // C is gone: nothing is spent and nothing is cleared (what C's own arm left unspent is dropped by the next Fresh: C is no longer
  // live then). The words belong to the armed mixin: this fill's `m` (OnFill steps only the armed one).
  if (Rd(m) != ml::kColourVtable) return 0;
  if (const mouse_ask::Ask hs = w.hs.Load(); hs.select() && w.hs.ClearIf(hs)) {  // spent as read (a newer one: the next fill)
    Wr(m + ml::kColourHue, (uint32_t(hs.target) >> 8) & 0xFFu);
    Wr(m + ml::kColourSat, uint32_t(hs.target) & 0xFFu);
  }
  if (const int d = w.wheel.Take().n) {
    const int32_t v = int32_t(Rd(m + ml::kColourVal)), nv = ml::PickerValueAfterWheel(v, d);
    if (nv != v) {
      Wr(m + ml::kColourVal, uint32_t(nv));
      mouse_colour::CallAddr(ctx, base, ml::kColourTexture, m, 0, 0);  // the square's texture at the new value (sub_833AA4F0's order)
    }
  }
  return 0;
}

// UI thread, before a request is added: the words belong to the armed PickStep of C. When nothing for C is live (the last request
// was spent, or its arm expired, was replaced by another mouse action or another object's, or stood down for an input script:
// mouse_press::Live, armed for C with PickStep), what the words still hold was never spent and is dropped, so it never rides on a
// later arm (S114 PAINTPICK review).
inline Want& Fresh(uint32_t c) {
  Want& w = W();
  if (!mouse_press::Live(c) || mouse_press::P().ctx_step.load() != &PickStep) w.hs.Clear(), w.wheel.Clear();
  return w;
}

inline void Send(uint32_t c, int32_t h, int32_t s) {
  Want& w = Fresh(c);
  w.hs.Click(mouse_ask::Ask{int((uint32_t(h & 0xFF) << 8) | uint32_t(s & 0xFF)), 1}, mouse_script::ArmedBy());  // one store
  mouse_press::Arm(c, &PickStep);
}

struct Drag {  // UI thread: the travel a left click started on
  uint32_t colour = 0;
  ml::PickerGeo geo;
  int32_t h = -1, s = -1;
};
inline Drag& D() {
  static Drag d;
  return d;
}

inline bool OnClick(float ux, float uy) {
  Drag& d = D();
  d = Drag{};
  uint32_t p = 0;
  const uint32_t c = Colour(&p);
  if (!c) return false;
  const ml::PickerGeo g = DrawnGeo(p);
  int32_t h = 0, s = 0;
  if (!ml::PickerValuesAt(g, ux, uy, false, h, s)) return false;  // off the field: not ours
  // the travel is kept for the drag (the drawn cursor lags the values a frame); a script's click holds no drag (no release)
  if (!mouse_script::Scripted()) d = Drag{c, g, h, s};
  REXLOG_INFO("[wwe2k14][mouse_logo] picker hue {} saturation {} at ({:.0f},{:.0f})", h, s, ux, uy);
  Send(c, h, s);
  return true;
}

inline bool OnDrag(float ux, float uy) {
  Drag& d = D();
  const uint32_t c = d.colour ? Colour() : 0;
  if (!c || c != d.colour) return false;
  int32_t h = 0, s = 0;
  if (!ml::PickerValuesAt(d.geo, ux, uy, true, h, s)) return true;
  if (h == d.h && s == d.s) return true;
  d.h = h, d.s = s;
  Send(c, h, s);
  return true;
}

inline bool OnWheel(int detents) {
  const uint32_t c = Colour();
  if (!c || !detents) return false;
  Want& w = Fresh(c);
  w.wheel.Add(detents, mouse_script::ArmedBy(), -mouse_ask::CountCell::kNoLimit, mouse_ask::CountCell::kNoLimit);
  mouse_press::Arm(c, &PickStep);
  return true;
}

inline bool OnUp() { return Colour() != 0; }

}  // namespace wwe2k14::mouse_logo_pick
