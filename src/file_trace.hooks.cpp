// file_trace.hooks.cpp: the strong definitions of file_trace.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of file_trace.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "file_trace.h"

//@ hook_units: mark replaces=1 wrap=0 lines=2
REX_HOOK(__imp__NtReadFile, wwe2k14::NtReadFileTraceOverride)
REX_HOOK(__imp__NtReadFileScatter, wwe2k14::NtReadFileScatterOverride)
