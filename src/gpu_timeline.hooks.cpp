// gpu_timeline.hooks.cpp: the strong definitions of gpu_timeline.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of gpu_timeline.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "gpu_timeline.h"
#include "frame_split.h"  // S115 HUBSPLIT: frame_split::FenceBegin / FenceEnd (it came through frame_stats.h before)

//@ hook_units: mark replaces=1 wrap=0 lines=14
// Mid-asm hooks (config/timeline_hooks.toml). Global, non-inline: the generated code declares them extern, and
// this header is only included from main.cpp.
void wwe2k14_gpu_wait_begin(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5) {
  (void)r3;
  wwe2k14::frame_split::FenceBegin();  // S102 H3: the wait's wall time for the swap-thread split (--wwe2k14_frame_split)
  // Session 15 (determinism): det_frames counts the thread as blocked while it spins in a GPU wait loop.
  rex::det::EnterWait();
  wwe2k14::low_power::Begin();  // Session 37: a new wait (its first --wwe2k14_low_power_spin_us spin, then sleeps)
  if (!rex::perf::timeline::Enabled()) return;
  const uint32_t device = r4.u32;
  rex::perf::timeline::Record("gwait_b", r5.u32, wwe2k14::FenceCompleted(device),
                              wwe2k14::GuestU32(device + 11036));
}


//@ hook_units: after=da39a3ee5e6b#13 replaces=0 wrap=0 lines=23
void wwe2k14_gpu_wait_end(PPCRegister& r3) {
  wwe2k14::frame_split::FenceEnd();  // S102 H3
  rex::det::LeaveWait();  // Session 15 (determinism): see wwe2k14_gpu_wait_begin
  if (!rex::perf::timeline::Enabled()) return;
  const uint32_t device = wwe2k14::GuestU32(r3.u32);
  rex::perf::timeline::Record("gwait_e", wwe2k14::GuestU32(r3.u32 + 4), wwe2k14::FenceCompleted(device),
                              wwe2k14::GuestU32(device + 11036));
}

void wwe2k14_fence_wait_target(PPCRegister& r30, PPCRegister& r31) {
  if (!rex::perf::timeline::Enabled()) return;
  rex::perf::timeline::Record("fence_target", r30.u32, wwe2k14::FenceCompleted(r31.u32),
                              wwe2k14::GuestU32(r31.u32 + 11036));
}

// Session 15 (determinism): the poll step of every GPU wait loop (sub_82CB1F50, gpu_wait_poll_step).
REX_EXTERN(__imp__sub_82CB1F50);
REX_HOOK_RAW(sub_82CB1F50) {
  DetSerialGpuPoll();
  __imp__sub_82CB1F50(ctx, base);
  // Session 37 (--wwe2k14_low_power, default off): "keep waiting" gives the core back instead of busy-spinning.
  if (REXCVAR_GET(wwe2k14_low_power) && ctx.r3.u32 == 1) wwe2k14::low_power::Between();
}
