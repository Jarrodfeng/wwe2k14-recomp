// logo_slots_paint.hooks.cpp: the strong definitions of logo_slots_paint.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_slots_paint.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_slots_paint.h"

//@ hook_units: mark replaces=1 wrap=0 lines=166
// ---- the blob holder ----
// SKIP-ORIGINAL: with Count() > 20 BuildHolder builds a block of HolderBytes(N) the game's way (the 20-slot block is freed unbuilt); Count() == 20 runs the original
REX_HOOK_RAW(sub_833D1228) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833D1228(ctx, base);
  lp::BuildHolder(ctx, base, n);
}
// SKIP-ORIGINAL: with Count() > 20 the working slot's address is computed for the N-slot holder (HolderWorking); Count() == 20 runs the original
REX_HOOK_RAW(sub_833D0BB0) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833D0BB0(ctx, base);
  ctx.r3.u64 = uint32_t(ctx.r3.u32 + ctx.r4.u32 * lp::kSlot + lp::HolderWorking(n));
}
// SKIP-ORIGINAL: with Count() > 20 the dirty word is stored in the N-slot holder (HolderDirty); Count() == 20 runs the original
REX_HOOK_RAW(sub_833D0C10) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833D0C10(ctx, base);
  lp::St(base, ctx.r3.u32 + lp::HolderDirty(n) + 4u * ctx.r4.u32, ctx.r5.u32);  // r3 stays the holder (the original returns it)
}
REX_HOOK_RAW(sub_833AFA08) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32, n = lp::N();
  __imp__sub_833AFA08(ctx, base);
  if (n == lp::kConsole) return;
  lp::DirtyRest(base, lp::Ld(base, self + lp::kSaveHolder), n, 0u);
  lp::SideReset(lp::S().thumbs, self);
}
REX_HOOK_RAW(sub_833AFC90) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32, n = lp::N();
  __imp__sub_833AFC90(ctx, base);
  if (n == lp::kConsole) return;
  lp::DirtyRest(base, lp::Ld(base, self + lp::kSaveHolder), n, 1u);
}

// ---- the thumbnails ----
REX_HOOK_RAW(sub_833AF478) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32, n = lp::N();
  __imp__sub_833AF478(ctx, base);
  if (n == lp::kConsole || ctx.r3.u32 == 0u) return;
  for (uint32_t s = lp::kConsole; s < n; ++s) {
    const uint32_t t = lp::SideGet(lp::S().thumbs, self, s);
    if (t != 0u && lp::Ld(base, t + lp::kThumbReady) == 0u) {
      ctx.r3.u64 = 0;
      return;
    }
  }
}
// SKIP-ORIGINAL: with Count() > 20 a slot of 20 or more is answered from the side table; every other call runs the original
REX_HOOK_RAW(sub_833AF560) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole || !lp::InSide(ctx.r4.u32, n)) return __imp__sub_833AF560(ctx, base);
  ctx.r3.u64 = lp::SideGet(lp::S().thumbs, ctx.r3.u32, ctx.r4.u32);
}
REX_HOOK_RAW(sub_833B02D8) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32, n = lp::N();
  __imp__sub_833B02D8(ctx, base);
  if (n == lp::kConsole) return;
  lp::BuildThumbs(ctx, base, self, n);
}
REX_HOOK_RAW(sub_833B0420) {
  namespace lp = wwe2k14::logo_slots::paint;
  if (lp::N() != lp::kConsole) lp::FreeThumbs(ctx, base, ctx.r3.u32);
  __imp__sub_833B0420(ctx, base);
}
// SKIP-ORIGINAL: with Count() > 20 a slot of 20 or more (r4, or the selected slot +329000 for r4 == -1, as the original resolves it) gets its body in the side table (MakeThumb); every other call runs the original
REX_HOOK_RAW(sub_833B01C0) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32, n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833B01C0(ctx, base);
  const uint32_t s = ctx.r4.s32 == -1 ? lp::Ld(base, self + lp::kSaveSelected) : ctx.r4.u32;
  if (!lp::InSide(s, n)) return __imp__sub_833B01C0(ctx, base);
  lp::BuildOneThumb(ctx, base, self, s);
}

// ---- the grid ----
// SKIP-ORIGINAL: with Count() > 20 BuildGrid runs the original ctor on a block of GridBytes(N) (the 392-byte block is freed unbuilt); Count() == 20 runs it on the game's block
REX_HOOK_RAW(sub_833CF878) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833CF878(ctx, base);
  lp::BuildGrid(ctx, base, n);
}
// SKIP-ORIGINAL: with Count() > 20 ReportChanged is the whole body over N slots; Count() == 20 runs the original
REX_HOOK_RAW(sub_833CF7A8) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return __imp__sub_833CF7A8(ctx, base);
  lp::ReportChanged(ctx, base, n);
}
// SKIP-ORIGINAL: with Count() > 20 StepGridPage runs the original and then steps the page round Pages(N); Count() == 20 runs the original
REX_HOOK_RAW(sub_833D08A0) {
  namespace lp = wwe2k14::logo_slots::paint;
  if (lp::N() == lp::kConsole) return __imp__sub_833D08A0(ctx, base);
  lp::StepGridPage(ctx, base);
}

// ---- the paint page's highlight tables ----
// SKIP-ORIGINAL: with Count() > 20 a slot of 20 or more is stored in the side table; every other call runs the original
REX_HOOK_RAW(sub_833A3108) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole || !lp::InSide(ctx.r4.u32, n)) return __imp__sub_833A3108(ctx, base);
  lp::SideSet(lp::S().marks_a, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);  // r3 stays the page
}
// SKIP-ORIGINAL: with Count() > 20 a slot of 20 or more is stored in the side table; every other call runs the original
REX_HOOK_RAW(sub_833A3118) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole || !lp::InSide(ctx.r4.u32, n)) return __imp__sub_833A3118(ctx, base);
  lp::SideSet(lp::S().marks_b, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
REX_HOOK_RAW(sub_833A6BE0) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t self = ctx.r3.u32;
  __imp__sub_833A6BE0(ctx, base);
  if (lp::N() == lp::kConsole) return;
  lp::SideReset(lp::S().marks_a, self);
  lp::SideReset(lp::S().marks_b, self);
}

// ---- mid-asm hooks (config\logo_slots_hooks.toml) ----
// sub_833A7360 at 0x833A74DC (`lwzx r11,r5,r31`: highlight A of slot r29 of paint page r31): a slot past 20 is read from the side table
// and the load is skipped (true -> 0x833A74E0).
bool wwe2k14_logo_marks_a(PPCRegister& r11, PPCRegister& r29, PPCRegister& r31) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole || !lp::InSide(r29.u32, n)) return false;
  r11.u64 = lp::SideGet(lp::S().marks_a, r31.u32, r29.u32);
  return true;
}
// sub_833A7360 at 0x833A76EC (`lwzx r6,r7,r31`: highlight B of slot r29): as above (true -> 0x833A76F0).
bool wwe2k14_logo_marks_b(PPCRegister& r6, PPCRegister& r29, PPCRegister& r31) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole || !lp::InSide(r29.u32, n)) return false;
  r6.u64 = lp::SideGet(lp::S().marks_b, r31.u32, r29.u32);
  return true;
}
// sub_833B08D8 (r31 = the save object) at 0x833B1058, right after state 25's loop cleared dirty words 0..19: 20..N-1 too.
void wwe2k14_logo_dirty_rest(PPCRegister& r31) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return;
  const uint32_t holder = lp::LdM(r31.u32 + lp::kSaveHolder);
  if (holder == 0u) return;
  for (uint32_t i = lp::kConsole; i < n; ++i) lp::StM(holder + lp::HolderDirty(n) + 4u * i, 0u);
}
// sub_833B08D8 at 0x833B1848: state 38 found thumbnails 0..19 loaded and is about to leave the state; while a side thumbnail is still
// loading (+20 non-zero, the test sub_82B2A2C0 the loop makes) it waits instead (true -> 0x833B1C24, the state's own wait exit).
bool wwe2k14_logo_thumbs_busy(PPCRegister& r31) {
  namespace lp = wwe2k14::logo_slots::paint;
  const uint32_t n = lp::N();
  if (n == lp::kConsole) return false;
  for (uint32_t s = lp::kConsole; s < n; ++s) {
    const uint32_t t = lp::SideGet(lp::S().thumbs, r31.u32, s);
    if (t != 0u && lp::LdM(t + lp::kThumbBusy) != 0u) return true;
  }
  return false;
}
