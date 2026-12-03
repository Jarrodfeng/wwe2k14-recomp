// wwe2k14 - S112 CUTFLASHPOS (docs\research\s112\CUTFLASHPOS.md): the hook of the game's crowd flash visibility test sub_823B2470. A GAME BUG FIX
// (GBF-5, docs\GAME_BUG_FIXES.md; Jarrod 2026-12-03: "I'm treating it as say a game bug level fix, that the checks should work in cutscenes as well"):
// it DEPARTS FROM THE GAME ON PURPOSE and applies always, with no switch. At phase word 4 (entrances, scenes, cutscenes) the game's test keeps a flash on
// the view depth alone (0x823B2564: the phase compare branches past the screen test and the character box), so flashes land anywhere on the picture and on
// the wrestlers. After the original, the full rule (src\scene_live\flash_keep.h ApplyEdgeInPhase4 -> GameKeeps, the game's own test at every other phase) judges a
// flash the original marked visible, with the same slot camera; a refused one gets its visible flag cleared and the draw sub_823B27F0 ends it. Function-entry hook: no codegen.
// Guest words are read page-checked and fault-guarded (guest_read.h GuestWordReadable + GuestLoadBe32Guarded, the table_act_log.h Rd32 pattern): at phase 4 the
// rule walks the character chain 0x836F38D0 -> [ch+812] -> [+4] + 48 that the game's own test skips there, so its pointers are not known to be live; an
// unreadable character is left out (as the census does) and an unreadable camera / point leaves the game's answer (kUnread).
// Log: the first refusal once, `[wwe2k14][flash_edge] GBF-5: ...`.
#pragma once

#include <atomic>
#include <cstdint>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "guest_read.h"        // wwe2k14::GuestWordReadable / GuestLoadBe32Guarded (the checked reads)
#include "native_mem_probe.h"  // wwe2k14::native_mem_probe::St32 (guest big-endian words)
#include "scene_live/flash_keep.h"

REX_EXTERN(__imp__sub_823B2470);  // the flash item's visibility test (r3 = the item)

namespace wwe2k14::flash_edge_fix {
inline std::atomic<uint64_t> g_refused{0}, g_kept{0}, g_unread{0};
}  // namespace wwe2k14::flash_edge_fix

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
