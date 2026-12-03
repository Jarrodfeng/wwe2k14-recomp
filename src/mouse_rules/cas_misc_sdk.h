// wwe2k14 - S114 CASMISC: the cas_misc family's pointer code (SDK side; src\mouse_creation.h includes this file when it exists):
// the Create a Superstar LOGO PLACEMENT tool (unit 26139, page 0x821C1370; docs\research\s114\CASMISC.md, LOGODRAG.md). The decisions
// are pure and host-tested (src\mouse_rules\cas_misc.h LogoDrag / AimBits / SizePick / WheelSize). The page that has the input is the
// one the mixin stepper noted at its fill (its registration row cas_logo_place in cas_misc.inc carries no cells).
//   - A drag (left button held) AIMS the logo (S114 LOGODRAG): the target = the position at the press + the pointer's travel (cas_misc.h
//     LogoDrag; OnClick anchors it, the release ends it: mouse_creation OnRelease calls OnRelease here), re-aimed on every held move.
//     Each fill of the tool's mixin presses the page's own move bits toward it (sub_83405340: 3 texels a press, x and y in one pass),
//     read against the live position words, until it is within half a step; then the action ends.
//   - The wheel sizes it through the page's own d-pad size presses (sub_83405228): a notch up = one taller + one wider.
//   - A click on the tool takes the event and presses nothing but anchors the drag (A would leave the tool; the pad's A still does).
//   - The aim and the size counters belong to the armed action: an event that finds it no longer live (spent, replaced by another
//     arm, expired after the tool stopped filling, dropped for a script) starts from nothing, so what a closed tool left never presses
//     on a later visit.
//   - A hover aims nothing.
// Each drag / wheel logs one line: "[wwe2k14][mouse_logo_place] drag|wheel: target x X y Y size h H w W".
#pragma once

#include <cstdint>

#include "../mouse_ask.h"  // S114 ARMSERIAL: the target and the size presses as words with their source and serial

namespace wwe2k14::mouse_cas_misc {

namespace mr = mouse_mixin_page_rules;
namespace cm = mouse_mixin_page_rules::cas_misc;

// UI thread -> game thread, each ONE mouse_ask word with who armed it (S114 ARMSERIAL; four atomics before: a target, a counter
// bumped after it and the walk's mark): the drag's target (cas_misc.h PackLogoAim: x and y wrapped into the region; act 1 while
// the walk is on: the walk drops the word it read once there, so a re-aim stored since, a new word, stays on), and the wheel's size
// presses still to make (0 height, 1 width), signed.
inline mouse_ask::AskCell g_aim;
inline mouse_ask::CountCell g_size[2];
inline cm::LogoDrag g_drag;  // UI thread only (OnClick / OnDrag / OnRelease)

// The logo tool's mixin when it has the input now, 0 when not.
inline uint32_t Mixin() {
  mouse_mixin_page::Env e;
  mr::State& s = mouse_mixin_page::S();
  if (!mr::Up(s, e)) return 0;
  const mr::Rule* r = mr::InputRule(s);
  const uint32_t obj = s.obj.load();
  return r && r->page_vt == cm::kLogoPage && r->page_off == cm::kLogoMixinOff && obj > cm::kLogoMixinOff ? obj : 0;
}
inline bool Up() { return Mixin() != 0; }

// The tool's live position (x, y) and the region's wraps, from its mixin.
inline void Position(uint32_t mixin, int& x, int& y, int& wx, int& wy) {
  const uint32_t page = mixin - cm::kLogoMixinOff;
  const uint32_t w = mouse_hit::Word(page + cm::kLogoPos);
  x = int(w >> 16), y = int(w & 0xFFFFu);
  wx = int(mouse_hit::Word(page + cm::kLogoWrapX)), wy = int(mouse_hit::Word(page + cm::kLogoWrapY));
}

// Game thread (mouse_press's fill post-hook): the move bits toward the target (both axes) and one size press.
inline uint32_t LogoStep(uint32_t mixin, bool& done) {
  const mouse_ask::Ask aim = g_aim.Load();  // the target and who aimed it, one load
  if (!mixin || mouse_hit::Word(mixin - cm::kLogoMixinOff) != cm::kLogoPage) {  // the tool closed: drop what is left, as read
    g_aim.ClearIf(aim);
    for (auto& c : g_size) c.ClearIf(c.Load());
    done = true;
    return 0;
  }
  uint32_t bits = 0;
  if (aim.select()) {
    int x = 0, y = 0, wx = 0, wy = 0;
    Position(mixin, x, y, wx, wy);
    bool end = false;  // arrived, or the pad moved the logo this tick (cas_misc.h WalkBits: the walk yields to the pad)
    bits = cm::WalkBits(mouse_hit::Word(mixin + mouse_press::kPressWord), x, y, wx, wy, cm::LogoAimX(aim.target),
                        cm::LogoAimY(aim.target), end);
    if (end) g_aim.ClearIf(aim);  // (a re-aim since is another word: it stays on)
  }
  int now[2] = {g_size[0].Load().n, g_size[1].Load().n};
  int which = -1, unit = 0;
  bits |= cm::SizePick(now, which, unit);
  if (which >= 0) g_size[which].SpendOne();  // one press toward 0 (`unit` is the sign of what was read)
  // (an event that arms after these loads also re-arms the press, a new serial: the sink's done-clear keeps it)
  done = !g_aim.Load().select() && !g_size[0].Load().n && !g_size[1].Load().n;
  return bits;
}

// UI thread: before an event, an action that is no longer live is stale (the tool closed, another action armed, a script dropped
// it): its aim and size presses end, so only this visit's events press.
inline void Fresh(uint32_t m) {
  if (mouse_press::Live(m)) return;
  g_aim.Clear();
  for (auto& c : g_size) c.Clear();
}
inline void Arm(uint32_t m, const char* what) {
  mouse_press::Arm(m, &LogoStep);
  const mouse_ask::Ask a = g_aim.Load();
  REXLOG_INFO("[wwe2k14][mouse_logo_place] {}: target x {} y {} size h {} w {}", what, a.select() ? cm::LogoAimX(a.target) : -1,
              a.select() ? cm::LogoAimY(a.target) : -1, g_size[0].Load().n, g_size[1].Load().n);
}

inline bool OnDrag(float ux, float uy) {
  const uint32_t m = Mixin();
  if (!m) return false;
  int x = 0, y = 0, wx = 0, wy = 0, tx = 0, ty = 0;
  Position(m, x, y, wx, wy);
  if (g_drag.Aim(ux, uy, x, y, tx, ty)) {
    Fresh(m);
    g_aim.Click(mouse_ask::Ask{cm::PackLogoAim(tx, ty, wx, wy), 1}, mouse_script::ArmedBy());  // x, y and the source: one store
    Arm(m, "drag");
  }
  return true;
}

inline bool OnWheel(int detents) {
  const uint32_t m = Mixin();
  if (!m || !detents) return false;
  const int n = cm::WheelSize(detents);
  Fresh(m);
  for (auto& c : g_size) c.Add(n, mouse_script::ArmedBy(), -mouse_ask::CountCell::kNoLimit, mouse_ask::CountCell::kNoLimit);
  Arm(m, "wheel");
  return true;
}

// The left button went down on the tool: the drag starts here, from the live position, or from the target of a walk still on
// (cas_misc.h DragBase: a re-grab keeps the travel the walk has not made yet).
inline bool OnClick(float ux, float uy) {
  const uint32_t m = Mixin();
  if (!m) return false;
  int x = 0, y = 0, wx = 0, wy = 0;
  Position(m, x, y, wx, wy);
  const mouse_ask::Ask a = g_aim.Load();
  const bool walking = mouse_press::Live(m) && a.select();
  g_drag.Start(ux, uy, cm::DragBase(walking, cm::LogoAimX(a.target), x), cm::DragBase(walking, cm::LogoAimY(a.target), y));
  return true;
}
// UI thread: the left button's release (src\mouse_creation.h OnRelease): the drag ends (the walk still reaches its last target).
inline void OnRelease() { g_drag.End(); }

}  // namespace wwe2k14::mouse_cas_misc
