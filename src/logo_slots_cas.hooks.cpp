// logo_slots_cas.hooks.cpp: the strong definitions of logo_slots_cas.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_slots_cas.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_slots_cas.h"

//@ hook_units: mark replaces=1 wrap=0 lines=98
REX_HOOK_RAW(sub_822DF378) {
  using namespace wwe2k14::logo_slots_cas;
  const uint32_t obj = ctx.r3.u32;
  __imp__sub_822DF378(ctx, base);
  if (Wide()) {
    const PPCContext out = ctx;
    MakeSide(ctx, base, obj);
    ctx = out;
  }
}
REX_HOOK_RAW(sub_822DF560) {
  using namespace wwe2k14::logo_slots_cas;
  const uint32_t obj = ctx.r3.u32;
  __imp__sub_822DF560(ctx, base);
  if (Wide()) {
    const PPCContext out = ctx;
    FreeSide(ctx, base, obj);
    ctx = out;
  }
}
// SKIP-ORIGINAL: with Count() > 20 the states 2 / 4 / 5 run here over Count() slots (Step); Count() == 20 and every other state run the original
REX_HOOK_RAW(sub_822DF718) {
  using namespace wwe2k14::logo_slots_cas;
  const uint32_t obj = ctx.r3.u32, state = Ld32(base, obj + kState);
  if (!Wide() || (state != 2 && state != 4 && state != 5)) return __imp__sub_822DF718(ctx, base);
  Step(ctx, base, obj, state);
}
// SKIP-ORIGINAL: with Count() > 20 the start is Start (a buffer of Count() slots, the rest as the game's); Count() == 20 runs the original
REX_HOOK_RAW(sub_822DFB20) {
  using namespace wwe2k14::logo_slots_cas;
  if (!Wide()) return __imp__sub_822DFB20(ctx, base);
  Start(ctx, base, ctx.r3.u32, ctx.r4.u32);
}
// SKIP-ORIGINAL: with Count() > 20 InitBlobSlots makes Count() slots as the original makes 20; Count() == 20 runs the original
REX_HOOK_RAW(sub_822DF628) {
  using namespace wwe2k14::logo_slots_cas;
  if (!Wide()) return __imp__sub_822DF628(ctx, base);
  InitBlobSlots(rex::memory::GuestPtr(base, ctx.r3.u32), wwe2k14::logo_slots::Count());  // returns r3 = the buffer, as the game's
}

// SKIP-ORIGINAL: the eight getters below answer a loaded index of 20 or more from the side block (SideCase, Count() > 20 only); every other call runs the original
REX_HOOK_RAW(sub_822DF100) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, true, e)) return __imp__sub_822DF100(ctx, base);
  ctx.r3.u64 = Ld32(base, e.type);
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF130) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, true, e)) return __imp__sub_822DF130(ctx, base);
  ctx.r3.u64 = TextureOf(base, e);
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF188) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r4.u32, ctx.r5.s32, true, e)) return __imp__sub_822DF188(ctx, base);
  const uint32_t out = ctx.r3.u32;
  Call(ctx, base, sub_822FEF50, out, TextureOf(base, e));
  ctx.r3.u64 = out;
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF210) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, false, e)) return __imp__sub_822DF210(ctx, base);
  ctx.r3.u64 = e.tga;
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF228) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, true, e)) return __imp__sub_822DF228(ctx, base);
  ctx.r3.u64 = Ld32(base, e.sum);
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF258) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, true, e)) return __imp__sub_822DF258(ctx, base);
  ctx.r3.u64 = Ld32(base, e.slot);
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF288) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, false, e)) return __imp__sub_822DF288(ctx, base);
  ctx.r3.u64 = e.header;
}
// SKIP-ORIGINAL: an index of 20 or more answered from the side block (SideCase); every other call runs the original
REX_HOOK_RAW(sub_822DF2A0) {
  using namespace wwe2k14::logo_slots_cas;
  Entry e;
  if (!SideCase(base, ctx.r3.u32, ctx.r4.s32, true, e)) return __imp__sub_822DF2A0(ctx, base);
  ctx.r3.u64 = Call(ctx, base, sub_827D8B20, e.header);
}
