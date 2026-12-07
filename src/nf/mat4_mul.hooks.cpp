// mat4_mul.hooks.cpp: the strong definitions of mat4_mul.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of mat4_mul.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if ((defined(__x86_64__) || defined(_M_X64)) || defined(WWE2K14_NF_ANDROID))
#include "mat4_mul.h"
#endif

//@ hook_units: mark replaces=1 wrap=1 lines=1
#if ((defined(__x86_64__) || defined(_M_X64)) || defined(WWE2K14_NF_ANDROID))
WWE2K14_NATIVE_FN(sub_82296630, wwe2k14::nf_mat4_mul::Spec)
#endif
