// wwe2k14 - S111 MOUSEVERBS: the input script's mouse verbs, pure part (no game, no SDK): the verb parse, the script's own pointer,
// the window-pixel <-> game-screen conversion, the event-source gate and the source each arm carries in its word (ArmedBy,
// src\mouse_ask.h). Unit: tools\input_scripts\mouse_script_unit.cpp.
//
//   mouse_move X Y               the pointer moves to (X, Y) in the game's 1280 x 720 screen (the space the menus' boxes and every
//                                src\mouse_menu.h hit test use after ToUi), the same OnMouseMove a real move is
//   mouse_click left|right [X Y] a click (with X Y: the pointer moves there first); the same OnMouseDown a real click is. A click
//                                with no X Y needs an earlier mouse_move / mouse_click with a position
//   mouse_wheel N                N notches, + = DOWN (as the listener reads a real wheel); the same OnMouseWheel
// Delivery (src\mouse_menu.h Inject): on the UI thread, where the window's real mouse events arrive, into the same Listener. The event
// is marked SCRIPTED for the length of that one call (Scope): while a script runs the listener drops an OS mouse event (a stray real
// mouse must not disturb a pad route) and lets a scripted one through. The mark is per event, never a switch.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

#include "mouse_ask.h"  // S111 ARMATOMIC: the armed words carry their source (mouse_ask::Src)

namespace wwe2k14::mouse_script {

constexpr float kUiW = 1280.0f, kUiH = 720.0f;  // the game's screen: the space of every box and hit test
constexpr int kScrollPerDetent = 120;           // rex::ui::MouseEvent::kScrollPerDetent (Windows WHEEL_DELTA)
constexpr int kMaxNotches = 50;

enum class Kind { kMove, kClick, kWheel };

struct Verb {
  Kind kind = Kind::kMove;
  float ux = 0, uy = 0;   // game-screen point (move; click with a position)
  bool has_xy = false;    // click: X Y given
  bool right = false;     // click: the right button
  int notches = 0;        // wheel: + = DOWN
};

inline bool IsVerb(const std::string& cmd) { return cmd == "mouse_move" || cmd == "mouse_click" || cmd == "mouse_wheel"; }

namespace detail {
inline bool Num(std::istringstream& in, float& v) {
  std::string t;
  if (!(in >> t)) return false;
  char* end = nullptr;
  const double d = std::strtod(t.c_str(), &end);
  if (!end || *end != 0 || !std::isfinite(d)) return false;
  v = float(d);
  return true;
}
inline bool InScreen(float x, float y) { return x >= 0 && y >= 0 && x < kUiW && y < kUiH; }
}  // namespace detail

// The parse (at script load): `cmd` = the verb, `args` = the rest of the line. false = `why` says the shape.
inline bool Parse(const std::string& cmd, const std::string& args, Verb& v, std::string& why) {
  std::istringstream in(args);
  std::string extra;
  v = Verb{};
  if (cmd == "mouse_move") {
    v.kind = Kind::kMove;
    v.has_xy = true;
    if (!detail::Num(in, v.ux) || !detail::Num(in, v.uy) || (in >> extra)) {
      why = "mouse_move X Y (game screen 1280 x 720)";
      return false;
    }
  } else if (cmd == "mouse_click") {
    v.kind = Kind::kClick;
    std::string b;
    if (!(in >> b) || (b != "left" && b != "right")) {
      why = "mouse_click left|right [X Y] (game screen 1280 x 720)";
      return false;
    }
    v.right = b == "right";
    std::string first;
    const std::streampos at = in.tellg();
    if (in >> first) {
      in.clear(), in.seekg(at);
      v.has_xy = true;
      if (!detail::Num(in, v.ux) || !detail::Num(in, v.uy) || (in >> extra)) {
        why = "mouse_click left|right [X Y] (game screen 1280 x 720)";
        return false;
      }
    }
  } else if (cmd == "mouse_wheel") {
    v.kind = Kind::kWheel;
    float n = 0;
    if (!detail::Num(in, n) || (in >> extra) || n != std::floor(n) || n == 0 || std::fabs(n) > kMaxNotches) {
      why = "mouse_wheel N (a whole number of notches, 1..50 either way, + = DOWN)";
      return false;
    }
    v.notches = int(n);
    return true;
  } else {
    why = "not a mouse verb";
    return false;
  }
  if (v.has_xy && !detail::InScreen(v.ux, v.uy)) {
    why = "the point is outside the game screen (0..1279 x 0..719)";
    return false;
  }
  return true;
}

// The script's own pointer (game thread, as the steps run): a click with no position uses the last one.
struct Pointer {
  bool has = false;
  float ux = 0, uy = 0;
  // Fills v's point for a move / click; false = a click with no position and none before.
  bool Resolve(Verb& v, std::string& why) {
    if (v.kind == Kind::kWheel) return true;
    if (v.has_xy) {
      has = true, ux = v.ux, uy = v.uy;
      return true;
    }
    if (!has) {
      why = "mouse_click without X Y before any mouse_move / positioned mouse_click";
      return false;
    }
    v.ux = ux, v.uy = uy, v.has_xy = true;
    return true;
  }
};

// Window pixel -> game screen. `plain` = the picture fills the window (no letterbox, no wide / tall factor); else it is the centred
// 16:9 (src\mouse_menu.h ToUi). The caller tests the range.
inline void PixelToUi(float x, float y, float ww, float wh, bool plain, float& ux, float& uy) {
  if (plain) {
    ux = x * kUiW / ww, uy = y * kUiH / wh;
  } else {
    const float k = std::min(ww / kUiW, wh / kUiH), ox = (ww - kUiW * k) / 2, oy = (wh - kUiH * k) / 2;
    ux = (x - ox) / k, uy = (y - oy) / k;
  }
}
// ... and back: the window pixel (rounded) a game-screen point sits on.
inline void UiToPixel(float ux, float uy, float ww, float wh, bool plain, int32_t& x, int32_t& y) {
  float fx, fy;
  if (plain) {
    fx = ux * ww / kUiW, fy = uy * wh / kUiH;
  } else {
    const float k = std::min(ww / kUiW, wh / kUiH), ox = (ww - kUiW * k) / 2, oy = (wh - kUiH * k) / 2;
    fx = ux * k + ox, fy = uy * k + oy;
  }
  x = int32_t(std::lround(fx)), y = int32_t(std::lround(fy));
}

// The delivery seam (game thread): set by src\mouse_menu.h Install to its Inject, stored LAST there (after the window and the UI
// poster), so a step that loads it sees both. Null = no listener installed.
using InjectFn = bool (*)(Verb v, Pointer& pointer, std::string& why);
inline std::atomic<InjectFn> g_inject{nullptr};

// The wheel's event value for N notches (+ = DOWN; the listener reads detents = -scroll_y / kScrollPerDetent).
inline int32_t WheelScrollY(int notches) { return -notches * kScrollPerDetent; }

// ---- the event source
// True while a scripted event is being delivered, on the delivering (UI) thread only. A real OS event never sees it set.
inline bool& ScriptedFlag() {
  static thread_local bool f = false;
  return f;
}
struct Scope {
  Scope() { ScriptedFlag() = true; }
  ~Scope() { ScriptedFlag() = false; }
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;
};
inline bool Scripted() { return ScriptedFlag(); }

// The listener's gate: the mouse is held back (true) when the keyboard-as-pad mapping owns it, or a script runs and this event is
// an OS event. A scripted event passes the script; it never passes the keyboard mapping's hold.
inline bool Held(bool mnk_mouse, bool script_busy, bool scripted) { return mnk_mouse || (script_busy && !scripted); }

// ---- the armed state's source (S111 MOUSEVERBS review; S111 ARMATOMIC)
// What a mouse event arms (a target, a click, wheel notches, a header / page press, a back) a per-frame step spends later on the
// game thread. The source of the event is part of the word it arms (src\mouse_ask.h cells: the value and its source in ONE store /
// exchange, read in one load), so a step never sees one without the other; a hover the ask refuses writes nothing, source included.
// While a script runs the step drops what the OS mouse armed (a leftover from before the script: the OS mouse cannot arm while one
// runs, Held above), only if the word is still the one it read (mouse_ask::Unheld), and spends what the script's own events armed.
// Per word and per arm, never a process-wide switch: an OS leftover in another group, or in a later pad-only script, stays held.
inline bool StepHolds(bool script_busy, bool armed_by_script) { return script_busy && !armed_by_script; }
// UI thread: the source of the event being delivered (a scripted one inside Scope), for the word it arms.
inline mouse_ask::Src ArmedBy() { return Scripted() ? mouse_ask::Src::kScript : mouse_ask::Src::kOs; }

}  // namespace wwe2k14::mouse_script
