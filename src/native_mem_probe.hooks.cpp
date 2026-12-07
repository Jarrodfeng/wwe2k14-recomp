// native_mem_probe.hooks.cpp: the strong definitions of native_mem_probe.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of native_mem_probe.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "native_mem_probe.h"

//@ hook_units: mark replaces=1 wrap=0 lines=32
// sub_8225EB58 (r3 protect, r4 the result block).
// SKIP-ORIGINAL: with wwe2k14_native_mem_probe on the native probe answers (Run) instead of the original; off runs the original
REX_HOOK_RAW(sub_8225EB58) {
  const wwe2k14::native_mem_probe::InProbe in_probe;  // S110 CASCRASH: the original's ~440 failures too (switch off)
  if (!REXCVAR_GET(wwe2k14_native_mem_probe)) {
    __imp__sub_8225EB58(ctx, base);
    return;
  }
  wwe2k14::native_mem_probe::Probe p;
  p.protect = ctx.r3.u32;
  p.out = ctx.r4.u32;
  wwe2k14::native_mem_probe::Run(ctx, base, p);
  wwe2k14::native_mem_probe::Log(p, wwe2k14::native_mem_probe::Ld32(base, p.out));
}

// sub_8225ED80 (r3 min, r4 max, r5 protect, r6 the result block).
// SKIP-ORIGINAL: with wwe2k14_native_mem_probe on the native probe answers (Run) instead of the original; off runs the original
REX_HOOK_RAW(sub_8225ED80) {
  const wwe2k14::native_mem_probe::InProbe in_probe;  // S110 CASCRASH: the original's ~470 failures per load too (switch off)
  if (!REXCVAR_GET(wwe2k14_native_mem_probe)) {
    __imp__sub_8225ED80(ctx, base);
    return;
  }
  wwe2k14::native_mem_probe::Probe p;
  p.ranged = true;
  p.min = ctx.r3.u32;
  p.max = ctx.r4.u32;
  p.protect = ctx.r5.u32;
  p.out = ctx.r6.u32;
  if (!wwe2k14::native_mem_probe::RunFromTable(ctx, base, p)) wwe2k14::native_mem_probe::Run(ctx, base, p);
  wwe2k14::native_mem_probe::Log(p, wwe2k14::native_mem_probe::Ld32(base, p.out));
}
