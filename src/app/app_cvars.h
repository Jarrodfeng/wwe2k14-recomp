// S115 S3 commit 2: the App's own switch declarations (moved verbatim out of src/wwe2k14_app.h's module list, then src/app_modules.h). Every unit
// of the App (src/app/*.cpp, src/scene_live/register_contributors.cpp) includes it; the switches are DEFINED in the cvar shards (src/cvars).
#pragma once

#include <rex/cvar.h>

#include <cstdint>
#include <string>

REXCVAR_DECLARE(bool, wwe2k14_rdr_liquid_map);

// Debug: log big-endian guest words at launch, e.g. --wwe2k14_dump_words=0x835A97E4:11,0x82000000:4
// (used to read jump tables and pointer tables that live inside the encrypted XEX).
REXCVAR_DECLARE(std::string, wwe2k14_dump_words);

// Xenia's known-good 2K14 setting is gpu = "vulkan" (CLAUDE.md); its D3D12 path faults on this title
// (PLAYBOOK: nvlddmkm event 153 -> "Graphics device lost"). Needs an SDK built with REXGLUE_USE_VULKAN=ON;
// falls back to "any" if the plugin lacks the requested backend.
REXCVAR_DECLARE(std::string, wwe2k14_gpu_backend);

// ReXGlue deliberately leaves cache: (the 360 HDD cache partition) unmounted (system/runtime.cpp SetupVfs),
// so 2K14's opens of cache:\EditEx.cac and cache:\CAR.cac fail. Experiment for the Create a Logo ->
// Lettering crash (PLAYBOOK session 3): mount a host folder there instead.
// Session 95: the CPU / upload power set, one switch, OFF until its check passes (each part is its own SDK flag and still
// works alone; gpu_hot_pages_frames left the set in the review, `became hot` 0 in every log: vulkan_upload_hoist_merge, vulkan_hoist_tight_barrier, kernel_cs_spin_pause,
// kernel_timestamp_tick_ms, present_ui_idle_wait_ms, wwe2k14_low_power_spin_us / _sleep_us, wwe2k14_load_turbo_vblank_hz).
REXCVAR_DECLARE(bool, wwe2k14_scene_light_states);
REXCVAR_DECLARE(bool, wwe2k14_rdr_guestmodel);
REXCVAR_DECLARE(bool, wwe2k14_rdr_weapons);
REXCVAR_DECLARE(bool, wwe2k14_rdr_stage_structs);
REXCVAR_DECLARE(bool, wwe2k14_rdr_gm_sets);
REXCVAR_DECLARE(bool, wwe2k14_rdr_arena_fixed_props);
REXCVAR_DECLARE(bool, wwe2k14_scene_arena_clock_dev);
REXCVAR_DECLARE(bool, wwe2k14_scene_circles);
REXCVAR_DECLARE(bool, wwe2k14_scene_plane);
REXCVAR_DECLARE(bool, wwe2k14_s95_lean);

// Session 7b: one switch for 1440p 60 fps (see OnPreSetup).
// Session 8 (2026-10-09): ON by default, Jarrod's decision after his visual check of review batch 1 (edges, crowd,
// motion, menus, Create a Wrestler all clean at 1440p/4K). =false restores the original look (720p, the game's 4x MSAA,
// 30 fps entrances). Later: follow the monitor's native resolution.
REXCVAR_DECLARE(bool, wwe2k14_preset_1440p60);
// Session 7c: the same at 4K (resolution_scale=3).
REXCVAR_DECLARE(bool, wwe2k14_preset_4k60);
// Session 41 (low-spec step 2, docs\native\LOWSPEC_PLAN.md): one switch for integrated graphics (see OnPreSetup).
REXCVAR_DECLARE(bool, wwe2k14_preset_low);
// Session 43 (stretch S4, docs\native\STEAM_DECK.md): groundwork for a Steam Deck preset (see OnPreSetup). Default
// off; nothing detects the Deck yet. Untested on a Deck.
REXCVAR_DECLARE(bool, wwe2k14_preset_deck);
// Session 22 item 1: one switch for a 165 Hz monitor (default off until Jarrod's flicker check; see OnPreSetup).
REXCVAR_DECLARE(bool, wwe2k14_preset_165);

// Session 95 (item F6, gpu_d3d_decouple phase 2): 120 presented pictures a second at logic 60, in place of 120 whole game steps a second.
REXCVAR_DECLARE(bool, wwe2k14_decouple_120);

// Session 101 (Jarrod 2026-11-13 02:4x stretch interview, DECISIONS): where a class passed its Check K rows, its promotion goes DEFAULT ON on the
// session branch only (unreleased; a release decides it again). PC and phone (the phone since 2026-11-13 11:1x, Jarrod: the night APK must show tonight's work).
// Bundle 2 DEFAULT ON since 2026-11-13 15:2x (Jarrod: "I want everything on"; DECISIONS), PC and phone (the RC APK playtest is its first phone run).
REXCVAR_DECLARE(bool, wwe2k14_s101_promotions2);
// S102 bundle 3 (Jarrod 2026-11-15 08:1x, DECISIONS): every renderer lever the Surface measured and kept (tools\surface\base_flags.txt minus the bench-fidelity and diagnostic lines) is a player default, PC and phone.
REXCVAR_DECLARE(bool, wwe2k14_s102_bundle3);
REXCVAR_DECLARE(bool, wwe2k14_s101_promotions);

#if defined(__ANDROID__)
REXCVAR_DECLARE(int32_t, wwe2k14_android_pin_cpu);
#endif

// Session 83 (GitHub #61 / #80): default on. MATCH HIGHLIGHTS needs it: sub_8260AC58 checks cache:\ for 157 MB free
// (2400 x 64 KB), creates cache:\Spectacular.rps at that size and only then sets the replay flag 0x83767CF8; without
// cache: the post-match menu's MATCH HIGHLIGHTS was off in every build. The game also creates CAR.cac / EditEx.cac.
REXCVAR_DECLARE(bool, wwe2k14_present_mailbox);
REXCVAR_DECLARE(bool, wwe2k14_mount_cache);
