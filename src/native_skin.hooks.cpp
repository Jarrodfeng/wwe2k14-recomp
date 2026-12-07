// native_skin.hooks.cpp: the strong definitions of native_skin.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of native_skin.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "native_skin.h"

//@ hook_units: mark replaces=1 wrap=0 lines=1
WWE2K14_NATIVE_FN(sub_82508738, wwe2k14::native_skin::Spec)
