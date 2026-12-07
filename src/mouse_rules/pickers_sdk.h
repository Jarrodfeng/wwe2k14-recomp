// wwe2k14 - S114 PICKERS: the pickers family's pointer code (the SDK side; the facts and the pure steps are pickers.h, unit
// tools\input_scripts\mouse_pickers_unit.cpp; note docs\research\s114\PICKERS.md). Registered in src\mouse_rules\pickers_hooks.inc.
//   - The gallery navigator list of the CAW slot browser (11018) and the launcher's overlay (11023), pickers.h kNavPageVts: the
//     entry under the pointer is the navigator's drawn entry element there (ui_box::Find of [[W+20] + 24 k + 4] in layout [W+16],
//     W = [page+288]). A HOVER walks the game's index page+732 to it with the mixin's own UP / DOWN bits, one per fill (the game's
//     move, its sound, its highlight); a CLICK walks, then presses A (the page's A acts on the index); the WHEEL steps the index one
//     entry per notch (+ = DOWN). The walk stops on the player's own press, on a page that is gone, or when the index stalls.
// The page is found through its host rows in pickers.inc (the stepper's fill note: mouse_mixin_page::S()).
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>

#include <atomic>
#include <cstdint>
#include <cstring>

#include "../guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "../run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "../mouse_ask.h"              // S114 CLEANUP: the walk's entry and click with their source, one word (AskCell)
#include "../mouse_hit.h"              // Word (checked guest reads)
#include "../mouse_mixin_page.h"       // S(), Up(): the page whose mixin filled last
#include "../mouse_press.h"            // Arm, Live, the press bits
#include "../ui_box_recorder_core.h"   // ui_box::G / Find: where the game drew an element
#include "pickers.h"

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_pickers_sdk {

namespace pk = mouse_rules_pickers;
namespace mp = mouse_mixin_page;
namespace mr = mouse_mixin_page_rules;

inline uint32_t Rd(uint32_t a) { return mouse_hit::Word(a); }
constexpr uint32_t kPageOff = 28;  // the host rows' page_off: the mixin sits at page + 28

// The mixin of a navigator page when one has the input now (0 = none).
inline uint32_t Live() {
  if (!mp::Up()) return 0;
  const mr::State& s = mp::S();
  const int ri = s.rule.load();
  if (ri < 0 || ri >= s.table_count) return 0;
  const char* n = s.table[ri].name;
  if (std::strcmp(n, "pickers_nav_caw") != 0 && std::strcmp(n, "pickers_nav_overlay") != 0) return 0;
  const uint32_t m = s.obj.load();
  return m && pk::NavPage(Rd(m - kPageOff)) ? m : 0;
}

// The navigator's entries now: their kinds (n = 0 when there is no navigator).
struct Entries {
  uint32_t w = 0, arr = 0;
  int n = 0;
  int kind[pk::kNavMax] = {};
};
inline Entries Read(uint32_t m) {
  Entries e;
  e.w = Rd(m - kPageOff + pk::kNavWidget);
  e.arr = e.w ? Rd(e.w + pk::kNavEntries) : 0;
  const int n = e.arr ? int(int32_t(Rd(e.w + pk::kNavCount))) : 0;
  e.n = n < 0 ? 0 : n > pk::kNavMax ? pk::kNavMax : n;
  for (int k = 0; k < e.n; ++k) e.kind[k] = int(int32_t(Rd(e.arr + pk::kNavStride * uint32_t(k))));
  return e;
}

// UI thread: the entry drawn under the game-screen point, -1 = none.
inline int EntryAt(uint32_t m, float ux, float uy) {
  const Entries e = Read(m);
  const uint32_t X = e.w ? Rd(e.w + pk::kNavLayout) : 0;
  if (!X) return -1;
  const uint64_t now = g_guest_frame.load(std::memory_order_acquire);
  mp::Env env;
  for (int k = 0; k < e.n; ++k) {
    if (e.kind[k] >= pk::kNavSkipKind) continue;
    ui_box::Drawn d;
    // The entry's word +4 is the NUMBER the draw sub_82987140 hands the getter sub_823BF6B8 (a key on a layout with the id remap);
    // the recorder keys its boxes by the element INDEX: resolve it as the getter does (mouse_mixin_page_rules.h LayoutIndex).
    const int32_t el = mr::LayoutIndex(env, X, int32_t(Rd(e.arr + pk::kNavStride * uint32_t(k) + pk::kNavElement)), mr::kRemapKey);
    if (el >= 0 && ui_box::Find(ui_box::G(), now, X, el, 0, d) && d.box.Contains(ux, uy)) return k;
  }
  return -1;
}

// The press mask of direction d (0 up, 1 right, 2 down, 3 left) of mixin m: its pad slot's row of the pad table.
inline uint32_t DirMask(uint32_t m, int d) {
  const uint32_t slot = Rd(m + mr::kMPadSlot);
  return slot < mr::kPadSlots ? Rd(mr::kPadTable + mr::kPadRowBytes * slot + 4 * uint32_t(d & 3)) : 0;
}

struct Nav {
  // UI -> game: the entry to walk to (target) and, on a click, its accept (act), with who armed them: ONE word, stored by one arm and read
  // in one load; the step drops only the word it read (S114 CLEANUP: src\mouse_ask.h's rule, tools\lint\mouse_arm_lint.py)
  mouse_ask::AskCell ask;
  int hover = -1;  // UI thread: the entry the last hover aimed
  // Game thread: the press arm the budget and the stall count are for (mouse_press::Serial: a new arm starts them over; S114
  // ARMSERIAL, the old `fresh` flag was a second UI -> game value beside the word), and the counts
  uint32_t arm = 0;
  int presses = 0, last = -1, stall = 0;
};
inline Nav& N() {
  static Nav n;
  return n;
}

// Game thread, at the page mixin's fill (mouse_press::Step): the next press of the walk.
inline uint32_t NavStep(uint32_t m, bool& done) {
  Nav& v = N();
  if (const uint32_t arm = mouse_press::Serial(); arm != v.arm) v.arm = arm, v.presses = 0, v.last = -1, v.stall = 0;
  const mouse_ask::Ask a = v.ask.Load();  // the entry and the click, one load
  // The walk ends: the word read is dropped, only while it is still that word. A newer arm (a click that landed since the load) keeps
  // the walk on for it, with nothing pressed this fill (S114 CLEANUP: the old end cleared a click flag the new arm had just set).
  const auto end = [&](uint32_t bits) {
    done = v.ask.ClearIf(a);
    return done ? bits : 0u;
  };
  // Gone, or the player's own press this tick (the press word after the game's fill), or no entry (an emptied word): stop, press nothing.
  if (!pk::NavPage(Rd(m - kPageOff)) || Rd(m + mr::kMPressWord) != 0 || a.target < 0) return end(0);
  const Entries e = Read(m);
  const int cur = int(int32_t(Rd(m - kPageOff + pk::kNavIndex))), want = a.target;
  if (cur == want) return end(a.select() ? mouse_press::kAccept : 0);
  // The index did not move for a few fills after a press (the page's gate, sub_82949698, holds it): stop.
  v.stall = cur == v.last ? v.stall + 1 : 0;
  v.last = cur;
  const int dir = pk::NavDir(e.kind, e.n, cur, want);
  if (dir < 0 || v.stall > 4 || ++v.presses > 2 * pk::kNavMax) return end(0);
  return DirMask(m, dir);
}

inline void NavArm(uint32_t m, int entry, bool click) {
  Nav& v = N();
  v.ask.Click(mouse_ask::Ask{entry, click ? 1u : 0u}, mouse_script::ArmedBy());  // the entry, the click and who armed them: one store
  mouse_press::Arm(m, &NavStep);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] navigator {:08X}: {} entry {}", m, click ? "click" : "hover", entry);
}

// UI thread: the pointer moved; true while a navigator page has the input.
inline bool NavMove(float ux, float uy) {
  const uint32_t m = Live();
  if (!m) return false;
  Nav& v = N();
  const int k = EntryAt(m, ux, uy);
  if (k < 0 || k == v.hover) {  // off the entries, or still on the same one: the pad keeps the index
    v.hover = k;
    return true;
  }
  v.hover = k;
  if (v.ask.Load().select() && mouse_press::Live(m)) return true;  // a pending click wins
  NavArm(m, k, false);
  return true;
}

// UI thread: a left click; true when it was on an entry.
inline bool NavClick(float ux, float uy) {
  const uint32_t m = Live();
  if (!m) return false;
  const int k = EntryAt(m, ux, uy);
  if (k < 0) return false;
  N().hover = k;
  NavArm(m, k, true);
  return true;
}

// UI thread: wheel notches (+ = down): the index steps that many entries, as UP / DOWN would.
inline bool NavWheel(int detents) {
  const uint32_t m = Live();
  if (!m || !detents) return false;
  const Entries e = Read(m);
  if (e.n <= 0) return true;
  const int cur = int(int32_t(Rd(m - kPageOff + pk::kNavIndex)));
  if (cur < 0 || cur >= e.n) return true;
  NavArm(m, pk::NavAfter(e.kind, e.n, cur, detents), false);
  return true;
}

inline bool NavUp() { return Live() != 0; }

}  // namespace wwe2k14::mouse_pickers_sdk
