// sincos_vmx.hooks.cpp: the strong definitions of sincos_vmx.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of sincos_vmx.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if ((defined(__x86_64__) || defined(_M_X64)) || defined(WWE2K14_NF_ANDROID))
#include "sincos_vmx.h"
#endif

//@ hook_units: mark replaces=1 wrap=1 lines=1
#if ((defined(__x86_64__) || defined(_M_X64)) || defined(WWE2K14_NF_ANDROID))
WWE2K14_NATIVE_FN(sub_825D0618, wwe2k14::nf_sincos_vmx::Spec)
#endif
