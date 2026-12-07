// entrance: the SDK code of the Create-an-Entrance editor's mouse (S114 MS_ENTRANCE; docs\research\s114\MS_ENTRANCE.md).
// The editor E (class 0x821B5D30 on the in-match menu base 0x82011158) takes its input through the in-match list widget
// [E+36] (vtable 0x8201126C, tick sub_8240AB58 -> fill sub_824097A0, mover sub_82409D10: UP 1 / DOWN 2), whose press word is
// the widget's +76, not the front-end mixin's +56: so its press path is its own, here, at that widget's own fill.
// The rows a pointer can hit are the editor's ACTIVE list [E+4800] (the editor's own focus word: sub_8334E428 stores it and
// sets its cursor). A list (built by sub_8226E3F0 -> sub_8226D9C8) keeps its shown rows as 56-byte row objects [L+36] (count
// [L+32]), each naming its layout elements at +12 / +16 / +20 (-1 = none) of the list's layout [L+4]; shown row j is data row
// [L+28] + j (sub_8226DF70); the list's cursor is [L+24] and its data count [[L+292]]. A row's box is where the game drew its
// elements in the newest complete frame (src\ui_box_recorder_core.h), never a computed place: a list not drawn has no box.
//   OnFill(w, pad)   game thread, after the fill sub_824097A0 (the hook in src\mouse_pause.h must call it: a core line):
//                    notes the editor, then walks the list's cursor one UP / DOWN at a time, each press only after the last
//                    one moved the cursor (stall 3 fills = drop), and on the target a click's accept, into the widget's +76.
//   OnMove / OnClick UI thread (family hook row entrance_editor): a hover onto another row asks the walk there; a click asks
//                    the walk and the accept (it needs no hover first). A player's own press that tick wins (the ask drops).
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>

#include <atomic>
#include <cstdint>

#include "../guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "../run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "../input_script.h"           // g_mouse_user; mouse_script::ArmedBy (mouse_script_core.h)
#include "../mouse_ask.h"              // S114 ARMSERIAL: the ask with its source and serial, one word
#include "../mouse_hit.h"              // Word (checked guest reads)
#include "../mouse_layout.h"           // Element (the layout's element getter)
#include "../mouse_pause_rules.h"      // WantedPad, PadObject
#include "../ui_box_recorder_core.h"   // where the game drew an element
#include "entrance.h"                  // the editor's words and the step (pure)

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus);
REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_entrance {

namespace ee = entrance_editor;
namespace pr = mouse_pause_rules;

struct State {
  // Game thread -> UI thread: the editor whose widget filled last, and when.
  std::atomic<uint32_t> editor{0}, widget{0};
  std::atomic<uint64_t> seen{0};
  // UI thread -> game thread: the ask, ONE mouse_ask word (target = the data row, act 1 = a click: walk, then accept; 0 = a hover)
  // with who asked and its serial; the walk drops only the word it read (S114 ARMSERIAL: a packed row / click and a frame stamp
  // beside it before; an identical ask stored meanwhile was dropped with it). An ask is stale when the widget did not fill for
  // kAskFrames before the fill that reads it (the UI asks only while it filled lately: OnUp), the stamp's job.
  mouse_ask::AskCell ask;
  std::atomic<int> hovered{-1};  // UI thread: the row the pointer was last on (a hover asks only on a change)
  // Game thread only: the walk of the current ask (its serial).
  uint16_t step_serial = 0;
  int presses = 0, stalls = 0, press_cursor = -1;
};

inline State& S() {
  static State s;
  return s;
}

inline uint32_t Rd(uint32_t a) { return mouse_hit::Word(a); }
inline auto Reader() {
  return [](uint32_t a) { return mouse_hit::Word(a); };
}
inline uint64_t Now() { return g_guest_frame.load(std::memory_order_relaxed); }

// UI thread: the editor's widget filled lately and the editor still owns it.
inline bool OnUp() {
  if (!REXCVAR_GET(wwe2k14_mouse_menus)) return false;
  const State& s = S();
  const uint32_t e = s.editor.load(), w = s.widget.load();
  const uint64_t seen = s.seen.load();
  return e && w && seen && Now() <= seen + ee::kSeenFrames && ee::EditorOf(w, Reader()) == e;
}

// UI thread: the data row of the editor's active list drawn under the point (1280 x 720 units), or -1.
inline int RowAt(float ux, float uy) {
  const uint32_t e = S().editor.load();
  const uint32_t L = e ? Rd(e + ee::kEditorList) : 0;
  if (!L) return -1;
  const uint32_t X = Rd(L + ee::kListLayout), rows = Rd(L + ee::kListRows);
  const int shown = int(int32_t(Rd(L + ee::kListShown))), top = int(int32_t(Rd(L + ee::kListTop)));
  if (!X || !rows || shown <= 0 || shown > ee::kMaxShown || top < 0) return -1;
  const uint64_t now = g_guest_frame.load(std::memory_order_acquire);
  for (int j = 0; j < shown; ++j) {
    ui_box::Box band;  // the row's parts together (label, and its other parts when it has them)
    for (const uint32_t part : ee::kRowParts) {
      const int32_t el = int32_t(Rd(rows + ee::kRowStride * uint32_t(j) + part));
      if (el < 0 || !mouse_layout::Element(X, el)) continue;
      ui_box::Drawn d;
      if (ui_box::Find(ui_box::G(), now, X, el, 0, d)) band.Add(d.box);
    }
    if (band.Contains(ux, uy)) return top + j;
  }
  return -1;
}

// UI thread: a hover onto another row of the active list asks the walk there (the game's own UP / DOWN move the highlight).
inline bool OnMove(float ux, float uy) {
  if (!OnUp()) return false;
  State& s = S();
  const int row = RowAt(ux, uy);
  if (row < 0) {
    s.hovered = -1;
    return false;
  }
  if (s.hovered.exchange(row) == row) return true;                   // the same row: no new ask (the pad keeps its own moves)
  if (!s.ask.Aim(row, mouse_script::ArmedBy())) return true;           // a pending click wins over a hover
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] entrance editor: hover row {} at ({:.0f},{:.0f})", row, ux, uy);
  return true;
}

// UI thread: a left click on a row: the walk there, then the editor's accept (works from a cold pointer: no hover needed).
inline bool OnClick(float ux, float uy) {
  if (!OnUp()) return false;
  const int row = RowAt(ux, uy);
  if (row < 0) return false;
  S().hovered = row;
  S().ask.Click(row, mouse_script::ArmedBy());  // the row, the accept and who asked: one store
  REXLOG_INFO("[wwe2k14][mouse] entrance editor: click row {} at ({:.0f},{:.0f})", row, ux, uy);
  return true;
}

// Game thread, after the fill sub_824097A0(widget, pad object) of an in-match list widget.
inline void OnFill(uint32_t w, uint32_t pad_object) {
  if (!REXCVAR_GET(wwe2k14_mouse_menus) || !w) return;
  const uint32_t e = ee::EditorOf(w, Reader());
  if (!e) return;
  const int pad = pr::WantedPad(int32_t(Rd(w + ee::kWidgetPad)), g_mouse_user.load(std::memory_order_relaxed));
  if (!pad_object || pad_object != pr::PadObject(Reader(), pad)) return;
  State& s = S();
  const uint64_t frame = Now();
  if (s.editor.exchange(e) != e) REXLOG_INFO("[wwe2k14][mouse] entrance editor {:08X} has the input (pad {})", e, pad);
  s.widget = w;
  const uint64_t last = s.seen.exchange(frame);  // the widget's previous fill
  const mouse_ask::Ask ask = s.ask.Load();      // the row, the click, who asked and its serial: one load
  if (ask.target < 0) return;
  if (ask.serial != s.step_serial) s.step_serial = ask.serial, s.presses = 0, s.stalls = 0, s.press_cursor = -1;
  auto drop = [&] { s.ask.ClearIf(ask); };  // (a newer ask made meanwhile stays, an identical one too)
  uint8_t* word = REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(w + ee::kWidgetPress);
  const uint32_t pressed = rex::memory::load_and_swap<uint32_t>(word);
  const uint32_t L = Rd(e + ee::kEditorList);
  if (!L || frame > last + ee::kAskFrames || s.presses >= ee::kMaxPresses || (pressed & ee::kPlayerKeys)) {
    drop();  // stale (asked before the widget stopped filling), over budget, no active list, or the player pressed this tick
    return;
  }
  const uint32_t data = Rd(L + ee::kListData);
  const int count = data ? int(int32_t(Rd(data))) : 0;
  const int cursor = int(int32_t(Rd(L + ee::kListCursor)));
  if (s.press_cursor >= 0 && cursor == s.press_cursor) {  // the last press has not moved the list yet: wait, then give up
    if (++s.stalls >= ee::kStallFills) drop();
    return;
  }
  s.stalls = 0;
  bool done = false;
  const uint32_t bits = ee::StepToward(cursor, ask.target, count, ask.select(), done);
  if (done) drop();
  if (!bits) return;
  ++s.presses;
  s.press_cursor = bits == ee::kAccept ? -1 : cursor;
  rex::memory::store_and_swap<uint32_t>(word, pressed | bits);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] entrance editor frame {}: press {:X} (list cursor {}, target {})", frame, bits, cursor,
                ask.target);
}

}  // namespace wwe2k14::mouse_entrance
