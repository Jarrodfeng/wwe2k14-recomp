// wwe2k14 - S111 MOUSECONFIRM: the mouse in the in-match questions the pause menu opens (Jarrod: left = advance, right =
// BACK, the pause menu included, gameplay controls never). docs\systems\menu_ui.md section 4; the rules:
// src\mouse_question_rules.h; the pause menu itself: src\mouse_pause.h; the router between the two: src\mouse_ingame.h.
//
// The same machinery as the pause: bits ORed into the question's own list widget's press word +76 at its own fill (the
// post-hook of sub_824097A0 in src\mouse_pause.h calls OnFill), so a press lands only while that widget has the input, on
// the pad it listens to, in one tick, through the game's own move / accept / back:
//   - the YES / NO confirms (RESTART MATCH, QUIT MATCH, NEXT MOMENT, NEXT MATCH / SHOW, the replay save prompts): a
//     horizontal widget (LEFT / RIGHT walk), rows = the two buttons of DrawQuitMatch;
//   - the ON / OFF questions (VISUAL PRESENTATION) and the value questions (HUD / CONTROLS per player; a click on the
//     value steps it LEFT / RIGHT, elsewhere on the row is the accept): vertical widgets;
//   - any other in-match menu under the pause (MATCH INFORMATION's pages, the replay prompts): the wheel and the back only.
// Right click = bit 32 only where the menu's B is the base's cancel report (the game's own B: under the pause the pause
// flow's cancel step sub_8235BC90 rebuilds the page the question came from; the replay host's save prompts sub_823891A8
// and the match 2D step's NEXT MATCH confirm sub_8234F698 report to their own flows); elsewhere nothing. Gated like the
// pause: the pause is up ([[0x836F2E74]+308] == 1) and
// the widget filled in the last 10 frames. Off with --wwe2k14_mouse_menus=false (OnFill returns).
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>

#include <algorithm>
#include <atomic>
#include <cstdint>

#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "input_script.h"           // g_mouse_user
#include "mouse_hit.h"              // Word (checked guest reads)
#include "mouse_pause_rules.h"      // the widget words, the pad, LineBand, Toward
#include "mouse_question_core.h"    // the ask, the press step, the hover memory (pure, unit-tested)
#include "mouse_question_rules.h"   // the question kinds, their rows, the axis
#include "touch_tap.h"              // S114 TOUCHMENU: the touch tap policy at this press sink

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus);
REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_question {

namespace pr = mouse_pause_rules;
namespace qr = mouse_question_rules;

namespace qc = mouse_question_core;

constexpr uint64_t kSeenFrames = qc::kSeenFrames;

struct State {
  // Game thread -> UI thread: the question whose widget filled last and its kind (its fill frame: c.seen).
  std::atomic<uint32_t> menu{0}, widget{0}, vtable{0};
  std::atomic<int> kind{0};
  std::atomic<bool> back_ok{false};
  // The ask, wheel, back, hover memory and press step (src\mouse_question_core.h).
  qc::StateT<> c;
};

inline State& S() {
  static State s;
  return s;
}

inline uint32_t Rd(uint32_t a) { return mouse_hit::Word(a); }
inline auto Reader() {
  return [](uint32_t a) { return mouse_hit::Word(a); };
}

inline bool PauseUp() {
  const uint32_t m2d = Rd(pr::kMatch2dPtr);
  return m2d && Rd(m2d + pr::kMatch2dState) == pr::kPauseUp;
}

// UI thread: a question's widget has the input now (it filled lately and the object still has the class it had: an
// answer or a cancel deletes it at once, sub_8235BC90, and the destructor leaves the base's vtable).
inline bool Up() {
  const State& s = S();
  const uint32_t menu = s.menu.load();
  const uint64_t seen = s.c.seen.load(), now = g_guest_frame.load(std::memory_order_relaxed);
  return menu && Rd(menu) == s.vtable.load() && seen && now <= seen + kSeenFrames && PauseUp();
}

struct Hit {
  int row = -1;
  uint32_t act = 0;
};

// UI thread: the question row drawn under the game-screen point and the press a click there asks for (row -1: none).
inline Hit HitAt(float ux, float uy) {
  const State& s = S();
  const uint32_t menu = s.menu.load(), w = s.widget.load();
  if (!menu || qr::MenuOf(w, Reader()) != menu) return {};
  const qr::RowSet set = qr::Rows(qr::Kind(s.kind.load()), menu, Rd(w + qr::kWidgetCount), Reader());
  if (set.rows <= 0) return {};
  const uint32_t g2d = Rd(pr::kGame2dPtr), layout = g2d ? Rd(g2d + pr::kGame2dLayout) : 0;
  if (!layout || Rd(layout + pr::kLayoutRemap) != 0) return {};
  const uint32_t records = Rd(layout + pr::kLayoutRecords), elements = Rd(layout + pr::kLayoutElements);
  const uint32_t element_count = Rd(layout + pr::kLayoutElementCount);
  if (!records || !elements) return {};
  const uint32_t node = records + set.record * pr::kRecordStride;
  if (Rd(node + pr::kNodeSkip) != 0) return {};  // (the record is not drawn: sub_823BEE70 skips it)
  for (int j = 0; j < set.rows && j < pr::kMaxRows; ++j) {
    pr::Band row, value;
    for (int k = 0; k < set.parts; ++k) {
      const uint32_t index = set.first[k] + set.step[k] * uint32_t(j);
      if (index >= element_count) continue;
      const uint32_t e = elements + index * pr::kElementStride;
      if (Rd(e + pr::kElemHidden) != 0) continue;  // not drawn this frame
      const pr::Band b = pr::LineBand(node, e, Reader());
      row = qr::Union(row, b);
      if (k == set.value_part) value = b;
    }
    if (row.Contains(ux, uy)) return {j, qr::ClickAct(value, ux)};
  }
  return {};
}

// The real guest for the core: checked reads, the cursor store.
struct GuestEnv {
  uint32_t Rd(uint32_t a) const { return mouse_hit::Word(a); }
  void Store(uint32_t a, uint32_t v) const {
    rex::memory::store_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(a), v);
  }
};

// UI thread: what the hovered row is read from now (the core forgets the row when it changes).
inline qc::ListKey KeyOf() {
  const State& s = S();
  qc::ListKey k;
  k.menu = s.menu.load(), k.widget = s.widget.load(), k.epoch = s.c.epoch.load();
  if (k.widget) k.rows = Rd(k.widget + qr::kWidgetCount);
  return k;
}

// Game thread, after the fill sub_824097A0(widget, pad object) of an in-match list widget (src\mouse_pause.h's hook).
inline void OnFill(uint32_t w, uint32_t pad_object) {
  if (!REXCVAR_GET(wwe2k14_mouse_menus) || !w) return;
  const uint32_t menu = qr::MenuOf(w, Reader());
  const qr::Kind kind = qr::KindOf(menu, w, Reader());
  if (kind == qr::Kind::kNone) return;
  const int pad = pr::WantedPad(int32_t(Rd(w + pr::kWidgetPad)), g_mouse_user.load(std::memory_order_relaxed));
  if (!pad_object || pad_object != pr::PadObject(Reader(), pad) || !PauseUp()) return;
  State& s = S();
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  const uint32_t prev_widget = s.c.logged_widget;
  if (qc::NoteFill(s.c, w, frame) && w != prev_widget)  // (the asks lapsed: made for an input this widget no longer had)
    REXLOG_INFO("[wwe2k14][mouse] question {:08X} kind {} has the input (pad {}, {} rows, back {})", menu, int(kind), pad,
                int32_t(Rd(w + qr::kWidgetCount)), qr::BackIsCancel(menu, Reader()) ? "B" : "none");
  s.menu = menu;
  s.vtable = Rd(menu);
  s.widget = w;
  s.kind = int(kind);
  s.back_ok = qr::BackIsCancel(menu, Reader());
  s.c.seen = frame;
  GuestEnv env;
  // S111 ARMSRC2; S114 TOUCHMENU: a touch tap's walk drops the accept after it (src\touch_tap.h: select, not enter)
  const uint32_t bits = touch_tap::Filter(qc::Step(s.c, env, w, qr::Horizontal(Rd(w)), frame, g_input_script.Busy()),
                                          touch_tap::kMoveBits, touch_tap::kAcceptBit);
  if (!bits) return;
  uint8_t* word = REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(w + pr::kWidgetPress);
  rex::memory::store_and_swap<uint32_t>(word, rex::memory::load_and_swap<uint32_t>(word) | bits);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] question frame {}: press word {:X} (cursor {}, target {})", frame, bits,
                int32_t(Rd(w + pr::kWidgetCursor)), s.c.ask.Load().target);
}

// UI thread (src\mouse_ingame.h, while Up()): the pointer moved; inside = it is on the game picture at (ux, uy).
inline void Hover(bool inside, float ux, float uy) {
  State& s = S();
  const int row = inside ? HitAt(ux, uy).row : -1;
  if (!qc::Hover(s.c, KeyOf(), row)) return;  // only a move onto another row moves the cursor; a pending click wins
  if (REXCVAR_GET(wwe2k14_mouse_menus_log) && row >= 0)
    REXLOG_INFO("[wwe2k14][mouse] question pointer game ({:.0f}, {:.0f}): row {}", ux, uy, row);
}

// UI thread: a left click; on a row the cursor goes there and the game's accept (or the value step) follows.
inline void Click(bool inside, float ux, float uy) {
  const Hit h = inside ? HitAt(ux, uy) : Hit{};
  if (h.row < 0) return;
  qc::Click(S().c, KeyOf(), h.row, h.act);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] question click: row {} press {:X}", h.row, h.act);
}

// UI thread: the right click's BACK (the question's own B, where B is the base's cancel report). True when taken.
inline bool Back() {
  if (!Up() || !S().back_ok.load()) return false;
  qc::Back(S().c);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log)) REXLOG_INFO("[wwe2k14][mouse] question right click: back");
  return true;
}

// UI thread: wheel notches (+ = DOWN, or RIGHT on a horizontal widget).
inline void Wheel(int detents) {
  qc::Wheel(S().c, detents);
}

}  // namespace wwe2k14::mouse_question
