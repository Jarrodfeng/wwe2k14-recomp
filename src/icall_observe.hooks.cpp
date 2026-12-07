// icall_observe.hooks.cpp: the strong definitions of icall_observe.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of icall_observe.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if defined(WWE2K14_COVERAGE)
#include "icall_observe.h"
#endif

//@ hook_units: mark replaces=2 wrap=1 lines=8
#if defined(WWE2K14_COVERAGE) && (!(!defined(WWE2K14_COVERAGE) && !defined(WWE2K14_ICALL_TEST)))
// Slow path of the generated indirect call: the site's target changed (or its first call). Always updates the site's
// word, so a site with one target comes here once.
extern "C" void wwe2k14_icall_seen(uint32_t* last, const char* func, uint32_t lr, uint32_t target) {
  __atomic_store_n(last, target, __ATOMIC_RELAXED);
  if (!wwe2k14::icall::Enabled()) return;
  wwe2k14::icall::Record(func, lr, target);
}

#endif
