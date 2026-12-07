// jukebox: the SDK code of the mouse / touch on OPTIONS > MUSIC JUKEBOX, both tabs (S112 JUKEMOUSE; docs\research\s112\JUKEMOUSE.md;
// Jarrod: "ensure the mouse and touch controls work here"). The rules are jukebox.h (unit tools\input_scripts\mouse_jukebox_unit.cpp);
// the hook row is jukebox_hooks.inc; src\mouse_creation.h includes this file and calls OnFill from its fill entry.
//   - Game thread (OnFill, at every fill of an input mixin): when the mixin is the open jukebox page's (the frame src\jukebox_custom.h
//     g_obj, its layout page [frame + 4], that page's mixin [page + 924]), the row boxes (each slot's music_list_tex L / C / R plate, the
//     slot shown by its list_k group's +704), the scroll track, the count, the cursor and the first row are published for the UI thread.
//   - UI thread (the family hook row): a hover on a row moves the game's cursor there (one game UP / DOWN: its sound and legend); a
//     click on a row = the same walk, then the game's own A (CB_InputDecision: tick / untick, or open the USER PLAYLIST); a touch tap
//     on a row the cursor is not on only selects it (the tap policy, src\touch_tap.h), a second tap ticks it; the
//     wheel and a drag on the rows move the window (the cursor follows only to stay inside it); a click / drag on the scroll track
//     moves the window there; a click on the bottom legend presses that item's button (SELECT, BACK, PLAY, the tab entries the legend
//     names: its pairs, src\mouse_back.h); a click on a header tab arrow (lane JUKEHEAD's boxes, g_arrow_source) or on the legend's
//     PREVIOUS TAB / NEXT TAB (lane JUKELEGEND, src\jukebox_legend_core.h ClickTab) turns the tab through the core's SwitchPage, on
//     the game thread at the page mixin's fill.
//   Every press goes into the page mixin's own press word at its fill (src\mouse_press.h Arm), so the page's command records run the
//   game's own handler (and the core's hooks on it) exactly as for the pad. Nothing runs while the page is busy (a PLAY preview).
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>

#include "../guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "../run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "../jukebox_custom.h"             // g_obj, kVtable, PageIsOurs, SwitchPage, kPressLt / kPressRt (the core, S112 JUKEBOX)
#include "../jukebox_legend_core.h"        // ClickTab: the legend's PREVIOUS TAB / NEXT TAB (S112 JUKELEGEND)
#include "../mouse_ask.h"                  // AskCell / CountCell: the goal, the tab turn and the legend press, each one word (S115 TIPGREEN3)
#include "../mouse_hit.h"                  // Word, ElementAt, Shown, Box, Name (the game's own element boxes)
#include "../mouse_ingame_legend_core.h"   // TapAt: the bottom legend's item under the point and its button
#include "../mouse_press.h"                // Arm, Live: the press at the mixin's own fill
#include "../mouse_script_core.h"          // ArmedBy: who armed a word
#include "jukebox.h"

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_jukebox {

// The header lane's arrows (JUKEHEAD): its one layout function, set by that lane's install line, returns the two arrows' hit boxes in
// the game's 1280 x 720 screen (unset boxes = no arrows drawn now). Null = no header lane: the arrows take nothing.
inline std::atomic<Arrows (*)()> g_arrow_source{nullptr};

struct State {
  std::mutex mutex;
  View view;             // game thread -> UI thread (under mutex)
  uint32_t frame = 0, mixin = 0;
  std::atomic<int64_t> seen_ms{0};
  // UI -> game, each ONE mouse_ask word with who armed it and its serial (S115 TIPGREEN3: the mouse_arm lint's cross rule; a step
  // drops only the word it read): the goal (GoalAsk), a tab turn (+1 next, -1 previous), a legend button's press bit
  mouse_ask::AskCell goal;
  mouse_ask::CountCell tab, legend;
  // game thread
  uint64_t step_next = 0;
  int tries = 0;
  uint32_t serial = 0;
  uint32_t checked_node = 0;  // the node whose scroll_bar name was checked (the track's element numbers are this layout's)
  bool node_ok = false;
  // UI thread
  int hover = -1;
  int drag_kind = 0;  // 0 none, 1 rows, 2 scroll track
  float drag_y0 = 0, row_h = 0;
  int drag_first0 = 0, drag_last = -1;
};
inline State& S() {
  static State s;
  return s;
}

inline int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline uint32_t Rd(uint32_t a) { return mouse_hit::Word(a); }
inline Box ToBox(const mouse_hit::Rect& r) { return r.set ? Box{r.x0, r.y0, r.x1, r.y1, true} : Box{}; }

// The goal's word: jukebox.h GoalAsk / GoalOf (unit tools\input_scripts\mouse_jukebox_unit.cpp).
inline bool GoalPending() { return GoalOf(S().goal.Load()).live; }

// The layout page's node (sub_82B44C78: node [page + 576] of the 272-byte array at [[page + 8] + 8] + 704, count +140), 0 = none.
inline uint32_t NodeOf(uint32_t page) {
  const uint32_t tree = Rd(Rd(page + kPageTree) + kTreeNodes);
  const uint32_t nodes = tree ? Rd(tree + kNodeArray) : 0, id = Rd(page + kPageNodeId);
  return nodes && id < Rd(tree + kNodeCount) ? nodes + id * kNodeStride : 0;
}

// The open jukebox frame whose layout page's mixin is m, else 0.
inline uint32_t FrameOfMixin(uint32_t m) {
  const uint32_t self = jukebox_custom::g_obj.load();
  if (!m || !self || Rd(self) != jukebox_custom::kVtable) return 0;
  const uint32_t page = Rd(self + kFramePage);
  return page && Rd(page + kPageMixin) == m ? self : 0;
}

// Game thread (src\mouse_creation.h OnFill): publish the page the mouse sees.
inline void OnFill(uint32_t m) {
  const uint32_t self = FrameOfMixin(m);
  if (!self) return;
  const uint32_t node = NodeOf(Rd(self + kFramePage));
  if (!node) return;
  State& s = S();
  if (node != s.checked_node) {
    s.checked_node = node;
    s.node_ok = mouse_hit::Name(mouse_hit::ElementAt(node, kScrollBar)) == kScrollBarName;
  }
  View v;
  v.count = int(Rd(self + kFrameCount)), v.cursor = int(Rd(self + kFrameCursor)), v.first = int(Rd(self + kFrameFirst));
  for (int slot = 0; slot < kSlots; ++slot) {
    const uint32_t rec = self + kSlotTable + kSlotStride * uint32_t(slot);
    v.shown[slot] = mouse_hit::Shown(mouse_hit::ElementAt(node, int32_t(Rd(rec + kSlotList))));
    mouse_hit::Rect r;
    for (const uint32_t off : {kSlotTexL, kSlotTexC, kSlotTexR}) r.Add(mouse_hit::Box(mouse_hit::ElementAt(node, int32_t(Rd(rec + off)))));
    v.rows[slot] = ToBox(r);
  }
  if (s.node_ok) {
    mouse_hit::Rect t;
    for (int e = kTrackFirst; e <= kTrackLast; ++e) t.Add(mouse_hit::Box(mouse_hit::ElementAt(node, e)));
    v.track = ToBox(t);
  }
  {
    std::lock_guard lock(s.mutex);
    s.view = v, s.frame = self, s.mixin = m;
  }
  s.seen_ms = NowMs();
}

// UI thread: the page has the input (its mixin filled in the last 150 ms and it is still the open jukebox).
inline bool Up() {
  State& s = S();
  if (NowMs() - s.seen_ms.load() > 150) return false;
  std::lock_guard lock(s.mutex);
  return s.frame && s.frame == jukebox_custom::g_obj.load();
}
inline View Seen(uint32_t* mixin = nullptr) {
  State& s = S();
  std::lock_guard lock(s.mutex);
  if (mixin) *mixin = s.mixin;
  return s.view;
}

// Game thread, at the page mixin's fill for the mouse's pad (mouse_press::OnFill): a tab turn, else a legend press, else the goal.
inline uint32_t Step(PPCContext& ctx, uint8_t* base, uint32_t m, bool& done) {
  State& s = S();
  const uint32_t self = FrameOfMixin(m);
  if (!self || Rd(self + kFrameBusy) == 1) {  // gone, or a PLAY preview runs (the page takes no input then)
    s.goal.Clear(), s.tab.Clear(), s.legend.Clear();
    done = true;
    return 0;
  }
  if (const uint32_t serial = mouse_press::Serial(); serial != s.serial) s.serial = serial, s.tries = 0;
  if (const int tab = s.tab.Take().n) {
    // the core's own gates on a tab turn (its input hook: our page, main list)
    if (jukebox_custom::PageIsOurs(base, self) && Rd(self + kFrameListMode) == 0) {
      s.goal.Clear();
      jukebox_custom::SwitchPage(ctx, base, self, tab > 0 ? jukebox_custom::kPressRt : jukebox_custom::kPressLt);
    }
    done = !GoalPending() && !s.legend.Load().n;
    return 0;
  }
  if (const uint32_t bit = uint32_t(s.legend.Take().n)) {
    done = !GoalPending();
    return bit;
  }
  const mouse_ask::Ask w = s.goal.Load();  // the goal and who armed it, one load
  const Goal g = GoalOf(w);
  if (!g.live) {
    done = true;
    return 0;
  }
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  if (frame < s.step_next) return 0;
  if (++s.tries > 4) {  // the move never landed (a page we read wrong): given up
    s.goal.ClearIf(w);
    done = !GoalPending();
    return 0;
  }
  const Plan p = PlanStep(int(Rd(self + kFrameCount)), int(Rd(self + kFrameCursor)), int(Rd(self + kFrameFirst)), g);
  if (p.first >= 0) rex::memory::store_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(self + kFrameFirst), uint32_t(p.first));
  if (p.cursor >= 0) rex::memory::store_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(self + kFrameCursor), uint32_t(p.cursor));
  if (p.done) {
    s.goal.ClearIf(w);  // (a newer goal the mouse set since the load stays, an identical one too: its serial differs)
    done = !GoalPending();
  }
  s.step_next = frame + 2;
  uint32_t press = p.press;
  if (press == kUp || press == kDown) {  // the mixin's own direction masks (row [m + 12] of 0x8200F510; row 0 = 1 / 2)
    const uint32_t row = Rd(m + kMixinPadRow);
    const uint32_t mask = row < 4 ? Rd(kDirTable + 16 * row + (press == kUp ? 0u : 8u)) : 0;
    if (mask) press = mask;
  }
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] jukebox frame {}: goal row {} first {} act {:X}: cursor {} first {} press {:X}", frame, g.target,
                g.first, g.act, p.cursor, p.first, press);
  return press;
}

inline void Arm(uint32_t m) {
  if (m) mouse_press::Arm(m, &Step);
}
inline void SetGoal(uint32_t m, const Goal& g) {
  S().goal.Click(GoalAsk(g), mouse_script::ArmedBy());  // the goal and who armed it: one store
  Arm(m);
}

// ---- UI thread: the family hook row (jukebox_hooks.inc) ----
inline bool OnUp() { return Up(); }

inline bool OnMove(float ux, float uy) {
  uint32_t m = 0;
  const View v = Seen(&m);
  State& s = S();
  const int row = HitRow(v, ux, uy);
  if (row >= 0 && row != s.hover) {
    // a pending click wins while its step can still spend it
    const Goal pending = GoalOf(s.goal.Load());
    if (!(pending.live && pending.act && mouse_press::Live(m))) SetGoal(m, {row, -1, 0, true});
  }
  s.hover = row;
  return true;  // the page's pointer is ours (nothing else on this page takes a hover)
}

inline bool OnClick(float ux, float uy) {
  uint32_t m = 0;
  const View v = Seen(&m);
  State& s = S();
  s.drag_kind = 0;
  if (const auto src = g_arrow_source.load()) {  // the header's tab arrows (lane JUKEHEAD's boxes)
    if (const int dir = ArrowAt(src(), ux, uy)) {
      s.tab.Set(dir, mouse_script::ArmedBy());
      Arm(m);
      if (REXCVAR_GET(wwe2k14_mouse_menus_log)) REXLOG_INFO("[wwe2k14][mouse] jukebox tab arrow: {}", dir > 0 ? "next" : "previous");
      return true;
    }
  }
  // S112 JUKELEGEND: the legend's PREVIOUS TAB / NEXT TAB (after the game's four items, src\jukebox_legend.h) turn the tab as the
  // arrows do: one click or tap (a button: nothing to select first)
  if (const int dir = jukebox_legend::ClickTab(ux, uy, Rd(mouse_ingame_legend::kSdFlag) != 0,
                                               mouse_back::OpenPopupId([](uint32_t a) { return Rd(a); }) != 0)) {
    s.tab.Set(dir, mouse_script::ArmedBy());
    Arm(m);
    if (REXCVAR_GET(wwe2k14_mouse_menus_log)) REXLOG_INFO("[wwe2k14][mouse] jukebox legend tab: {}", dir > 0 ? "NEXT TAB" : "PREVIOUS TAB");
    return true;
  }
  // the bottom legend: the item's button, as the pad presses it (SELECT, BACK, PLAY, the tab entries)
  const mouse_ingame_legend::Tap t = mouse_ingame_legend::TapAt(ux, uy, [](uint32_t a) { return Rd(a); });
  if (t.item >= 0) {
    if (const uint32_t bit = MixinBitOfPad(t.button)) {
      s.legend.Set(int(bit), mouse_script::ArmedBy());
      Arm(m);
    }
    if (REXCVAR_GET(wwe2k14_mouse_menus_log))
      REXLOG_INFO("[wwe2k14][mouse] jukebox legend {} item {}: pad {:04X} -> press {:X}", t.legend, t.item, t.button, MixinBitOfPad(t.button));
    return true;
  }
  if (v.track.Contains(ux, uy)) {  // the scroll track: the window there, then a drag follows the pointer
    const int f = FirstForTrack(v.track, uy, v.count);
    SetGoal(m, {CursorInWindow(v.cursor, f, v.count), f, 0, true});
    s.drag_kind = 2, s.drag_last = f;
    return true;
  }
  if (const int row = HitRow(v, ux, uy); row >= 0) {
    s.hover = row;
    SetGoal(m, {row, -1, kAccept, true});
    const int slot = row - v.first + 1;
    s.drag_kind = 1, s.drag_y0 = uy, s.drag_first0 = v.first, s.drag_last = v.first;
    s.row_h = slot >= 0 && slot < kSlots && v.rows[slot].set ? v.rows[slot].y1 - v.rows[slot].y0 : 0;
    return true;
  }
  return true;  // a click on nothing of the page presses nothing
}

// A move with the left button held (a finger's swipe, the OS mouse's drag): the window follows.
inline bool OnDrag(float ux, float uy) {
  State& s = S();
  if (!s.drag_kind) return false;
  uint32_t m = 0;
  const View v = Seen(&m);
  const int f = s.drag_kind == 2 ? FirstForTrack(v.track, uy, v.count) : FirstForDrag(s.drag_first0, uy - s.drag_y0, s.row_h, v.count);
  if (f != s.drag_last) {
    s.drag_last = f;
    SetGoal(m, {CursorInWindow(v.cursor, f, v.count), f, 0, true});  // (a row click's A is replaced: a swipe never ticks)
  }
  return true;
}

inline bool OnWheel(int detents) {
  if (!detents) return true;
  uint32_t m = 0;
  const View v = Seen(&m);
  const Goal g = GoalOf(S().goal.Load());
  const int from = g.live && g.first >= 0 ? g.first : v.first;  // notches add up before the game took the last
  const int f = ClampFirst(from + kWheelRows * detents, v.count);
  SetGoal(m, {CursorInWindow(g.live && g.target >= 0 ? g.target : v.cursor, f, v.count), f, 0, true});
  return true;
}

}  // namespace wwe2k14::mouse_jukebox
