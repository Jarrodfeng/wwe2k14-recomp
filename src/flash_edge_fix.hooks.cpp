// flash_edge_fix.hooks.cpp: the strong definitions of flash_edge_fix.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of flash_edge_fix.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "flash_edge_fix.h"

//@ hook_units: mark replaces=1 wrap=0 lines=28
// sub_823B2470 (r3 = the flash item; called by the flash draw sub_823B27F0 while the item's +48 is set). GAME BUG FIX GBF-5: departs from the game on purpose, always on (no switch).
REX_HOOK_RAW(sub_823B2470) {
  namespace fk = rdr_scene::live::flashkeep;
  namespace mp = wwe2k14::native_mem_probe;
  namespace ef = wwe2k14::flash_edge_fix;
  const uint32_t item = ctx.r3.u32, r13 = ctx.r13.u32;
  __imp__sub_823B2470(ctx, base);
  const auto word = [base](uint32_t a, uint32_t& v) {
    if (a < 0x1000u || (a & 3u) != 0) return false;
    const void* host = rex::memory::GuestPtr(base, a);
    return wwe2k14::GuestWordReadable(a, host) && wwe2k14::GuestLoadBe32Guarded(host, &v);
  };
  const auto store = [base](uint32_t a, uint32_t v) { mp::St32(base, a, v); };
  switch (fk::ApplyEdgeInPhase4(word, store, r13, item)) {
    case fk::Edge::kRefused:
      if (ef::g_refused.fetch_add(1, std::memory_order_relaxed) == 0)
        REXLOG_INFO("[wwe2k14][flash_edge] GBF-5: a crowd flash the game kept at phase 4 on its depth alone is refused by the screen test / character box (item 0x{:08X})", item);
      break;
    case fk::Edge::kKept:
      ef::g_kept.fetch_add(1, std::memory_order_relaxed);
      break;
    case fk::Edge::kUnread:
      ef::g_unread.fetch_add(1, std::memory_order_relaxed);
      break;
    default:
      break;
  }
}
