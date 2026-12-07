// component_find_by_tag.hooks.cpp: the strong definitions of component_find_by_tag.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of component_find_by_tag.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if (defined(__x86_64__) || defined(_M_X64))
#include "component_find_by_tag.h"
#endif

//@ hook_units: mark replaces=1 wrap=1 lines=1
#if (defined(__x86_64__) || defined(_M_X64))
WWE2K14_NATIVE_FN(sub_82C31CB0, wwe2k14::nf_component_find_by_tag::Spec)
#endif
