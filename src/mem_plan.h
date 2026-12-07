// wwe2k14 - S110 REPLAN (docs\research\s110\REPLAN.md): the boot hook, the cvar and the log lines of src\mem_plan_core.h (the why,
// the addresses and the plan table are there). sub_8225F0F0 (r3 = the memory config block 0x8392479C, r4 = the out block: +0 the
// heap block's address, +4 its size granted) has one caller, sub_827FE8A8 +16C, at boot. It reads the window span word (cfg + 24,
// +13C) and the heap block word (cfg + 28); every pair table is read after it returns (sub_827FE8A8 +1A0 the heaps, +1EC..+278 the
// windows) or later (the mode re-cuts read their tables from the image each time they run), so the whole plan is written here,
// before the original, and put back whole when either grant is short (the game's own budget in the room it got).
// --wwe2k14_mem_plan (default on); off: the game's sizes.
// S113 CPUOUT: this is the ONE hook of sub_8225F0F0. It runs the unbound layout first (src\mem_unbound.h Boot, --wwe2k14_mem_unbound);
// the console path below runs, exactly as before, only when that switch is off or the unbound step declines.
#pragma once

#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "mem_plan_core.h"
#include "mem_unbound.h"       // S113 CPUOUT: wwe2k14::mem_unbound::Boot
#include "native_mem_probe.h"  // wwe2k14::native_mem_probe::Ld32 / St32 (guest big-endian words)

REXCVAR_DECLARE(bool, wwe2k14_mem_plan);

REX_EXTERN(__imp__sub_8225F0F0);

// hooks: mem_plan.hooks.cpp
