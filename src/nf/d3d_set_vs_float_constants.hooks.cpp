// d3d_set_vs_float_constants.hooks.cpp: the strong definitions of d3d_set_vs_float_constants.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of d3d_set_vs_float_constants.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if (defined(__x86_64__) || defined(_M_X64))
#include "d3d_set_vs_float_constants.h"
#endif

//@ hook_units: mark replaces=1 wrap=1 lines=1
#if (defined(__x86_64__) || defined(_M_X64))
WWE2K14_NATIVE_FN(sub_82CB0658, wwe2k14::nf_d3d_set_vs_float_constants::Spec)
#endif
