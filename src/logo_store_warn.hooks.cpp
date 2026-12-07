// logo_store_warn.hooks.cpp: the strong definitions of logo_store_warn.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_store_warn.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_store_warn.h"

//@ hook_units: mark replaces=1 wrap=0 lines=13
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
