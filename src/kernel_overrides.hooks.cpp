// kernel_overrides.hooks.cpp: the strong definitions of kernel_overrides.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of kernel_overrides.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "kernel_overrides.h"

//@ hook_units: mark replaces=1 wrap=0 lines=4
REX_HOOK(__imp__MmAllocatePhysicalMemoryEx,wwe2k14::MmAllocatePhysicalMemoryExOverride)
REX_HOOK(__imp__NtCreateFile, wwe2k14::NtCreateFileOverride)
REX_HOOK(__imp__NtOpenFile, wwe2k14::NtOpenFileOverride)
REX_HOOK(__imp__VdSwap, wwe2k14::VdSwapOverride)
