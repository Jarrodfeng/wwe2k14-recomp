// skin_3bone.hooks.cpp: the strong definitions of skin_3bone.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of skin_3bone.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "skin_3bone.h"

//@ hook_units: mark replaces=1 wrap=0 lines=1
WWE2K14_NATIVE_FN(sub_82508958, wwe2k14::nf_skin_3bone::Spec)
