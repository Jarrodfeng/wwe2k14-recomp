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

// hooks: flash_edge_fix.hooks.cpp
