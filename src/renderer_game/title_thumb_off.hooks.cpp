// title_thumb_off.hooks.cpp: the strong definitions of title_thumb_off.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of title_thumb_off.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "title_thumb_off.h"
#include "../d3d_noring.h"  // hook_units: defines wwe2k14::d3d_noring::TakeRecord (declared only in d3d_layer.h)
#include "../d3d_textures.h"  // hook_units: defines wwe2k14::d3d_tex::OnDraw (declared only in d3d_layer.h)

//@ hook_units: mark replaces=1 wrap=0 lines=5
// SKIP-ORIGINAL: OnJobEnter defers the title thumbnail callback until its picture is here (the present runs it later); every other call runs the original
REX_HOOK_RAW(sub_833438B0) {
  if (wwe2k14::title_thumb::OnJobEnter(ctx, base)) return;
  __imp__sub_833438B0(ctx, base);
}
