// wwe2k14 - S114 MS_FRONTEND: the front-end family's pointer code (the SDK side; the facts and the pure steps are frontend.h, unit
// tools\input_scripts\mouse_frontend_unit.cpp; note docs\research\s114\MS_FRONTEND.md). Registered in src\mouse_rules\frontend_hooks.inc.
//   - The on-screen keyboard: the key under the pointer is the drawn element of the keyboard's layout there (ui_box::Hit over
//     [[[widget + 260] + 8] + 1904]; between keys, the nearest drawn key within 0.6 pitch). A HOVER walks the game's key cursor to it
//     (the widget's own direction bits, one per fill: the game's move, its sound and highlight); a CLICK walks and presses A on it
//     (the game types it, or runs SHIFT / BACK / SPACE / ENTER / LB / RB / the alphabet key). PC typing (src\keyboard_typing.h) is
//     untouched: a walk yields to a key it is typing (and to the pad's own press); a key the game's cursor never lands on in the
//     keyboard's mode is no target (frontend.h KeyReachable).
//   - The CONTROLS help page: a wheel notch scrolls the text kLinesPerNotch lines (+ = down) through the page's mixin's held word
//     +60 (the right stick's bits the page reads), one line at a time as the page's own scroll animation allows.
// Both find their object through their host rows in frontend.inc (the stepper's fill note: mouse_mixin_page::S()).
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>

#include "../guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "../run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "../keyboard_typing.h"        // typing::S(): a typed key in flight owns the keyboard's cursor
#include "../mouse_ask.h"              // S114 CLEANUP: the walk's key and click with their source, one word (AskCell)
#include "../mouse_hit.h"              // Word (checked guest reads)
#include "../mouse_mixin_page.h"       // S(), Up(): the page whose mixin filled last
#include "../mouse_press.h"            // Arm, Live, the press bits
#include "../ui_box_recorder_core.h"   // ui_box::G / Hit / Find: where the game drew an element
#include "../touch_ime.h"              // S114 TOUCHIME: a tap on the input text opens the phone's keyboard
#include "frontend.h"

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_frontend_sdk {

namespace mf = mouse_frontend;
namespace mp = mouse_mixin_page;
namespace mr = mouse_mixin_page_rules;

inline uint32_t Rd(uint32_t a) { return mouse_hit::Word(a); }

// The object of host row `name` when its page has the input now (0 = not up).
inline uint32_t Live(const char* name) {
  if (!mp::Up()) return 0;
  const mr::State& s = mp::S();
  const int ri = s.rule.load();
  if (ri < 0 || ri >= s.table_count || std::strcmp(s.table[ri].name, name) != 0) return 0;
  return s.obj.load();
}

// The press mask of direction d (0 up, 1 right, 2 down, 3 left) of mixin m: its pad slot's row of the pad table.
inline uint32_t DirMask(uint32_t m, int d) {
  const uint32_t slot = Rd(m + mr::kMPadSlot);
  return slot < mr::kPadSlots ? Rd(mr::kPadTable + mr::kPadRowBytes * slot + 4 * uint32_t(d & 3)) : 0;
}

// ---- The on-screen keyboard.
struct Kbd {
  // UI -> game: the key to walk to (target) and, on a click, its accept (act), with who armed them: ONE word, stored by one arm and read
  // in one load; the step drops only the word it read (S114 CLEANUP: src\mouse_ask.h's rule, tools\lint\mouse_arm_lint.py)
  mouse_ask::AskCell ask;
  int hover_key = 0;  // UI thread: the key the last hover aimed
  // Game thread: the press arm the budget counts for (mouse_press::Serial: a new arm starts it over; S114 ARMSERIAL, the old
  // `fresh` flag was a second UI -> game value beside the word), and the presses made for it
  uint32_t arm = 0;
  int presses = 0;
};
inline Kbd& K() {
  static Kbd k;
  return k;
}

// UI thread: the key drawn under the game-screen point, 0 = none (also a key the game's cursor never lands on in this keyboard's
// mode: frontend.h KeyReachable).
inline int KeyAt(uint32_t w, float ux, float uy) {
  const uint32_t holder = Rd(w + mf::kKbdHolder), view = holder ? Rd(holder + mf::kHolderView) : 0;
  const uint32_t X = view ? Rd(view + mf::kViewLayout) : 0;
  if (!X) return 0;
  const uint32_t cfg = Rd(view + mf::kViewCfg), kind = cfg ? Rd(cfg + mf::kCfgKind) : 0, flag = cfg ? Rd(cfg + mf::kCfgFlag) : 0;
  const uint64_t now = g_guest_frame.load(std::memory_order_acquire);
  ui_box::Drawn d;
  if (ui_box::Hit(ui_box::G(), now, X, ux, uy, d))
    if (const int k = mf::KeyOfElement(d.element)) return mf::KeyReachable(k, kind, flag) ? k : 0;
  mf::KeyCentre c[mf::kKeys + 1];
  for (int k = 1; k <= mf::kKeys; ++k)
    if (mf::KeyReachable(k, kind, flag) &&
        (ui_box::Find(ui_box::G(), now, X, mf::KeyText(k), 0, d) || ui_box::Find(ui_box::G(), now, X, mf::KeyFirst(k), 0, d)))
      c[k] = {(d.box.x0 + d.box.x1) * 0.5f, (d.box.y0 + d.box.y1) * 0.5f, d.box.set};
  return mf::NearestKey(c, ux, uy);
}

// Game thread, at the widget's fill (mouse_press::Step): the next press of the walk.
inline uint32_t KbdStep(uint32_t w, bool& done) {
  Kbd& k = K();
  if (const uint32_t arm = mouse_press::Serial(); arm != k.arm) k.arm = arm, k.presses = 0;  // a new arm: its own budget
  const mouse_ask::Ask a = k.ask.Load();  // the key and the click, one load
  // The walk ends: the word read is dropped, only while it is still that word. A newer arm (a click that landed since the load) keeps
  // the walk on for it, with nothing pressed this fill (S114 CLEANUP: the old end cleared a click flag the new arm had just set).
  const auto end = [&](uint32_t bits) {
    done = k.ask.ClearIf(a);
    return done ? bits : 0u;
  };
  // Gone, or the player's own input this tick: the pad's press (the press word after the game's fill, as the core's Step) or a
  // character typed on the PC keyboard in flight (keyboard_typing.h sets the cursor to its key a tick before its A): the walk ends
  // and presses nothing (it would move the cursor off the typed key). No key (0, an emptied word) ends it too.
  const typing::State& ts = typing::S();
  if (Rd(w) != mf::kKbdVtable || Rd(w + mf::kKbdShown) != mf::kKbdShownOn || Rd(w + mr::kMPressWord) != 0 || ts.phase_frames > 0 ||
      ts.have_pending || a.target <= 0)
    return end(0);
  const mf::KbdMove m = mf::KbdNext(int(int32_t(Rd(w + mf::kKbdRow))), int(int32_t(Rd(w + mf::kKbdCol))), a.target, a.select());
  if (m.done || ++k.presses > mf::kMaxKeyPresses) return end(m.done && m.accept ? mouse_press::kAccept : 0);
  return DirMask(w, m.dir);
}

inline void KbdArm(uint32_t w, int key, bool click) {
  Kbd& k = K();
  k.ask.Click(mouse_ask::Ask{key, click ? 1u : 0u}, mouse_script::ArmedBy());  // the key, the click and who armed them: one store
  mouse_press::Arm(w, &KbdStep);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] keyboard {:08X}: {} key {}", w, click ? "click" : "hover", key);
}

// UI thread: the pointer moved; true while the keyboard has the input (it takes the move).
inline bool KbdMove(float ux, float uy) {
  const uint32_t w = Live("frontend_keyboard");
  if (!w) return false;
  Kbd& k = K();
  const int key = KeyAt(w, ux, uy);
  if (key == 0 || key == k.hover_key) {  // off the keys, or still on the same one: the pad keeps the cursor
    k.hover_key = key;
    return true;
  }
  k.hover_key = key;
  if (k.ask.Load().select() && mouse_press::Live(w)) return true;  // a pending click wins
  KbdArm(w, key, false);
  return true;
}

// UI thread: a left click; true when it was on a key.
inline bool KbdClick(float ux, float uy) {
  const uint32_t w = Live("frontend_keyboard");
  if (!w) return false;
  const uint32_t holder = Rd(w + mf::kKbdHolder), view = holder ? Rd(holder + mf::kHolderView) : 0;  // the layout, as KeyAt reads it
  if (touch_ime::TapInputText(view ? Rd(view + mf::kViewLayout) : 0, ux, uy)) return true;  // S114 TOUCHIME (Android, menu touch on; the PC: false)
  const int key = KeyAt(w, ux, uy);
  if (!key) return false;
  K().hover_key = key;
  KbdArm(w, key, true);
  return true;
}

inline bool KbdUp() { return Live("frontend_keyboard") != 0; }

// ---- The CONTROLS help page.
struct Ctl {
  // UI -> game: the lines still to scroll (+ = down) and who turned them, ONE word (S114 ARMSERIAL: a mouse_ask word with its serial;
  // the step spends a line with SpendOne and drops only the word it read, so a notch turned meanwhile is never lost)
  mouse_ask::CountCell lines;
  // Game thread: the press arm the scroll watch is for (mouse_press::Serial: a new arm starts it over), the scroll seen last, stalls
  uint32_t arm = 0;
  int last_scroll = -1;
  int stall = 0;
};
inline Ctl& C() {
  static Ctl c;
  return c;
}

// Game thread, at the page mixin's fill: hold the scroll bit in the held word until each pending line has moved.
inline uint32_t CtlStep(uint32_t m, bool& done) {
  Ctl& c = C();
  const uint32_t page = m - mf::kCtlMixin;
  if (const uint32_t arm = mouse_press::Serial(); arm != c.arm) c.arm = arm, c.last_scroll = -1, c.stall = 0;
  // The scroll stops: the lines word read is dropped, only while it is still that word (a notch turned since keeps it on: done false)
  const auto stop = [&](const mouse_ask::Count& seen) {
    done = c.lines.ClearIf(seen);
    return 0u;
  };
  if (Rd(page) != mf::kCtlVtable || Rd(m + mr::kMPressWord) != 0)  // gone, or the player pressed this tick (the core's rule): stop
    return stop(c.lines.Load());
  const int scroll = int(int32_t(Rd(page + mf::kCtlScroll)));
  if (c.last_scroll >= 0 && scroll != c.last_scroll) {  // a line moved: one less to go (a turn armed since is kept)
    c.lines.SpendOne();
    c.stall = 0;
  }
  c.last_scroll = scroll;
  const mouse_ask::Count p = c.lines.Load();  // the lines left and who turned them, one load
  const bool down = p.n > 0;
  if (p.n == 0 || !mf::CanScroll(int(int32_t(Rd(page + mf::kCtlLines))), scroll, down) || ++c.stall > 120) return stop(p);
  uint8_t* held = REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(m + mf::kMixinHeld);
  rex::memory::store_and_swap<uint32_t>(held, rex::memory::load_and_swap<uint32_t>(held) | (down ? mf::kHeldDown : mf::kHeldUp));
  return 0;
}

// UI thread: wheel notches (+ = down); true while the page has the input.
inline bool CtlWheel(int detents) {
  const uint32_t m = Live("frontend_controls_help");
  if (!m) return false;
  // the lines and who turned them in one exchange (a turn the other way starts over: CountCell::Turn)
  C().lines.Turn(detents * mf::kLinesPerNotch, mouse_script::ArmedBy(), -mf::kMaxPendingLines, mf::kMaxPendingLines);
  if (!mouse_press::Live(m)) mouse_press::Arm(m, &CtlStep);
  return true;
}

inline bool CtlUp() { return Live("frontend_controls_help") != 0; }

}  // namespace wwe2k14::mouse_frontend_sdk
