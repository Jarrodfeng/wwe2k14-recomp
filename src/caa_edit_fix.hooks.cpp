// caa_edit_fix.hooks.cpp: the strong definitions of caa_edit_fix.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of caa_edit_fix.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "caa_edit_fix.h"

//@ hook_units: mark replaces=1 wrap=0 lines=19
// GBF-7 (see the head of this file).
REX_HOOK_RAW(sub_82372EE8) {
  using namespace wwe2k14::caa_edit_fix;
  const JobPlan p = PlanEditJob(GuestMem(base), ctx.r4.u32);
  if (p.machine) {
    const uint32_t cat = GuestMem(base).U32(p.machine + kMachineCategory);
    Call(ctx, base, sub_822A5DC8, p.machine);  // the edit job, now, on this thread (it clears the machine's busy word +140)
    PutU32(base, p.clear_at, 0);               // the job queued below runs no callback
    const uint32_t n = ++g_inline_jobs;
    REXLOG_INFO("[wwe2k14][caa_edit_fix] edit job run on the editor's thread, not the worker (category {}, #{}) (GBF-7)", cat, n);
  }
  __imp__sub_82372EE8(ctx, base);
}

// GBF-8 (see the head of this file).
REX_HOOK_RAW(sub_83378DF8) {
  wwe2k14::caa_edit_fix::RealignHost(ctx, base, ctx.r3.u32);
  __imp__sub_83378DF8(ctx, base);
}
