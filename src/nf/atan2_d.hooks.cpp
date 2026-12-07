// atan2_d.hooks.cpp: the strong definitions of atan2_d.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of atan2_d.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if (defined(__x86_64__) || defined(_M_X64))
#include "atan2_d.h"
#endif

//@ hook_units: mark replaces=1 wrap=1 lines=1
#if (defined(__x86_64__) || defined(_M_X64))
WWE2K14_NATIVE_FN(sub_82C7A898, wwe2k14::nf_atan2_d::Spec)
#endif
