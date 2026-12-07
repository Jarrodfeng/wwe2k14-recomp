// omg_wish.hooks.cpp: the strong definitions of omg_wish.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of omg_wish.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "omg_wish.h"

//@ hook_units: mark replaces=1 wrap=0 lines=2
// ORIGINAL-IN: OnTest
REX_HOOK_RAW(sub_825FCEB8) { wwe2k14::omg_wish::OnTest(ctx, base); }
