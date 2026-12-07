// S110 CVARSHARD: the case ring's five cvars, DEFINED by hand. They used to be defined in src\case\case_hook.h under `#ifdef WWE2K14_CASE_CVARS` (bookmark.h defined the macro: "defined here, once"; the
// standalone builds, case_selftest and the phone's case code, include case_hook.h without the SDK and never saw them). The generator (tools\compile\cvar_shard.py) would have copied that
// macro into a shard, where nothing defines it, so these five are not generated: the shards are always built into the game target, which is the one unit that defined them.
// S115 S3 review: the macro is gone; src\bookmark.h (their one reader) declares them and holds ConfigFromCvars.
// Every other cvar of the headers is in src\cvars\cvars_<n>.cpp (generated: do not edit those).
#include <cstdint>
#include <string>

#include <rex/cvar.h>

#include "cvar_defaults.h"   // kCaseMbDefault (192 on phones, 512 elsewhere)

REXCVAR_DEFINE_BOOL(wwe2k14_case, false, "wwe2k14", "Session 101: keep the last seconds in memory for the bug button (case zip). Off by default; on by itself for a +dev PC build with --wwe2k14_rdr_owner");
REXCVAR_DEFINE_BOOL(wwe2k14_case_auto, false, "wwe2k14", "Session 101: an automatic hitch bookmark also writes a case zip (needs the case ring on). Default off");
REXCVAR_DEFINE_DOUBLE(wwe2k14_case_window_s, 5.0, "wwe2k14", "Session 101: seconds of frames the case ring keeps");
REXCVAR_DEFINE_INT32(wwe2k14_case_mb, kCaseMbDefault, "wwe2k14", "Session 101: the case ring's byte cap in MB (phones: 192)");
REXCVAR_DEFINE_STRING(wwe2k14_case_dir, "", "wwe2k14", "Session 101: where case zips go (default: out\\cases in a +dev build, cases\\ beside the exe otherwise; phone: the app's files folder cases\\)");

// S110 ENTRWAIT2: declared by src\scene_start_wait_hooks.h; defined here by hand (a landing applies a note's edits and cannot run tools\compile\cvar_shard.py, which would move a header definition).
REXCVAR_DEFINE_INT32(wwe2k14_scene_start_wait, -1, "wwe2k14",
                     "S110 ENTRWAIT2: the game's scene start (an entrance, a match with no entrance) waits behind its loading card until our scene's loads are done, so its own fade "
                     "in runs over a drawn scene. -1 = on in normal play, off in replay / det mode and in input-script runs; 1 = on (a check run); 0 = off")
    .range(-1, 1);

// S114 PADVIS: declared by src\touch_padvis.h; defined here by hand (as ENTRWAIT2 above).
REXCVAR_DEFINE_BOOL(wwe2k14_menu_touch, true, "wwe2k14",
                    "S114 (Android): touch on the menus (tap to pick, tap again to go in); the touch controls hide on the menus and a corner icon "
                    "brings them back, the pause keeps them. Off = the touch controls show everywhere and touching the menus does nothing. The "
                    "phone launcher's MENU TOUCH");

// S115 GAMEROOT (save slots): declared by src\shared_root.h; defined here by hand (as ENTRWAIT2 above).
REXCVAR_DEFINE_STRING(wwe2k14_shared_root, "", "wwe2k14",
                      "S115 GAMEROOT (save slots): the machine's folder, for what every save slot shares: cache_partition (MATCH HIGHLIGHTS), "
                      "achievements, keybinds.toml and, when --cache_root is not given, the SDK's cache (shaders, pipelines). Each slot's save stays "
                      "under --user_data_root. Empty (default) = the save folder, as before. Give it on the command line (the cache is placed before "
                      "the settings file is read)");

// S115 HOOKWAIT: declared by src\renderer_game\frame_tick.h; defined here by hand (as ENTRWAIT2 above).
REXCVAR_DEFINE_BOOL(wwe2k14_record_after_release, true, "wwe2k14",
                    "S115 HOOKWAIT: the scene record's build (every contributor's Emit, the check, the hand-over to the renderer) runs after the game releases its "
                    "update threads, not while they wait at the frame barrier; the present only takes the inputs. Off = the whole build at the present, as before");

// S115 ENTRSYNC: declared by src\entrance_sync.h; defined here by hand (as ENTRWAIT2 above). On for phones (the reports), off on a PC until a PC run checks it.
#if defined(__ANDROID__)
#define WWE2K14_ENTRANCE_RATE_FOLLOW_DEFAULT true
#else
#define WWE2K14_ENTRANCE_RATE_FOLLOW_DEFAULT false
#endif
REXCVAR_DEFINE_BOOL(wwe2k14_entrance_rate_follow, WWE2K14_ENTRANCE_RATE_FOLLOW_DEFAULT, "wwe2k14",
                    "S115 ENTRSYNC: an entrance at our 60 fps that falls behind its music and tron (the time the game's 30 would have absorbed passes 0.1 s) "
                    "moves to the game's own 30 fps for the rest of the scene, and later scenes of the run start at 30. Off = the 60 fps entrance as before. "
                    "Replay mode ignores it");
