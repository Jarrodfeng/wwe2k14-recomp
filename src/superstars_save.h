// wwe2k14 - S105 IMP / S110 SEAT-B: imported superstars reach the game's tables and a save made before them (docs\research\s110\SEAT1.md section 4).
//
// Hook: sub_82818798 = the game's own "new DLC since the save" pass (called from the save load, sub_827F3500, and from the DLC pass end,
// sub_8281DAF0 +5C). After it runs, src\seats.h AfterRowPass seats the library's residents: their pac-list nodes (once), then for each one whose live
// roster row is not active (the game's own rule for a row it keeps) his row and profile. The pass itself never touches a seat (the frame's chEtc rows
// are blank), so the old "clear the pack's bit in the saved DLC mask" trick (src\superstars_mask.h) is gone: the residents no longer ride the DLC
// manager's copy. Game logic, not a renderer hook: it runs in the stream-free and the stream build and on Android. Needs the pack offered
// (superstars::g_active, set by src\dlc.h PatchGate); otherwise nothing changes.
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>

#include "dlc.h"
#include "seats.h"
#include "slot_handover.h"
#include "superstars.h"
#include "superstars_migrate.h"

// hooks: superstars_save.hooks.cpp
