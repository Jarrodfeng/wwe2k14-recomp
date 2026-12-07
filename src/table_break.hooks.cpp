// table_break.hooks.cpp: the strong definitions of table_break.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of table_break.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "table_break.h"

//@ hook_units: mark replaces=1 wrap=0 lines=3
// The two latch writers of the weapon vtable 0x82020108 (TABLELATCH section 1): THE emitter of `break what=table`.
REX_HOOK_RAW(sub_825DDEC0) { wwe2k14::table_break::OnLatchWrite<__imp__sub_825DDEC0>(ctx, base); }
REX_HOOK_RAW(sub_825DDFA0) { wwe2k14::table_break::OnLatchWrite<__imp__sub_825DDFA0>(ctx, base); }
