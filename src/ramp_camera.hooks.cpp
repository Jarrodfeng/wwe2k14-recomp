// ramp_camera.hooks.cpp: the strong definitions of ramp_camera.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of ramp_camera.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "ramp_camera.h"

//@ hook_units: mark replaces=1 wrap=0 lines=24
REX_HOOK_RAW(sub_8257A1F8) {
  using namespace wwe2k14::ramp_camera;
  const uint32_t cam = ctx.r3.u32;
  Lend(base, cam);
  __imp__sub_8257A1F8(ctx, base);
  Apply(ctx, base, cam);
}

REX_HOOK_RAW(sub_8257BD88) {
  using namespace wwe2k14::ramp_camera;
  const uint32_t cam = ctx.r3.u32;
  Lend(base, cam);
  __imp__sub_8257BD88(ctx, base);
  Apply(ctx, base, cam);
}

// A camera object's life starts here: a hold left on an earlier object at this address is over (ramp_camera_core.h Forget).
REX_HOOK_RAW(sub_8257A3F8) {
  using namespace wwe2k14::ramp_camera;
  const uint32_t cam = ctx.r3.u32;
  __imp__sub_8257A3F8(ctx, base);
  std::lock_guard lock(g_mutex);
  Forget(g_hold, cam);
}
