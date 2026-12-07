// scene_mid_bodies.hooks.cpp: the strong definitions of scene_mid_bodies.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of scene_mid_bodies.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "scene_mid_bodies.h"

//@ hook_units: mark replaces=1 wrap=0 lines=6
REX_EXTERN(__imp__sub_8251E928);
// The game's slot register (see the header): the original first, unchanged; then our read of the table it left.
REX_HOOK_RAW(sub_8251E928) {
  __imp__sub_8251E928(ctx, base);
  wwe2k14::scene_mid_bodies::AfterRegister();
}
