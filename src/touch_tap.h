// wwe2k14 - S114 TOUCHMENU: the tap policy of the Android menu touch, at the one place every mouse walk ends: the press sink
// (docs\research\s114\TOUCH_BRIEF.md item 2: "a tap on an element that is not the game's current selection = SELECT it; a tap on
// the element that IS selected = ENTER it"; "Is selected" is the game's own cursor).
//
// A touch tap is delivered as the mouse's click (src\touch_menu.h). Every click path of the mouse walks the game's cursor to the
// target with direction presses and then presses the accept; when the game's cursor is ALREADY on the target the walk is empty and
// the accept is the first press (the steps compare the target with the game's own cursor: mouse_smart_core Step, mouse_grid_core
// GridStep / ArenaPress, mouse_menu ListPressStep / OnSlotFrame, the pause and question steps, the mixin-page rules). So the policy
// needs no answer from any path: while a tap is armed, a walk that pressed a direction drops the accept that follows it (the cursor
// moved there = a select); a walk with no direction press keeps it (it was selected = enter). The press sinks call Filter.
// Direct controls (TOUCH_BRIEF item 3: the colour square, the CAS tabs) take one touch: their steps are registered (RegisterDirect)
// and pass unfiltered. Presses that are no walk (a value bar's LEFT / RIGHT, LB / RB, a legend button, a whole-screen accept)
// keep their accept or never had one. Pure (no SDK): tools\input_scripts\touch_menu_unit.cpp drives it.
// S114 ARMCORES: the tap's state is ONE mouse_ask word with a serial (a CountCell: n = the state, one more serial at every arm), and a
// press sink turns armed -> moved only while the word is still the one it read (CountCell::ReplaceIf): a new tap's kArmed stored
// between the sink's load and its change stays armed (before, it was taken as the old tap's move and the new tap's accept dropped).
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "mouse_ask.h"          // the state word with its serial
#include "mouse_script_core.h"  // ArmedBy

namespace wwe2k14::touch_tap {

// The press word's bits (src\mouse_press.h kUp .. kRt; the pause / question steps use the same): the walk's direction presses and
// the page / trigger steps (an edge-paging walk), and the accept.
constexpr uint32_t kMoveBits = 0x1 | 0x2 | 0x4 | 0x8 | 0x100 | 0x200 | 0x400 | 0x800;
constexpr uint32_t kAcceptBit = 0x10;
// The pad's buttons (XInput: d-pad 0x1..0x8, LB 0x100, RB 0x200, A 0x1000) for the steps that press the pad (the player slots).
constexpr uint32_t kPadMoveBits = 0x0001 | 0x0002 | 0x0004 | 0x0008 | 0x0100 | 0x0200;
constexpr uint32_t kPadAccept = 0x1000;

// kDrag (review TOUCHMENU): a drag's button-down is the mouse's click at the down point, and a swipe is never a tap (TOUCH_BRIEF item
// 4): its accept is dropped whatever the cursor; its walk, a bar's LEFT / RIGHT and a registered direct control still pass.
enum : uint8_t { kOff = 0, kArmed = 1, kMoved = 2, kDrag = 3 };

struct Guard {
  mouse_ask::CountCell state;  // n = kOff / kArmed / kMoved / kDrag (UI thread arms; the press sinks only turn armed -> moved)
  // The direct controls' steps: a table filled at install (RegisterDirect from touch_menu Install), read by the sinks; never an arm.
  std::array<std::atomic<const void*>, 16> direct{};
};
inline Guard& G() {
  static Guard g;
  return g;
}

// The delivering thread's mark (UI thread): set while src\touch_menu.h hands a touch to the mouse listener, so the listener's
// OnPointerDown can tell a touch's click from any other pointer press.
inline bool& DeliveringFlag() {
  static thread_local bool on = false;
  return on;
}
struct Scope {
  Scope() { DeliveringFlag() = true; }
  ~Scope() { DeliveringFlag() = false; }
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;
};
inline bool Delivering() { return DeliveringFlag(); }

// One arm of the state: the new state, its source and a new serial in one exchange.
inline void Publish(uint8_t state) { G().state.Set(state, mouse_script::ArmedBy()); }
// UI thread: a touch tap's click follows (a fresh tap: nothing walked yet).
inline void Arm() { Publish(kArmed); }
// Any thread: no tap policy (a swipe's wheel, an OS mouse or a script's click).
inline void Disarm() { Publish(kOff); }
inline uint8_t State() { return uint8_t(G().state.Load().n); }
// The state word as a press sink reads it (the state and its serial, one load).
inline mouse_ask::Count Seen() { return G().state.Load(); }
// UI thread: a drag's click-and-hold follows (src\touch_menu.h Deliver kDown): it may move the cursor or a bar, never enter.
inline void ArmDrag() { Publish(kDrag); }
// UI thread, the mouse listener's OnMouseDown: a press that is not a touch's ends the policy (the OS mouse on PC never arms it).
inline void OnPointerDown() {
  if (!Delivering()) Disarm();
}

// A step whose presses are a direct control's (one touch): never filtered. Registered once at install (UI thread).
inline void RegisterDirect(const void* step) {
  if (!step) return;
  for (auto& d : G().direct) {
    const void* cur = d.load();
    if (cur == step) return;
    if (!cur) {
      d.store(step);
      return;
    }
  }
}
inline bool IsDirect(const void* step) {
  if (!step) return false;
  for (const auto& d : G().direct) {
    const void* cur = d.load();
    if (!cur) return false;
    if (cur == step) return true;
  }
  return false;
}

// Game thread, at a press sink, on the state word `seen` (Filter's own load): the bits to press. `move` / `accept` = the sink's
// direction and accept bits; `step` = the armed step (mouse_press), nullptr for a sink with no step pointer.
inline uint32_t FilterSeen(const mouse_ask::Count& seen, uint32_t bits, uint32_t move, uint32_t accept, const void* step = nullptr) {
  if (!bits) return 0;
  uint8_t s = uint8_t(seen.n);
  if (s == kOff || IsDirect(step)) return bits;
  if (s == kDrag) return bits & ~accept;
  if (bits & move) {
    // only the tap read turns moved: a new tap, a drag or a Disarm stored since (its serial differs) stands
    if (s == kArmed) G().state.ReplaceIf(seen, kMoved);
    s = kMoved;
  }
  if (s == kMoved) bits &= ~accept;
  return bits;
}
inline uint32_t Filter(uint32_t bits, uint32_t move, uint32_t accept, const void* step = nullptr) {
  return bits ? FilterSeen(Seen(), bits, move, accept, step) : 0;
}

}  // namespace wwe2k14::touch_tap
