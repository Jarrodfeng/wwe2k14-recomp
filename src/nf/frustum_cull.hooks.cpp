// frustum_cull.hooks.cpp: the strong definitions of frustum_cull.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of frustum_cull.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if (defined(__x86_64__) || defined(_M_X64))
#include "frustum_cull.h"
#endif

//@ hook_units: mark replaces=1 wrap=1 lines=1
#if (defined(__x86_64__) || defined(_M_X64))
WWE2K14_NATIVE_FN(sub_8250E110, wwe2k14::nf_frustum_cull::Spec)
#endif
