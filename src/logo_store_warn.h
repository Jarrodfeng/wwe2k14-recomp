// wwe2k14 - S112 LOGOWARN (docs\research\s112\LOGOWARN.md; LOGOSTORE lane 3; Jarrod 2026-12-04, option B: any number of High Resolution
// logos per created superstar, High and Low mixed, no warnings, default, no toggle). With the logo store's side on
// (logo_store_ext::Enabled(), src\logo_store_ext.h of the LOGOHOOKS lane), Create a Superstar's logo picker applies a logo as it applies an
// ordinary one: no "The logo you have selected is High / Low Resolution" box (6597 / 6598), neither as the first-logo notice nor as the
// mixing question.
//
// How the game asks: the logo-layer assign sub_822E1128 (called by sub_822E61A8 only) sets bits in the descriptor word [r4 + 4]:
//   bit 1 (+0x19C): the store holds a logo of the OTHER resolution (sub_822D4F60 > 0)    -> 6597 / 6598, modes 3 / 4 of sub_83408F88
//   bit 8 (+0x1D0): the store holds no logo of either resolution (both counts 0)          -> 6597 / 6598 as a notice (modes 1 / 2)
//   bit 2 (+0x124 / +0x13C): no free entry (sub_822D5030 == -1)                           -> 6599 / 6600 (mode 5)
//   bit 4 (+0x170): another rule (message 52013, "All Custom Logo data currently set will be deleted"), not a logo-limit warning
// The picker (sub_83409E80, and the accept sub_8340A5E0) posts the box for the first bit set and waits; the box's answer is read by
// sub_8340A968 (slot 50 of vtable 0x821C1810, run by the update sub_8340ABA8 while [picker + 936] == 7): for every mode 1..5 and 7 the YES
// calls the SAME apply the no-bit path calls (sub_834090B8 / sub_83408FF0 + sub_83409158, the same arguments), the NO clears the descriptor.
// But that apply, sub_822E62C8, reads the descriptor's flags itself: with bit 1, 2 or 4 set on a logo layer (type 66 / 67) it first runs
// sub_822E3BF8, which removes every logo layer of the superstar and frees the store entries no layer wears. So:
//   bit 8 (the first-logo notice): sub_822E62C8 does not test it; clearing it is the YES without the box, nothing else changes.
//   bit 1 (mixing): the console's YES means "this logo replaces all the others" (the picture bank is a union: 2 high OR 10 low). Clearing
//     it skips that removal, so the superstar keeps its logos of the other resolution: option B's mixing. It is right only while
//     LOGOHOOKS' store hooks are on (the other resolution goes to the side store), which is why it hangs on the same switch.
// Every caller of sub_822E61A8 gets the cleared word, not only the picker: the preset applies (sub_822E9670 / sub_822E99F0 /
// sub_822EA238) and the item put-on (sub_8338FFD8, whose callers then run sub_822E62C8) keep mixed logos too, and the picker's slot draw
// sub_8340A258 sets the per-slot element 779 + k visible (+144 = 1) where it would have hidden it for a mixing logo.
// Bit 2 stays: with LOGOHOOKS' free (logo_store_ext_core.h FreeIndex) it is set only when every index a layer can name is taken, and the
// assign has then stored entry 0 in the layer (+0x138), so the box (and its YES's removal) is the honest answer there. Bit 4 stays (52013,
// not a limit).
// With Enabled() false, or before the LOGOHOOKS lane is in this tree, the game's assign runs alone: the console's boxes, byte for byte
// (the store then keeps the console's 2 high / 10 low caps and its union, so the boxes and the removal must stay).
#pragma once

#include <cstdint>

#include <rex/hook.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include "logo_store_ext.h"  // both lanes are merged: a plain include, so a rename of the switch fails the compile (LOGOWARN review finding 4)
#define WWE_LOGO_STORE_EXT_SWITCH 1

REX_EXTERN(__imp__sub_822E1128);  // the logo-layer assign (r3 editor object, r4 descriptor, r5 layer, r6, r7 loaded index)

namespace wwe2k14::logo_store_warn {

inline constexpr uint32_t kOffFlags = 4;        // the descriptor's flag word (sub_822E1128 +0x124 / +0x13C / +0x170 / +0x19C / +0x1D0)
inline constexpr uint32_t kBitMixing = 1;       // +0x19C: a logo of the other resolution is in the store -> 6597 / 6598 (modes 3 / 4)
inline constexpr uint32_t kBitFull = 2;         // +0x124 / +0x13C: no free entry -> 6599 / 6600 (mode 5); kept
inline constexpr uint32_t kBitDeleteAll = 4;    // +0x170: message 52013; kept
inline constexpr uint32_t kBitFirstLogo = 8;    // +0x1D0: no logo of either resolution yet -> 6597 / 6598 notice (modes 1 / 2)

// The flag word with the two warnings option B removes taken out; every other bit as the game set it.
inline constexpr uint32_t WithoutWarnings(uint32_t flags) { return flags & ~(kBitMixing | kBitFirstLogo); }

static_assert(WithoutWarnings(0x1u | 0x8u) == 0u, "both warnings go");
static_assert(WithoutWarnings(kBitFull | kBitDeleteAll | 32u) == (kBitFull | kBitDeleteAll | 32u), "full, 52013 and the rest stay");
static_assert(WithoutWarnings(0xFu) == (kBitFull | kBitDeleteAll), "only bits 1 and 8 change");

inline bool On() {
#if WWE_LOGO_STORE_EXT_SWITCH
  return wwe2k14::logo_store_ext::Enabled();
#else
  return false;  // the store's side is not in this tree: the console's caps hold, so the console's warnings stay
#endif
}

}  // namespace wwe2k14::logo_store_warn

// WRAP: the game's assign runs unchanged; with the store's side on, the two warning bits it set (mixing, first logo) are cleared so the
// picker applies the logo through its own no-bit path: no 6597 / 6598 box, and the apply keeps the other resolution's logos.
REX_HOOK_RAW(sub_822E1128) {
  namespace lw = wwe2k14::logo_store_warn;
  const uint32_t desc = ctx.r4.u32;
  __imp__sub_822E1128(ctx, base);
  if (!lw::On() || desc == 0) return;
  uint8_t* p = rex::memory::GuestPtr(base, desc + lw::kOffFlags);
  const uint32_t flags = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
  const uint32_t kept = lw::WithoutWarnings(flags);
  if (kept == flags) return;
  p[0] = uint8_t(kept >> 24), p[1] = uint8_t(kept >> 16), p[2] = uint8_t(kept >> 8), p[3] = uint8_t(kept);
}
