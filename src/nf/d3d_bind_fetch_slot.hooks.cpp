// d3d_bind_fetch_slot.hooks.cpp: the strong definitions of d3d_bind_fetch_slot.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of d3d_bind_fetch_slot.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if (defined(__x86_64__) || defined(_M_X64))
#include "d3d_bind_fetch_slot.h"
#endif

//@ hook_units: mark replaces=1 wrap=1 lines=5
#if (defined(__x86_64__) || defined(_M_X64))
// WWE2K14_NATIVE_FN written out, with the Session 100 observer (src\nf\observers.h: the adapter reader's bind trace) ahead of the dispatch.
REX_HOOK_RAW(sub_82CA8B40) {
  if (const auto observer = ::wwe2k14::nf_observers::g_set_texture.load(std::memory_order_relaxed)) observer(ctx, base);
  ::wwe2k14::native_fn::Dispatch<::wwe2k14::nf_d3d_bind_fetch_slot::Spec>(ctx, base, __imp__sub_82CA8B40);
}
#endif
