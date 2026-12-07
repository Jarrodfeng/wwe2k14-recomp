// table_fire.hooks.cpp: the strong definitions of table_fire.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of table_fire.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "table_fire.h"

//@ hook_units: mark replaces=1 wrap=0 lines=4
// ORIGINAL-IN: OnTableStep
REX_HOOK_RAW(sub_825FB230) { wwe2k14::table_fire::OnTableStep(ctx, base); }
// ORIGINAL-IN: OnPlay
REX_HOOK_RAW(sub_82607778) { wwe2k14::table_fire::OnPlay(ctx, base); }
