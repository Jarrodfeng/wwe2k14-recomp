// input_script.hooks.cpp: the strong definitions of input_script.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of input_script.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "input_script.h"

//@ hook_units: mark replaces=1 wrap=0 lines=3
REX_HOOK(__imp__XamInputGetState, wwe2k14::XamInputGetStateOverride)
REX_HOOK(__imp__XamInputGetKeystrokeEx, wwe2k14::XamInputGetKeystrokeExOverride)
REX_HOOK(__imp__XamInputGetCapabilities, wwe2k14::XamInputGetCapabilitiesOverride)
