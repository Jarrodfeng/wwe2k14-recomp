// focus_widget.hooks.cpp: the strong definitions of focus_widget.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of focus_widget.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "focus_widget.h"

//@ hook_units: mark replaces=1 wrap=0 lines=11
REX_EXTERN(__imp__sub_823BC8C0);
// The shared input mixin's dispatch (r3 = the mixin), called by its update sub_823BD358 at 0x823BD760 once the gates
// passed. The cursor fields are read after the move (the dispatch runs the move sub_823BC968).
REX_HOOK_RAW(sub_823BC8C0) {
  const uint32_t m = ctx.r3.u32;
  __imp__sub_823BC8C0(ctx, base);
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  std::lock_guard<std::mutex> lock(wwe2k14::focus::g_mutex);
  wwe2k14::focus::Record(m, frame);
  wwe2k14::focus::DumpIfAsked(frame);
}
