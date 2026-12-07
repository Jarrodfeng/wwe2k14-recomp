// S115 S3 (docs/research/s115/SPLIT3PROBE.md section 1 F4, section 7.4): the headers that do their work by being INCLUDED. Each holds a namespace-scope
// `inline const bool NAME = (...)` / `= [...] {...}()` that registers a slot, a handler or a switch reader at static initialisation, and nothing the
// App names. Before S3 src/wwe2k14_app.h's module list compiled them; now this unit is their one includer (a header no unit includes is compiled
// nowhere and its registration stops with no error). The gate: tools/compile/self_reg_gate.py (app_units.py --check runs it).
// A member of the main group (CMakeLists.txt WWE2K14_MAIN_SOURCES: src/pch_main.h is its precompiled header).
#include "cas_launch.h"          // --wwe2k14_launch=@cas: scenario::g_cas_tick
#include "caw_live.h"            // !caw: live::g_caw_live
#include "prop_census_cvars.h"   // --wwe2k14_prop_census: the switch reader (kRegistered)
#include "seat_alias.h"          // the seat alias refresh: g_alias_refresh
#include "situation_director.h"  // !director: the replay handler push, the live / tick slots
#include "tex_dump_cvars.h"      // --wwe2k14_tex_dump: the switch reader (kRegistered)
#include "wm30_boot.h"           // --wwe2k14_wm30_direct: scenario::g_wm30_boot_tick
#include "wm30_step.h"           // !wm30 step: the live / tick slots
