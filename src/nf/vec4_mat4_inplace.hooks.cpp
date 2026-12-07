// vec4_mat4_inplace.hooks.cpp: the strong definitions of vec4_mat4_inplace.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of vec4_mat4_inplace.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if (defined(__x86_64__) || defined(_M_X64))
#include "vec4_mat4_inplace.h"
#endif

//@ hook_units: mark replaces=1 wrap=1 lines=1
#if (defined(__x86_64__) || defined(_M_X64))
WWE2K14_NATIVE_FN(sub_82C32A88, wwe2k14::nf_vec4_mat4_inplace::Spec)
#endif
