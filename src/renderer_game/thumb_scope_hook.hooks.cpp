// thumb_scope_hook.hooks.cpp: the strong definitions of thumb_scope_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of thumb_scope_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "thumb_scope_hook.h"
#include "../d3d_noring.h"  // hook_units: defines wwe2k14::d3d_noring::TakeRecord (declared only in d3d_layer.h)
#include "../d3d_textures.h"  // hook_units: defines wwe2k14::d3d_tex::OnDraw (declared only in d3d_layer.h)

//@ hook_units: mark replaces=1 wrap=0 lines=7
// 0x8274FF48 the replay-thumbnail object's render method (r3 = the object; [r3+24] == 2 marks a thumbnail object, P2D 2.2). The original always runs; the scope only changes how the 2D tap counts the
// frame-restore draw inside it.
REX_HOOK_RAW(sub_8274FF48) {
  const uint32_t obj = ctx.r3.u32;
  wwe2k14::thumb_scope::Scope scope(obj && wwe2k14::d3d_layer::Ld32(base, obj + 24) == 2);
  __imp__sub_8274FF48(ctx, base);
}
