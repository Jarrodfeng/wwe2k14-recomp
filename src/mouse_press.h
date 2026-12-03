// wwe2k14 - S111 MOUSEBOX: the mouse's presses go into ONE input object's own press word, at the game's own fill of it.
// docs\systems\menu_ui.md section 3b; docs\systems\menus.md 3a (the press word).
//
// Every menu input object is a "mixin" (415 vtables share its tick sub_823BD358): the tick clears the press word +56, then,
// only past its gates (the busy block [0x83929838], +216 == 2, the focus level +212 >= [0x836F3AA4]), calls the per-pad fill
// sub_823BD788 (r3 = the mixin, r5 = the pad index) for each pad it listens to, then its dispatch, and every reader of +56
// (the SmartMenu list input, a page's masks and command records, a list step) sees the word until the next tick clears it.
// A post-hook of the fill that ORs bits into r3+56 is therefore one press of exactly that object, in one tick, only while it
// has the input: no pad hold, no "is it still drawing" guess. The pad index of each bit goes to +84 + 4 x bit when still -1,
// as the fill does (the SmartMenu's accept reads it into SM+796).
// One action at a time: Arm(mixin, step) replaces it; at each fill of that mixin for the mouse's pad the step runs on the game
// thread and returns the bits to press (0 = not this tick) and sets `done` when finished. An action whose mixin stops filling
// expires after kExpireFrames guest frames (each step refreshes it), so it never fires on a later visit. A CtxStep also gets the
// fill hook's context, for a step that calls guest code (S111 MOUSENATIVE: the superstar grid's selectable test).
// S114 SCRIPTSTAND: each arm records its source (src\mouse_press_stand.h); while an input script runs, the fill drops an action the
// OS mouse armed before its step runs: every armed walk stops for a script here, in one place.
// S114 ARMSERIAL: each arm also gets a serial in the word (mouse_press_stand::Publish), so the done-clear never drops an identical
// arm made since the fill's load; a step that keeps per-walk counters starts them over when Serial() changes (a new arm).
#pragma once

#include <rex/hook.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include <atomic>
#include <cstdint>

#include "frame_stats.h"   // g_guest_frame
#include "input_script.h"  // g_mouse_user, g_input_script (Busy); it includes mouse_script_core.h (Scripted)
#include "mouse_press_stand.h"  // S114 SCRIPTSTAND: the arm's source and the script stand-down
#include "touch_tap.h"     // S114 TOUCHMENU: the touch tap policy at this press sink

namespace wwe2k14::mouse_press {

// The press word's bits (sub_823BD788 / sub_823BDDB8: d-pad 1 up, 8 right, 2 down, 4 left; 16 / 32 the accept / back buttons).
constexpr uint32_t kUp = 0x1, kDown = 0x2, kLeft = 0x4, kRight = 0x8, kAccept = 0x10, kBack = 0x20, kLb = 0x100,
                   kRb = 0x200, kLt = 0x400, kRt = 0x800;
constexpr uint32_t kPressWord = 56, kPadOfBit = 84;
constexpr uint64_t kExpireFrames = 90;

using Step = uint32_t (*)(uint32_t mixin, bool& done);
using CtxStep = uint32_t (*)(PPCContext& ctx, uint8_t* base, uint32_t mixin, bool& done);

struct Pending {
  // S114 ARMWORD: the armed mixin and who armed it (a script's event or the OS's) in ONE word, stored last by an arm and read in one
  // load (mouse_press_stand Pack / MixinOf / ScriptedOf); cleared = mixin 0 with the last arm's source kept. S114 ARMSERIAL: and the
  // arm's serial (mouse_press_stand SerialOf), one more at every arm
  std::atomic<uint64_t> word{0};
  std::atomic<Step> step{nullptr};
  std::atomic<CtxStep> ctx_step{nullptr};  // set instead of `step` by the CtxStep Arm (one of the two is null)
  std::atomic<uint64_t> stamp{0};  // the frame it was armed / last stepped
};

inline Pending& P() {
  static Pending p;
  return p;
}

// The arm's source (S114 SCRIPTSTAND): the event being delivered, or inside a fill the action it continues (the word's source).
inline bool SourceOf(uint64_t word) {
  return mouse_press_stand::SourceFor(mouse_script::Scripted(), mouse_press_stand::InFill(), word);
}
// One arm: the step (the other kind nulled first), the frame, then the word last (mouse_press_stand::Publish: the mixin, its source
// and a new serial in one exchange).
template <class Source>
inline void Publish(uint32_t mixin, Step step, CtxStep ctx_step, Source&& source) {
  Pending& p = P();
  if (ctx_step) {
    p.step = nullptr;
    p.ctx_step = ctx_step;
  } else {
    p.ctx_step = nullptr;
    p.step = step;
  }
  p.stamp = g_guest_frame.load(std::memory_order_relaxed);
  mouse_press_stand::Publish(p.word, mixin, source);
}
// An arm whose source its caller carries (S114 SCRIPTSTAND review: the colour square's commit A, armed on the game thread for the
// click that asked it, src\mouse_colour.h Req::scripted; it does not inherit the last arm's source).
inline void Arm(uint32_t mixin, Step step, bool scripted) {
  if (!mixin || !step) return;
  Publish(mixin, step, nullptr, [scripted](uint64_t) { return scripted; });
}
inline void Arm(uint32_t mixin, Step step) {
  if (!mixin || !step) return;
  Publish(mixin, step, nullptr, &SourceOf);
}
inline void Arm(uint32_t mixin, CtxStep step) {
  if (!mixin || !step) return;
  Publish(mixin, nullptr, step, &SourceOf);
}
// Nothing armed (the last source and serial kept).
inline void Cancel() { P().word.fetch_and(~mouse_press_stand::kMixinBits); }
inline bool Armed(uint32_t mixin) { return mixin && mouse_press_stand::MixinOf(P().word.load()) == mixin; }
// S114 ARMSERIAL: the serial of the latest arm. A step that keeps counters per walk (a press budget, a stall count) starts them over
// when it differs from the one it saw last: a new arm (the families' old `fresh` flags, a second value beside the word).
inline uint32_t Serial() { return mouse_press_stand::SerialOf(P().word.load()); }
// `mixin`'s action is armed and not expired: the next fill of it still steps it (OnFill's expiry test, and its script stand-down:
// an OS arm while a script runs is not live, mouse_press_stand::Drops on the same load as the mixin).
inline bool Live(uint32_t mixin) {
  const uint64_t w = P().word.load();
  return mixin && mouse_press_stand::MixinOf(w) == mixin &&
         g_guest_frame.load(std::memory_order_relaxed) <= P().stamp.load() + kExpireFrames &&
         !mouse_press_stand::Drops(w, g_input_script.Busy());
}

// Game thread, after the game's fill of `m` for pad `pad` (ctx / base: the fill hook's, for a CtxStep).
inline void OnFill(PPCContext& ctx, uint8_t* base, uint32_t m, uint32_t pad) {
  Pending& p = P();
  const uint64_t w = p.word.load();  // the mixin, its source and its serial, one load
  if (!m || mouse_press_stand::MixinOf(w) != m) return;
  if (pad != uint32_t(g_mouse_user.load(std::memory_order_relaxed))) return;
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  if (frame > p.stamp.load() + kExpireFrames) {  // armed long ago, the object only now has the input again: drop it
    mouse_press_stand::ClearIf(p.word, w);
    return;
  }
  // S114 SCRIPTSTAND: a script runs and the OS mouse armed this word (before the script started): dropped while it is still the word
  // read, no step (an arm landed since stands)
  if (mouse_press_stand::StandDown(p.word, w, g_input_script.Busy())) return;
  p.stamp = frame;
  bool done = false;
  const Step step = p.step.load();
  const CtxStep ctx_step = p.ctx_step.load();
  // S114 TOUCHMENU: a touch tap's walk keeps its direction presses and drops the accept after them (src\touch_tap.h: select, not
  // enter); a registered direct control's step passes as it is
  static_assert(touch_tap::kAcceptBit == kAccept && touch_tap::kMoveBits == (kUp | kDown | kLeft | kRight | kLb | kRb | kLt | kRt));
  const void* const who = ctx_step ? reinterpret_cast<const void*>(ctx_step) : reinterpret_cast<const void*>(step);
  const uint32_t bits = touch_tap::Filter(ctx_step ? ctx_step(ctx, base, m, done) : step ? step(m, done) : 0, touch_tap::kMoveBits,
                                          touch_tap::kAcceptBit, who);
  // (unless the mouse, or this step, already armed another: S114 ARMSERIAL, an identical one too, its serial differs)
  if (done) mouse_press_stand::ClearIf(p.word, w);
  if (!bits) return;
  uint8_t* word = REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(m + kPressWord);
  rex::memory::store_and_swap<uint32_t>(word, rex::memory::load_and_swap<uint32_t>(word) | bits);
  for (uint32_t b = 0; b < 32; ++b) {
    if (!(bits & (1u << b))) continue;
    uint8_t* slot = REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(m + kPadOfBit + 4 * b);
    if (rex::memory::load_and_swap<uint32_t>(slot) == 0xFFFFFFFFu) rex::memory::store_and_swap<uint32_t>(slot, pad);
  }
}

}  // namespace wwe2k14::mouse_press

// S111 WIRE: the creation suite's game-thread part (src\mouse_creation.h). Declared here (the hook below calls it) and defined by
// the include, which comes whichever of the two headers a unit includes first.
namespace wwe2k14::mouse_creation {
inline void OnFill(PPCContext& ctx, uint8_t* base, uint32_t m, uint32_t pad);
}
#include "mouse_creation.h"

REX_EXTERN(__imp__sub_823BD788);
// The mixin's per-pad fill (slot +32 of every mixin; r3 = the mixin, r5 = the pad index): the armed press of that mixin.
REX_HOOK_RAW(sub_823BD788) {
  const uint32_t m = ctx.r3.u32, pad = ctx.r5.u32;
  __imp__sub_823BD788(ctx, base);
  const wwe2k14::mouse_press_stand::FillScope in_fill;  // S114 SCRIPTSTAND: an arm made by a step / fill hook continues its source
  wwe2k14::mouse_press::OnFill(ctx, base, m, pad);
  wwe2k14::mouse_creation::OnFill(ctx, base, m, pad);  // S111 WIRE: story / mixin-page notes, the colour square
}
