// caw_portrait.hooks.cpp: the strong definitions of caw_portrait.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of caw_portrait.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "caw_portrait.h"

//@ hook_units: mark replaces=1 wrap=0 lines=21
REX_HOOK_RAW(sub_82BA86B8) {
  if (uint32_t(ctx.lr) == wwe2k14::caw_portrait::kCameraInstallLr) wwe2k14::caw_portrait::OnCameraInstall(ctx.r30.u32, ctx.r31.u32, ctx.r4.u32);
  __imp__sub_82BA86B8(ctx, base);
}

// SKIP-ORIGINAL: HoldTick holds the portrait's tick while our scene host's picture is pending (the original must not run: G2); otherwise it runs
REX_HOOK_RAW(sub_8341C600) {
  if (wwe2k14::caw_portrait::HoldTick(ctx.r3.u32)) return;
  __imp__sub_8341C600(ctx, base);
}

// SKIP-ORIGINAL: OnUntile answers the portrait's own untile call (G3: the filter checks its return address); every other call runs the original
REX_HOOK_RAW(sub_82CFA318) {
  if (wwe2k14::pack_skip::SkipUntile(uint32_t(ctx.lr))) return;   // S112 TILELINEAR: R4 / R5 / R6 untile memory nothing wrote for an encode nobody draws
  if (uint32_t(ctx.lr) == wwe2k14::caw_portrait::kUntileLr) {
    const wwe2k14::caw_portrait::UntileCall c{uint32_t(ctx.lr), ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32};
    if (wwe2k14::caw_portrait::OnUntile(c)) return;
  }
  __imp__sub_82CFA318(ctx, base);
}

