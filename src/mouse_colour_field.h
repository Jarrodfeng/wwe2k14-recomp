// wwe2k14 - S111 COLOURSQ (from the COLORCURSOR probe): the colour picker's 2-D field (the circle over the colour square) as
// numbers: which axis value a pointer position stands for, the square's box, and the pick state machine (click starts, move
// previews, click locks, right click reverts). Pure: no guest read, no SDK; the mouse glue reads the page words and calls these
// (unit tools\input_scripts\mouse_colour_field_unit.cpp). docs\research\s111\COLORCURSOR.md.
//
// Where the circle is drawn: the colour classes' slot 44 sub_833D4150 (the same function in the Threads class and both CAS
// classes) puts both cursor elements' runtime offset (+120 / +124) at v * step + base, step / base the page's geometry floats
// (axis 0: x, axis 1: y). The stick step sub_833D5BD8, the A that opens the field and the B that reverts all place through it.
// The CAS base setter sub_833D3B50 (their slot 46) places through the remap table first, but every caller of it in the CAS
// classes' code calls slot 44 next (sub_834034B8, sub_8340EAF0 themselves; sub_834038B8 / sub_8340EA38 through their callers
// sub_83403FE0 / sub_8340EF38), so that place is overwritten before a draw: the glue calls slot 44 after slot 46 likewise, and
// the field's arithmetic is v * step + base on every class. The layout draw adds the offset UNSCALED to the draw place
// (src\mouse_layout.h EnterGroup / LeafBox), so the circle's centre in layout units is origin + offset, origin = the place the
// element would have at offset 0. The value is clamped to the page's own bounds.
#pragma once

#include <cmath>
#include <cstdint>

namespace wwe2k14::mouse_colour_field {

// One axis of the field.
struct Axis {
  float step = 0, base = 0;  // the page's geometry floats (offset = v * step + base)
  int32_t lo = 0, hi = 0;    // the page's bounds for the value
};

// The element offset the game gives value v (layout units).
inline float Offset(const Axis& a, int32_t v) { return float(v) * a.step + a.base; }

inline int32_t Clamp(const Axis& a, int32_t v) {
  const int32_t mn = a.lo < a.hi ? a.lo : a.hi, mx = a.lo < a.hi ? a.hi : a.lo;
  return v < mn ? mn : v > mx ? mx : v;
}

// The value whose offset is nearest `off` (layout units, measured from the axis origin), clamped to the page's bounds;
// `ok` false when the geometry is degenerate (a zero step).
inline int32_t ValueAt(const Axis& a, float off, bool& ok) {
  ok = false;
  if (!(a.step != 0) || !std::isfinite(off)) return a.lo;
  const float g = (off - a.base) / a.step;
  if (!std::isfinite(g)) return a.lo;
  ok = true;
  return Clamp(a, int32_t(std::lround(g)));
}

// The square in the 1280 x 720 screen: the circle centre's travel over the page's bounds, from the axis origins (layout
// units; screen = layout x 2, src\mouse_layout.h kLayoutToScreen).
struct Box {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
  bool Contains(float x, float y) const { return set && x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};
constexpr float kLayoutToScreen = 2.0f;

inline Box FieldBox(const Axis& ax, const Axis& ay, float ox, float oy) {
  Box b;
  const float xa = ox + Offset(ax, ax.lo), xb = ox + Offset(ax, ax.hi);
  const float ya = oy + Offset(ay, ay.lo), yb = oy + Offset(ay, ay.hi);
  if (!std::isfinite(xa) || !std::isfinite(xb) || !std::isfinite(ya) || !std::isfinite(yb)) return b;
  b.x0 = (xa < xb ? xa : xb) * kLayoutToScreen, b.x1 = (xa < xb ? xb : xa) * kLayoutToScreen;
  b.y0 = (ya < yb ? ya : yb) * kLayoutToScreen, b.y1 = (ya < yb ? yb : ya) * kLayoutToScreen;
  b.set = b.x1 > b.x0 && b.y1 > b.y0;
  return b;
}

// The two axis values for the screen point (ux, uy); false when outside the square or the geometry is degenerate.
inline bool ValuesAt(const Axis& ax, const Axis& ay, float ox, float oy, float ux, float uy, int32_t& vx, int32_t& vy) {
  if (!FieldBox(ax, ay, ox, oy).Contains(ux, uy)) return false;
  bool okx = false, oky = false;
  vx = ValueAt(ax, ux / kLayoutToScreen - ox, okx);
  vy = ValueAt(ay, uy / kLayoutToScreen - oy, oky);
  return okx && oky;
}

// ---- The origin of the circle's travel (S111 FIXCOLOUR) ----
// The glue reads it from the cursor element's box as the game DREW it (src\ui_box_recorder.h): the box centre in the screen, back
// to layout units, minus the runtime offset (+120 / +124) the element was drawn with (slot 44's v * step + base); the centre moves
// one for one with the offset whatever the anchor. The colour page's row highlight hides the circle (its skip word +144 = 1) while
// the circle's row is not the selected one, so the last drawn origin is kept (taken when a click or a pick's move asks; keyed by
// the page, its layout and the cursor element, so a page object at a reused address never inherits it); the layout walk's place
// (src\mouse_colour.h LayoutOrigin) is the last resort.
enum class OriginFrom { kNone, kDrawn, kCached, kLayout };
inline const char* OriginName(OriginFrom f) {
  switch (f) {
    case OriginFrom::kDrawn: return "drawn circle";
    case OriginFrom::kCached: return "circle drawn earlier on this page";
    case OriginFrom::kLayout: return "layout walk";
    default: return "nothing";
  }
}

// The origin (layout units) from the drawn box (x0, y0)-(x1, y1) (screen) and the offset (offx, offy) it was drawn with.
inline bool OriginFromDrawn(float x0, float y0, float x1, float y1, float offx, float offy, float& ox, float& oy) {
  if (!(x1 > x0 && y1 > y0) || !std::isfinite(x0 + y0 + x1 + y1 + offx + offy)) return false;
  ox = (x0 + x1) * 0.5f / kLayoutToScreen - offx;
  oy = (y0 + y1) * 0.5f / kLayoutToScreen - offy;
  return true;
}

// One cursor element's origin: this frame's drawn one (kept), else the kept one of the same page, layout and element, else the
// layout walk's.
struct OriginCache {
  uint32_t page = 0, layout = 0;
  int32_t element = -1;
  float ox = 0, oy = 0;
  bool set = false;
  OriginFrom Pick(uint32_t p, uint32_t lay, int32_t el, bool drawn, float dx, float dy, bool walked, float lx, float ly, float& outx,
                  float& outy) {
    if (p != page || lay != layout || el != element) page = p, layout = lay, element = el, set = false;
    if (drawn) {
      ox = dx, oy = dy, set = true;
      outx = dx, outy = dy;
      return OriginFrom::kDrawn;
    }
    if (set) {
      outx = ox, outy = oy;
      return OriginFrom::kCached;
    }
    if (walked) {
      outx = lx, outy = ly;
      return OriginFrom::kLayout;
    }
    return OriginFrom::kNone;
  }
};

// ---- The pick state machine (Jarrod, DECISIONS 2026-11-29 17:39, option 1) ----
// 1. A left click on the square starts picking: the game's own A on the kind-2 row opens the 2-D mode (slot 75 takes the
//    colour backup, the entry cursor is saved, page+960 = 1); only once the mode reads open are the axes set. A strip or the
//    palette open (kOther) is closed by the open step's one B first (src\mouse_colour_calls.h OpenBits; S111 FIXCOLOUR2).
// 2. While picking, the pointer inside the square sets the axes; the per-frame copy (Threads slot 79; CAS +1484 ->
//    sub_83403A68) previews the colour. Before the first click a move does NOTHING.
// 3. A second left click sets the axes under the pointer when inside, then the game's own A: commit.
// 4. A right click is the game's own B: slot 76 puts the backup back and closes. Outside picking it is not ours.
// Why the axes wait for the open: the Threads slot 79 copies the cursor into the colour every frame whatever page+960 holds,
// and the open's A saves the colour and the cursor as they are when it lands; axes set before it would be saved as the
// "before" colour and B could not revert them. Why a click while the open is in flight never presses A / B: mouse_press holds
// one action (Arm replaces it), so a B would replace the open and land with the mode closed (sub_833D37B0's last arm leaves
// the page), an A would land on whatever row the half-done UP / DOWN reached.
// The pad's A / B, the page closing or another page at P end picking: Sync drops back to Idle.
enum class Field { kClosed, kOpen, kOther };  // page+960 set = kOpen; another sub-mode open (+1520 / +1528 / +1544) = kOther

struct Act {
  bool open = false;     // arm the open: UP / DOWN to the kind-2 row, then A (mode closed -> opens, takes the backup)
  bool cancel = false;   // the open has not landed: drop it (mouse_press::Cancel when the open is still the armed action)
  bool setAxes = false;  // slot 46 for axis 0 / 1 with (vx, vy), then slot 44 (and page+1484 = 1 on a CAS class)
  int32_t vx = 0, vy = 0;
  bool commit = false;   // press the game's A (mode open -> commits). With setAxes in the same Act: the axes first.
  bool revert = false;   // press the game's B (mode open -> reverts to the backup)
  bool eat = false;      // the click was ours: do not pass it on
  bool scripted = false;  // with commit: the click that asked it was a script's (its A is armed with that source, S114 SCRIPTSTAND)
  bool Any() const { return open || cancel || setAxes || commit || revert; }
};

// Whether the square takes a point inside its box (S111 FIXCOLOUR2 review): with the palette open (kOther) a point on one of the
// palette's cells is the palette's (mouse_editor OnPage moves its child there and presses A), never a reason to close the palette.
inline bool SquareHas(bool in, Field f, bool onPaletteCell) { return in && !(f == Field::kOther && onPaletteCell); }

struct Picker {
  enum class State { kIdle, kOpening, kPicking };
  State state = State::kIdle;
  uint32_t page = 0;
  Field field = Field::kClosed;  // the page's mode as the last Sync read it
  int32_t wx = 0, wy = 0;        // the values under the pointer while the open is in flight
  bool lockWanted = false;       // a second click came while the open was in flight
  bool lockScripted = false;     // ... and it was a script's (the commit Sync makes for it carries that source)
  bool armedSeen = false;        // the open's last frame known armed is valid
  uint64_t armedFrame = 0;

  bool Picking() const { return state != State::kIdle; }

  // `in` / vx / vy: the result of ValuesAt for the pointer.
  Act OnMove(bool in, int32_t vx, int32_t vy) {
    Act a;
    if (!in) return a;  // off the square: the circle and the previewed colour stay
    if (state == State::kPicking) a.setAxes = true, a.vx = vx, a.vy = vy;
    else if (state == State::kOpening) wx = vx, wy = vy;
    return a;
  }
  // `scripted`: the click is a script's own event (mouse_script::Scripted), carried by the commit it asks.
  Act OnLeftClick(bool in, int32_t vx, int32_t vy, bool scripted) {
    Act a;
    switch (state) {
      case State::kIdle:
        if (!in) return a;  // off the square: not ours (kOther opens too: the open step closes the strip / palette first)
        a.eat = true;
        if (field == Field::kOpen) {  // the pad's A opened it: the backup is taken, and an A now would commit
          state = State::kPicking;
          a.setAxes = true, a.vx = vx, a.vy = vy;
          return a;
        }
        state = State::kOpening;
        a.open = true;
        wx = vx, wy = vy, lockWanted = false, armedSeen = false;
        return a;
      case State::kOpening:
        a.eat = true;
        if (in) wx = vx, wy = vy;
        lockWanted = true, lockScripted = scripted;
        return a;
      case State::kPicking:
        if (in) a.setAxes = true, a.vx = vx, a.vy = vy;
        a.commit = a.eat = true;
        a.scripted = scripted;
        state = State::kIdle;
        return a;
    }
    return a;
  }
  Act OnRightClick() {
    Act a;
    if (state == State::kIdle) return a;
    a.eat = true;
    if (state == State::kOpening) a.cancel = true;
    else a.revert = true;
    state = State::kIdle;
    return a;
  }
  // Once per frame, before the pointer events: the page P, its mode, whether the open is still the armed action
  // (mouse_press::Live of the page mixin while the open step is the one armed) and the guest frame.
  // The open lands at the fill that presses its A (the mixin's tick dispatches right after its fill), so an open that is
  // neither armed nor open two guest frames after it was last seen armed was replaced, expired or refused: back to Idle.
  Act Sync(uint32_t p, Field f, bool openArmed, uint64_t frame) {
    Act a;
    if (p != page) page = p, state = State::kIdle;
    field = f;
    switch (state) {
      case State::kIdle:
        break;
      case State::kOpening:
        if (f == Field::kOpen) {
          a.setAxes = true, a.vx = wx, a.vy = wy;
          if (lockWanted) a.commit = true, a.scripted = lockScripted, state = State::kIdle;
          else state = State::kPicking;
        } else if (openArmed || !armedSeen) {
          armedSeen = true, armedFrame = frame;
        } else if (f == Field::kOther || frame > armedFrame + 1) {
          state = State::kIdle;
        }
        break;
      case State::kPicking:
        if (f != Field::kOpen) state = State::kIdle;
        break;
    }
    return a;
  }
};

}  // namespace wwe2k14::mouse_colour_field
