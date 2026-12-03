// wwe2k14 - S114 TOUCHMENU: one finger on the menus -> the mouse listener's events (docs\research\s114\TOUCH_BRIEF.md items 2-4).
// Pure (no SDK): window pixels in, actions out; src\touch_menu.h is the SDK layer (SDL's finger events, the gate, the delivery
// into src\mouse_menu.h Listener). Host unit: tools\input_scripts\touch_menu_unit.cpp.
//
// The gesture of the first finger down (a second finger is ignored until the first lifts):
// - a TAP (lifted within the slop of where it went down) = the mouse's click at the down point (src\touch_tap.h makes the click a
//   select or an enter from the game's own cursor); the point snaps to the nearest element within the snap radius (Snap);
// - past the slop, mostly HORIZONTAL = a DRAG: the mouse's left down at the down point, then moves with the button held (a value
//   bar's drag, src\mouse_mixin_page_rules.h Value), the release at the lift;
// - past the slop, mostly VERTICAL = a SWIPE: the mouse wheel, one notch per `notch` pixels of travel (finger up = DOWN, the list
//   follows the finger as a phone list does);
// - while the colour square is picking (`free_moves`): every move past the slop is a plain pointer move (the circle follows, the
//   live preview), no button; the lift does nothing, a later tap locks (the mouse's second click).
// A swipe is never a tap (item 4): once past the slop the gesture never clicks.
#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

namespace wwe2k14::touch_menu_core {

struct Config {
  float slop = 24;    // pixels a finger may travel and still be a tap
  float notch = 72;   // pixels of vertical travel per wheel notch
  float snap = 40;    // the fat-finger radius, pixels
};

enum class Out : uint8_t { kClick, kDown, kMove, kUp, kWheel };
struct Action {
  Out out = Out::kMove;
  float x = 0, y = 0;  // window pixels (kWheel: the finger)
  int notches = 0;     // kWheel: + = DOWN (mouse_script WheelScrollY's sign)
};

enum class Kind : uint8_t { kNone, kPending, kDrag, kSwipe, kFree };

struct Gesture {
  Kind kind = Kind::kNone;
  int64_t finger = 0;
  float x0 = 0, y0 = 0;  // down point
  float x = 0, y = 0;    // last point
  float wheel_y = 0;     // the y the next notch counts from
};

// The finger went down; `live` = the menu touch acts now (touch_state::MenuTouchLive). A gesture not started live stays ignored to
// its lift.
inline void Down(Gesture& g, int64_t finger, float x, float y, bool live) {
  if (g.kind != Kind::kNone || !live) return;
  g = Gesture{Kind::kPending, finger, x, y, x, y, y};
}

// A move of `finger`; `free_moves` = the colour square is picking.
inline void Move(Gesture& g, const Config& c, int64_t finger, float x, float y, bool free_moves, std::vector<Action>& out) {
  if (g.kind == Kind::kNone || finger != g.finger) return;
  g.x = x, g.y = y;
  if (g.kind == Kind::kPending) {
    const float dx = x - g.x0, dy = y - g.y0;
    if (std::hypot(dx, dy) <= c.slop) return;
    if (free_moves) {
      g.kind = Kind::kFree;
    } else if (std::fabs(dx) >= std::fabs(dy)) {
      g.kind = Kind::kDrag;
      out.push_back({Out::kDown, g.x0, g.y0, 0});
    } else {
      g.kind = Kind::kSwipe;
      g.wheel_y = g.y0;
    }
  }
  switch (g.kind) {
    case Kind::kDrag:
    case Kind::kFree:
      out.push_back({Out::kMove, x, y, 0});
      break;
    case Kind::kSwipe: {
      const int n = int((g.wheel_y - y) / c.notch);  // finger up (y smaller) = + = DOWN
      if (n != 0) {
        g.wheel_y -= float(n) * c.notch;
        out.push_back({Out::kWheel, x, y, n});
      }
      break;
    }
    default:
      break;
  }
}

// The finger lifted (`cancel`: the system took the touch: no click).
inline void Up(Gesture& g, int64_t finger, float x, float y, bool cancel, std::vector<Action>& out) {
  if (g.kind == Kind::kNone || finger != g.finger) return;
  if (g.kind == Kind::kPending && !cancel) out.push_back({Out::kClick, g.x0, g.y0, 0});
  if (g.kind == Kind::kDrag) out.push_back({Out::kUp, cancel ? g.x : x, cancel ? g.y : y, 0});
  g = Gesture{};
}

// The fat-finger snap (Jarrod: "the buttons are a little small"): the point itself when `hit` takes it; else the nearest point on
// two rings (half the radius, then the radius; 8 directions each) that `hit` takes; else the point itself (a tap on nothing).
// `known` = the screen's elements can be hit-tested at all (false: no snap).
template <class Hit>
inline void Snap(const Config& c, bool known, Hit&& hit, float& x, float& y) {
  if (!known || c.snap <= 0 || hit(x, y)) return;
  constexpr float kD = 0.70710678f;
  constexpr float kDir[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {kD, kD}, {-kD, kD}, {kD, -kD}, {-kD, -kD}};
  for (const float r : {c.snap * 0.5f, c.snap}) {
    for (const auto& d : kDir) {
      const float sx = x + d[0] * r, sy = y + d[1] * r;
      if (hit(sx, sy)) {
        x = sx, y = sy;
        return;
      }
    }
  }
}

}  // namespace wwe2k14::touch_menu_core
