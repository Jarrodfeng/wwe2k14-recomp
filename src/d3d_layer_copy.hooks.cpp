// d3d_layer_copy.hooks.cpp: the strong definitions of d3d_layer_copy.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of d3d_layer_copy.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "d3d_layer_copy.h"
#include "d3d_noring.h"  // hook_units: defines wwe2k14::d3d_noring::TakeRecord (declared only in d3d_layer.h)
#include "d3d_textures.h"  // hook_units: defines wwe2k14::d3d_tex::OnDraw (declared only in d3d_layer.h)

//@ hook_units: mark replaces=1 wrap=0 lines=23
// SKIP-ORIGINAL: owner mode answers a clear with its device bookkeeping only (owner_null_copy::Clear), and d3d_copy::Clear takes the ones it handles; the original runs for the rest
REX_HOOK_RAW(sub_82CB52B8) {
  if (wwe2k14::owner_null_copy::Clear(ctx, base)) return;
  if (!wwe2k14::d3d_copy::Clear(ctx, base)) __imp__sub_82CB52B8(ctx, base);
}
// SKIP-ORIGINAL: owner mode answers a resolve with its device bookkeeping only (owner_null_copy::Resolve), and d3d_copy::Resolve takes the ones it handles; the original runs for the rest
REX_HOOK_RAW(sub_82CAFB88) {
  if (wwe2k14::owner_null_copy::Resolve(ctx, base)) return;
  if (!wwe2k14::d3d_copy::Resolve(ctx, base)) __imp__sub_82CAFB88(ctx, base);
}
// SKIP-ORIGINAL: d3d_copy::GprSplit replaces the GPR split when it handles the call (its dirty-bit tail runs on the real ring); the original runs when it declines
REX_HOOK_RAW(sub_82CB0F58) {
  if (!wwe2k14::d3d_copy::GprSplit(ctx, base)) __imp__sub_82CB0F58(ctx, base);
}
// BeginTiling / EndTiling: counted pass-through (not called with force_no_msaa).
REX_HOOK_RAW(sub_82CB78E0) {
  if (REXCVAR_GET(wwe2k14_d3d_layer)) wwe2k14::d3d_copy::Fallback(wwe2k14::d3d_copy::kTilingCall, "BeginTiling 0x82CB78E0");
  __imp__sub_82CB78E0(ctx, base);
}
REX_HOOK_RAW(sub_82CB7C50) {
  if (REXCVAR_GET(wwe2k14_d3d_layer)) wwe2k14::d3d_copy::Fallback(wwe2k14::d3d_copy::kTilingCall, "EndTiling 0x82CB7C50");
  __imp__sub_82CB7C50(ctx, base);
}
