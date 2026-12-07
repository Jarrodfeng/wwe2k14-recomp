// post_origin_hook.hooks.cpp: the strong definitions of post_origin_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of post_origin_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "post_origin_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=12
REX_HOOK_RAW(sub_82C1F420) {
  rdr_adapter::origin::PostSiteScope scope(uint32_t(ctx.lr));
  __imp__sub_82C1F420(ctx, base);
}
REX_HOOK_RAW(sub_82C1F4C0) {
  rdr_adapter::origin::PostSiteScope scope(uint32_t(ctx.lr));
  __imp__sub_82C1F4C0(ctx, base);
}
REX_HOOK_RAW(sub_82C1F610) {
  rdr_adapter::origin::PostSiteScope scope(uint32_t(ctx.lr));
  __imp__sub_82C1F610(ctx, base);
}
