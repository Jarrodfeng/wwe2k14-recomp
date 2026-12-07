// palette_transpose.hooks.cpp: the strong definitions of palette_transpose.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of palette_transpose.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if ((defined(__x86_64__) || defined(_M_X64)) || defined(WWE2K14_NF_ANDROID))
#include "palette_transpose.h"
#endif

//@ hook_units: mark replaces=1 wrap=1 lines=1
#if ((defined(__x86_64__) || defined(_M_X64)) || defined(WWE2K14_NF_ANDROID))
WWE2K14_NATIVE_FN(sub_82BD7630, wwe2k14::nf_palette_transpose::Spec)
#endif
