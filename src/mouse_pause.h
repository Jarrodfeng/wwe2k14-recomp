// wwe2k14 - S111 MOUSEPAUSE: the mouse in the in-match pause menu (Jarrod: the pause menu gets the mouse, the gameplay
// controls do not). docs\systems\menu_ui.md section 4; the rules: src\mouse_pause_rules.h; the state machine (the asks, their
// lifetime, the press step, the hover memory): src\mouse_pause_core.h (host-unit tested); this file is its SDK layer.
//
// Hover moves the game's own cursor onto the row under the pointer, a left click on a row is the game's accept there, the
// wheel is UP / DOWN and a right click is the pause's own back (Back(), shared with the right-click-back layer): all of it as
// bits ORed into the pause list widget's own press word +76 at its own fill, a post-hook of sub_824097A0 (called by
// sub_8240A510 from the widget's tick sub_8240AB58, which then dispatches the word in the same tick: sub_82409588). So a
// press lands only while the pause menu's widget has the input (the tick's gates), on the pad the pause listens to (the one
// that opened it, widget +20), in exactly one tick, through the game's own move / accept / back:
//   - B (bit 32) = the listener's slot 5 sub_82383B58: with a page pushed it pops the page, on the main list it reports a
//     cancel and the flow's cancel step sub_8235BC90 (flow state 0) closes the pause (sub_8235B948): the screen's back.
//   - A (bit 16) on a greyed row (row word 0 set) is refused by the dispatch itself (the owner's sound slot): the game's rule.
//   - UP / DOWN go through the mover sub_82409D10 (wraps, +128) and the move listener sub_82390FA8 (skips rows not drawn).
// Gated: the menu is the pause menu (vtable 0x8200D898) and the match 2D state [[0x836F2E74]+308] is 1 (pause up); in play
// the mouse presses nothing (a pad B there is a game move). The rows' boxes are the layout elements the row draw
// sub_82383C48 used this frame (mouse_pause_rules.h LineBand). Off with --wwe2k14_mouse_menus=false (the hook body returns).
#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include <algorithm>
#include <atomic>
#include <cstdint>

#include "frame_stats.h"         // g_guest_frame
#include "input_script.h"        // g_mouse_user
#include "mouse_hit.h"           // Word (checked guest reads)
#include "mouse_pause_core.h"    // the state machine
#include "mouse_pause_rules.h"   // the pause menu's widget, rows, boxes and walk
#include "mouse_question.h"      // S111 MOUSECONFIRM: the questions the pause opens (their OnFill, called by the hook below)
#include "touch_tap.h"           // S114 TOUCHMENU: the touch tap policy at this press sink

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus);
REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_pause {

namespace pr = mouse_pause_rules;
namespace core = mouse_pause_core;

using State = core::StateT<>;

inline State& S() {
  static State s;
  return s;
}

// The live guest: checked reads, the cursor store, the guest frame, the mouse's pad.
struct LiveEnv {
  uint32_t Rd(uint32_t a) const { return mouse_hit::Word(a); }
  void Store(uint32_t a, uint32_t v) const {
    rex::memory::store_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(a), v);
  }
  uint64_t Frame() const { return g_guest_frame.load(std::memory_order_relaxed); }
  int MouseUser() const { return g_mouse_user.load(std::memory_order_relaxed); }
};

inline uint32_t Rd(uint32_t a) { return mouse_hit::Word(a); }
inline auto Reader() {
  return [](uint32_t a) { return mouse_hit::Word(a); };
}

// UI thread: the pause menu has the input now (core::Up).
inline bool Up() {
  LiveEnv e;
  return core::Up(S(), e);
}

// UI thread: the pause menu row drawn under the game-screen point, or -1.
inline int RowAt(float ux, float uy) {
  const uint32_t menu = S().menu.load();
  if (!menu || Rd(menu) != pr::kPauseMenuVtable) return -1;
  const uint32_t g2d = Rd(pr::kGame2dPtr), layout = g2d ? Rd(g2d + pr::kGame2dLayout) : 0;
  if (!layout || Rd(layout + pr::kLayoutRemap) != 0) return -1;
  const uint32_t records = Rd(layout + pr::kLayoutRecords), elements = Rd(layout + pr::kLayoutElements);
  const int element_count = int(Rd(layout + pr::kLayoutElementCount));
  if (!records || !elements) return -1;
  const pr::RowSet set = pr::PickRowSet(Rd(menu + pr::kMenuStory), Rd(menu + pr::kMenuPageKind));
  const uint32_t node = records + set.record * pr::kRecordStride;
  if (Rd(node + pr::kNodeSkip) != 0) return -1;  // (the record is not drawn: sub_823BEE70 skips it)
  for (int j = 0; j < pr::kRowsPerSet && int(set.first) + j < element_count; ++j) {
    const uint32_t e = elements + (set.first + uint32_t(j)) * pr::kElementStride;
    if (Rd(e + pr::kElemHidden) != 0) continue;  // no row drawn on it this frame
    if (pr::LineBand(node, e, Reader()).Contains(ux, uy)) return pr::RowOfLine(menu, Reader(), j);
  }
  return -1;
}

// Game thread, after the fill sub_824097A0(widget, pad object) of an in-match list widget.
inline void OnFill(uint32_t w, uint32_t pad_object) {
  if (!REXCVAR_GET(wwe2k14_mouse_menus) || !w) return;
  LiveEnv e;
  State& s = S();
  const core::FillResult r = core::OnFill(s, e, w, pad_object, g_input_script.Busy());  // S111 ARMSRC2
  if (!r.menu) return;
  if (r.new_menu)
    REXLOG_INFO("[wwe2k14][mouse] pause menu {:08X} has the input (pad {}, {} rows)", r.menu, r.pad,
                int32_t(Rd(r.menu + pr::kMenuRowCount)));
  // S114 TOUCHMENU: a touch tap's walk drops the accept after it (src\touch_tap.h: select, not enter)
  const uint32_t bits = touch_tap::Filter(r.bits, touch_tap::kMoveBits, touch_tap::kAcceptBit);
  if (!bits) return;
  uint8_t* word = REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(w + pr::kWidgetPress);
  rex::memory::store_and_swap<uint32_t>(word, rex::memory::load_and_swap<uint32_t>(word) | bits);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] pause frame {}: press word {:X} (cursor {}, target {})", e.Frame(), bits,
                int32_t(Rd(w + pr::kWidgetCursor)), s.ask.Load().target);
}

// UI thread (src\mouse_menu.h Listener, while Up()): the pointer moved; inside = it is on the game picture at (ux, uy).
inline void Hover(bool inside, float ux, float uy) {
  LiveEnv e;
  const int row = inside ? RowAt(ux, uy) : -1;
  if (core::Hover(S(), e, row) && REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] pause pointer game ({:.0f}, {:.0f}): row {}", ux, uy, row);
}

// UI thread: a left click; on a row the cursor goes there and the game's accept follows. Empty space: nothing.
inline void Click(bool inside, float ux, float uy) {
  const int row = inside ? RowAt(ux, uy) : -1;
  if (row < 0) return;
  LiveEnv e;
  core::Click(S(), e, row);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log)) REXLOG_INFO("[wwe2k14][mouse] pause click: row {}", row);
}

// UI thread: the right click's BACK in the pause (the game's own B of the pause widget: pop the page, or close the pause on
// the main list). True when the pause took it; false when no pause menu has the input (nothing pressed).
inline bool Back() {
  LiveEnv e;
  if (!core::Back(S(), e)) return false;
  if (REXCVAR_GET(wwe2k14_mouse_menus_log)) REXLOG_INFO("[wwe2k14][mouse] pause right click: back");
  return true;
}

// UI thread: wheel notches (+ = DOWN).
inline void Wheel(int detents) { core::Wheel(S(), detents); }

}  // namespace wwe2k14::mouse_pause

// S114 MOUSECORE2: the families' in-match press paths (src\mouse_creation.h OnInMatchFill). Declared here (the hook below calls it)
// and defined by the include, whichever of the two headers a unit includes first (the form of src\mouse_press.h's OnFill).
namespace wwe2k14::mouse_creation {
inline void OnInMatchFill(uint32_t w, uint32_t pad_object);
}
#include "mouse_creation.h"

REX_EXTERN(__imp__sub_824097A0);
// The in-match list widgets' per-pad fill (r3 = the widget, r4 = the pad object): the mouse's press of the pause menu.
REX_HOOK_RAW(sub_824097A0) {
  const uint32_t w = ctx.r3.u32, pad_object = ctx.r4.u32;
  __imp__sub_824097A0(ctx, base);
  wwe2k14::mouse_pause::OnFill(w, pad_object);
  wwe2k14::mouse_question::OnFill(w, pad_object);  // S111 MOUSECONFIRM: a question's widget (the pause's is refused there)
  wwe2k14::mouse_creation::OnInMatchFill(w, pad_object);  // S114 MOUSECORE2: the families' (the entrance editor's, once it lands)
}
