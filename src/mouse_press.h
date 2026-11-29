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
#pragma once

#include <rex/hook.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include <atomic>
#include <cstdint>

#include "frame_stats.h"   // g_guest_frame
#include "input_script.h"  // g_mouse_user

namespace wwe2k14::mouse_press {

// The press word's bits (sub_823BD788 / sub_823BDDB8: d-pad 1 up, 8 right, 2 down, 4 left; 16 / 32 the accept / back buttons).
constexpr uint32_t kUp = 0x1, kDown = 0x2, kLeft = 0x4, kRight = 0x8, kAccept = 0x10, kBack = 0x20, kLb = 0x100,
                   kRb = 0x200, kLt = 0x400, kRt = 0x800;
constexpr uint32_t kPressWord = 56, kPadOfBit = 84;
constexpr uint64_t kExpireFrames = 90;

using Step = uint32_t (*)(uint32_t mixin, bool& done);
using CtxStep = uint32_t (*)(PPCContext& ctx, uint8_t* base, uint32_t mixin, bool& done);

struct Pending {
  std::atomic<uint32_t> mixin{0};
  std::atomic<Step> step{nullptr};
  std::atomic<CtxStep> ctx_step{nullptr};  // set instead of `step` by the CtxStep Arm (one of the two is null)
  std::atomic<uint64_t> stamp{0};  // the frame it was armed / last stepped
};

inline Pending& P() {
  static Pending p;
  return p;
}

inline void Arm(uint32_t mixin, Step step) {
  if (!mixin || !step) return;
  Pending& p = P();
  p.ctx_step = nullptr;
  p.step = step;
  p.stamp = g_guest_frame.load(std::memory_order_relaxed);
  p.mixin = mixin;
}
inline void Arm(uint32_t mixin, CtxStep step) {
  if (!mixin || !step) return;
  Pending& p = P();
  p.step = nullptr;
  p.ctx_step = step;
  p.stamp = g_guest_frame.load(std::memory_order_relaxed);
  p.mixin = mixin;
}
inline void Cancel() { P().mixin = 0; }
inline bool Armed(uint32_t mixin) { return mixin && P().mixin.load() == mixin; }
// `mixin`'s action is armed and not expired: the next fill of it still steps it (OnFill's expiry test).
inline bool Live(uint32_t mixin) {
  return Armed(mixin) && g_guest_frame.load(std::memory_order_relaxed) <= P().stamp.load() + kExpireFrames;
}

// Game thread, after the game's fill of `m` for pad `pad` (ctx / base: the fill hook's, for a CtxStep).
inline void OnFill(PPCContext& ctx, uint8_t* base, uint32_t m, uint32_t pad) {
  Pending& p = P();
  if (!m || p.mixin.load(std::memory_order_relaxed) != m) return;
  if (pad != uint32_t(g_mouse_user.load(std::memory_order_relaxed))) return;
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  if (frame > p.stamp.load() + kExpireFrames) {  // armed long ago, the object only now has the input again: drop it
    uint32_t expected = m;
    p.mixin.compare_exchange_strong(expected, 0);
    return;
  }
  p.stamp = frame;
  bool done = false;
  const Step step = p.step.load();
  const CtxStep ctx_step = p.ctx_step.load();
  const uint32_t bits = ctx_step ? ctx_step(ctx, base, m, done) : step ? step(m, done) : 0;
  if (done) {
    uint32_t expected = m;
    p.mixin.compare_exchange_strong(expected, 0);  // (unless the mouse already armed another)
  }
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
  wwe2k14::mouse_press::OnFill(ctx, base, m, pad);
  wwe2k14::mouse_creation::OnFill(ctx, base, m, pad);  // S111 WIRE: story / mixin-page notes, the editor's slider set, the colour square
}
