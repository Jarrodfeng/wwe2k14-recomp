// dlc.hooks.cpp: the strong definitions of dlc.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of dlc.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "dlc.h"

//@ hook_units: mark replaces=1 wrap=0 lines=3
REX_HOOK(__imp__XamContentCreateEnumerator, wwe2k14::dlc::CreateEnumeratorOverride)
REX_HOOK(__imp__XamContentCreateEx, wwe2k14::dlc::CreateExOverride)
REX_HOOK(__imp__XamContentClose, wwe2k14::dlc::CloseOverride)
