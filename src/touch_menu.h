// wwe2k14 - S114 TOUCHMENU: the Android menu touch (docs\research\s114\TOUCH_BRIEF.md items 1-5; Jarrod 2026-12-02 22:0x: "First tap
// to select, second to go in, since the buttons are a little small"). A finger on the menus IS the S114 mouse: SDL's finger events
// become the mouse listener's own events (src\mouse_menu.h Listener: OnMouseMove / OnMouseDown / OnMouseUp / OnMouseWheel), in window
// pixels, so the listener's ToUi letterbox inverse and every path behind it (SmartMenu lists, UI lists, grids, the mixin pages and the
// family hook table, the pause menu, the colour square, value bars, the legend's A / B) serve touch with no second copy of menu logic.
// - The gesture (tap / drag / swipe / the colour square's free moves) is src\touch_menu_core.h (pure, unit-tested).
// - A tap is the mouse's click under the tap policy of src\touch_tap.h: the game's own cursor decides select or enter.
// - The gate: only while touch_state::MenuTouchLive() (lane PADVIS owns it: the virtual pad off the screen, not in a match) at the
//   finger's down; otherwise the finger is left where it goes today (the pad's overlay takes it while shown).
// - One tap is never two inputs: while the menu touch is live, SDL's synthetic mouse copy of a finger (which = SDL_TOUCH_MOUSEID) is
//   dropped by an SDL event filter, so the listener sees the finger once (from here). It still passes while the song picker (lane
//   292, an ImGui view that reads the synthetic mouse) is open, and whenever the menu touch is not live.
// - The Android back gesture is not touched (Jarrod 22:3x: it stays the quick way to close the game): back by touch is a tap on the
//   legend's B, the mouse's LegendClick.
// Android only; on other platforms Install is empty (the PC mouse is untouched).
#pragma once

#if defined(__ANDROID__)

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "mouse_menu.h"
#include "music_picker_ui.h"  // PickerIsOpen
#include "touch_menu_core.h"
#include "touch_state.h"
#include "touch_tap.h"

namespace wwe2k14::touch_menu {

namespace core = touch_menu_core;

// The thresholds in the game's 1280 x 720 units (scaled to the window's picture): a tap's slop, a wheel notch's travel (about one
// list row), the fat-finger radius.
constexpr float kSlopUi = 16, kNotchUi = 48, kSnapUi = 24;

struct Finger {
  uint32_t type = 0;
  int64_t id = 0;
  float nx = 0, ny = 0;  // 0..1 of the window
};

inline core::Gesture& Gs() {  // UI thread only
  static core::Gesture g;
  return g;
}

inline core::Config Cfg(rex::ui::Window* w) {
  const float s = std::min(float(w->GetActualPhysicalWidth()) / mouse_menu::kUiW,
                           float(w->GetActualPhysicalHeight()) / mouse_menu::kUiH);
  return core::Config{kSlopUi * s, kNotchUi * s, kSnapUi * s};
}

// UI thread: the colour square is picking (a finger's moves then move the circle, no button: the mouse's own picking moves).
inline bool ColourPicking() {
  if (!mouse_colour::ColourPage()) return false;
  mouse_colour::Shared& s = mouse_colour::Sh();
  std::lock_guard<std::mutex> lock(s.mu);
  return s.picker.Picking();
}

// UI thread: the screen's elements are the listener's own hit-tested ones (the snap is safe), not a creation page / the pause
// menu / an arena header, whose elements no test here knows (no snap there: a tap off them stays a tap on nothing).
inline bool SnapKnown() {
  using namespace mouse_menu;
  if (MouseTaken() || PauseHasMouse() || mouse_mixin_page::AnyUp() || mouse_cas::Up() || ArenaHeaderUp()) return false;
  const uint32_t sm = SmartMenu();
  return sm && (SlotsUp() || GridUp() || ArenaUp() || UiListsUp() || ListActive(sm));
}
// UI thread: an element of the listener's own paths under the window pixel, in the listener's order (OnMouseDown).
inline bool HitPx(float x, float y) {
  using namespace mouse_menu;
  float ux = 0, uy = 0;
  if (!ToUi(int32_t(x), int32_t(y), ux, uy)) return false;
  if (uy >= kLegendY0 && uy < kLegendY1 &&
      ((ux >= kLegendAX0 && ux < kLegendAX1) || (ux >= kLegendBX0 && ux < kLegendBX1)))
    return true;  // the legend's A / B
  if (mouse_letter_strip::At(ux, uy).ok) return true;  // S112 LETTERTAP: the letter strip (a tap on it is not snapped onto a cell)
  int a = 0, b = 0;
  if (SlotsUp() && !GridUp()) return SlotAt(ux, uy) >= 0;
  if (GridUp()) return CellAt(ux, uy, a, b);
  if (ArenaUp()) return ArenaTileAt(ux, uy, a, b);
  if (UiListsUp()) {
    UiHit h;
    return UiListHit(ux, uy, h);
  }
  uint32_t menu = 0;
  return ItemAt(int32_t(x), int32_t(y), menu) >= 0;
}

// UI thread: one action into the mouse listener, as the window's own mouse events (marked as the touch's: touch_tap::Scope).
inline void Deliver(rex::ui::Window* w, const core::Action& a) {
  using Button = rex::ui::MouseEvent::Button;
  mouse_menu::Listener& l = mouse_menu::L();
  touch_tap::Scope scope;
  const int32_t x = int32_t(a.x), y = int32_t(a.y);
  switch (a.out) {
    case core::Out::kClick: {
      float sx = a.x, sy = a.y;
      core::Snap(Cfg(w), SnapKnown(), HitPx, sx, sy);
      const int32_t px = int32_t(sx), py = int32_t(sy);
      touch_tap::Arm();  // the click below selects or enters by the game's cursor (src\touch_tap.h)
      rex::ui::MouseEvent m(w, Button::kNone, px, py);
      l.OnMouseMove(m);  // (as a pointer arrives before it clicks: mouse_menu Inject's order)
      rex::ui::MouseEvent d(w, Button::kLeft, px, py);
      l.OnMouseDown(d);
      rex::ui::MouseEvent u(w, Button::kLeft, px, py);
      l.OnMouseUp(u);
      if (REXCVAR_GET(wwe2k14_mouse_menus_log))
        REXLOG_INFO("[wwe2k14][touch] tap ({}, {}){}", px, py, (px != x || py != y) ? " (snapped)" : "");
      break;
    }
    case core::Out::kDown: {  // a drag starts: the click-and-hold of the mouse (a value bar, a direct control)
      touch_tap::ArmDrag();  // review TOUCHMENU: the click under it never enters (a sloppy sideways swipe on a list row / cell)
      rex::ui::MouseEvent m(w, Button::kNone, x, y);
      l.OnMouseMove(m);
      rex::ui::MouseEvent d(w, Button::kLeft, x, y);
      l.OnMouseDown(d);
      break;
    }
    case core::Out::kMove: {
      rex::ui::MouseEvent m(w, Button::kNone, x, y);
      l.OnMouseMove(m);
      break;
    }
    case core::Out::kUp: {
      rex::ui::MouseEvent u(w, Button::kLeft, x, y);
      l.OnMouseUp(u);
      break;
    }
    case core::Out::kWheel: {
      touch_tap::Disarm();
      rex::ui::MouseEvent e(w, Button::kNone, x, y, 0, mouse_script::WheelScrollY(a.notches));
      l.OnMouseWheel(e);
      break;
    }
  }
}

// UI thread: one finger event.
inline void OnFinger(const Finger& f) {
  rex::ui::Window* w = mouse_menu::S().window;
  if (!w) return;
  const float x = f.nx * float(w->GetActualPhysicalWidth()), y = f.ny * float(w->GetActualPhysicalHeight());
  core::Gesture& g = Gs();
  std::vector<core::Action> out;
  switch (f.type) {
    case SDL_EVENT_FINGER_DOWN:
      core::Down(g, f.id, x, y, touch_state::MenuTouchLive() && REXCVAR_GET(wwe2k14_mouse_menus));
      break;
    case SDL_EVENT_FINGER_MOTION:
      core::Move(g, Cfg(w), f.id, x, y, g.kind == core::Kind::kPending && ColourPicking(), out);
      break;
    case SDL_EVENT_FINGER_UP:
      core::Up(g, f.id, x, y, false, out);
      break;
    case SDL_EVENT_FINGER_CANCELED:
      core::Up(g, f.id, x, y, true, out);
      break;
    default:
      break;
  }
  for (const core::Action& a : out) Deliver(w, a);
}

// The pushing thread (Android: the Java UI thread): a finger event goes to the UI thread, where the window's mouse events arrive.
inline bool SDLCALL Watch(void*, SDL_Event* e) {
  if (!e) return true;
  const uint32_t t = e->type;
  if (t != SDL_EVENT_FINGER_DOWN && t != SDL_EVENT_FINGER_UP && t != SDL_EVENT_FINGER_MOTION && t != SDL_EVENT_FINGER_CANCELED)
    return true;
  if (e->tfinger.touchID == SDL_MOUSE_TOUCHID) return true;  // a mouse's copy as a finger: the mouse itself reaches the listener
  const Finger f{t, int64_t(e->tfinger.fingerID), e->tfinger.x, e->tfinger.y};
  if (auto& post = mouse_menu::UiPoster(); post) post([f] { OnFinger(f); });
  return true;
}

// The SDL event filter (the pushing thread): false drops the event. SDL's mouse copy of a finger is dropped while the menu touch is
// live (Watch above delivers the finger itself); the filter that was set before (none in this build) decides everything else.
struct Chain {
  SDL_EventFilter filter = nullptr;
  void* userdata = nullptr;
};
inline Chain& Prev() {
  static Chain c;
  return c;
}
inline bool SDLCALL Filter(void*, SDL_Event* e) {
  if (e) {
    SDL_MouseID which = 0;
    bool mouse = true;
    switch (e->type) {
      case SDL_EVENT_MOUSE_MOTION: which = e->motion.which; break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
      case SDL_EVENT_MOUSE_BUTTON_UP: which = e->button.which; break;
      case SDL_EVENT_MOUSE_WHEEL: which = e->wheel.which; break;
      default: mouse = false; break;
    }
    if (mouse && which == SDL_TOUCH_MOUSEID && touch_state::MenuTouchLive() && REXCVAR_GET(wwe2k14_mouse_menus) &&
        !music_picker::PickerIsOpen())
      return false;
  }
  const Chain& p = Prev();
  return p.filter ? p.filter(p.userdata, e) : true;
}

// From ReXApp's installs, after mouse_menu::Install (UI thread: the listener, its window and the UI poster exist).
inline void Install() {
  static bool installed = false;  // (OnCreateDialogs or OnPostSetup: once)
  if (installed) return;
  installed = true;
  // The direct controls' steps (TOUCH_BRIEF item 3: one touch): the colour square's open / lock / revert, the CAS tabs.
  touch_tap::RegisterDirect(reinterpret_cast<const void*>(&mouse_colour::OpenStep));
  touch_tap::RegisterDirect(reinterpret_cast<const void*>(&mouse_colour::AStep));
  touch_tap::RegisterDirect(reinterpret_cast<const void*>(&mouse_colour::BStep));
  touch_tap::RegisterDirect(reinterpret_cast<const void*>(&mouse_cas_go::Step));
  // the on-screen keyboard's keys (item 3: one tap types; KbdClick arms KbdStep = walk to the key, then its accept)
  touch_tap::RegisterDirect(reinterpret_cast<const void*>(&mouse_frontend_sdk::KbdStep));
  Chain& p = Prev();
  if (!SDL_GetEventFilter(&p.filter, &p.userdata)) p = Chain{};
  SDL_SetEventFilter(&Filter, nullptr);
  if (!SDL_AddEventWatch(&Watch, nullptr)) {
    REXLOG_WARN("[wwe2k14][touch] menu touch: SDL_AddEventWatch failed ({}); fingers stay SDL's mouse copy", SDL_GetError());
    SDL_SetEventFilter(p.filter, p.userdata);
    return;
  }
  REXLOG_INFO("[wwe2k14][touch] menu touch installed: a tap selects, a tap on the selection enters; swipes scroll, drags slide "
              "(live while the virtual pad is hidden on the menus)");
}

}  // namespace wwe2k14::touch_menu

#else

namespace wwe2k14::touch_menu {
inline void Install() {}
}  // namespace wwe2k14::touch_menu

#endif  // __ANDROID__
