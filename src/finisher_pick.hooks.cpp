// finisher_pick.hooks.cpp: the strong definitions of finisher_pick.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of finisher_pick.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "finisher_pick.h"

//@ hook_units: mark replaces=1 wrap=0 lines=2
// ORIGINAL-IN: OnPair
REX_HOOK_RAW(sub_825FDE00) { wwe2k14::finisher_pick::OnPair(ctx, base); }
