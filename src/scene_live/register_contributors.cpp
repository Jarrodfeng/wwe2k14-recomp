// S115 SPLIT S3 (tools/compile/app_units.py): Wwe2k14App, the live scene's class contributors (S3a). The class is declared in src/wwe2k14_app.h; this unit is a member of the
// main group (CMakeLists.txt WWE2K14_MAIN_SOURCES: src/pch_main.h is its precompiled header). Moved verbatim out of the class.
#include "../wwe2k14_app.h"

// S115 S3 commit 2: what this body names, each header the one that declares it (SPLIT3PROBE section 3; the compiler judges the list).
// S115 LONGPOLE: the particles, stage fx, screens and crowd registrations are src/scene_live/register_contributors_stage.cpp's
// (their glue headers: this unit no longer includes particle_glue.h, stage_fx_glue.h, screen_planes_glue.h, crowd_hooks.h).
#include "../renderer_game/removed_switches.h"  // wwe2k14_scene_records (it came through crowd_hooks.h before)
#include "../app/app_cvars.h"
#include "../dev_build.h"
#include "../renderer_game/owner_globals.h"
#include "../renderer_game/scene_frame.h"
#include "../renderer_scene/skeleton_want.h"
#include "../renderer_scene/weapon_plan.h"
#include "arena_hooks.h"
#include "arena_world_contrib.h"
#include "caster_contrib.h"
#include "circle_contrib.h"
#include "crowd_contrib.h"
#include "guest_model_contrib.h"
#include "inputs_core.h"
#include "inputs_glue.h"
#include "light_state_contrib.h"
#include "liquid_contrib.h"
#include "movie_planes.h"
#include "movie_planes_tap.h"
#include "plane_contrib.h"
#include "quads2d_contrib.h"
#include "ring_rows_contrib.h"
#include "sphere_contrib.h"
#include "weapon_glue.h"
#include "weapon_rows_contrib.h"
#include "wrestler_contrib.h"
#include "wrestler_hook.h"
#include "wrestler_light_latch.h"

void Wwe2k14App::RegisterSceneContributors() {
    // S101 lane 1 (Phase C wiring): the live scene writer's class contributors register once, here, before any sink can attach
    // (live_scene.h: "Registration happens once, at startup, before Enabled() can become true"). Only when scene records are asked
    // for: with --wwe2k14_scene_records off (the default, and refused by timed / speed runs) nothing registers and every class hook
    // returns at its first check.
    // S103 P4F (review F2): the guest movie planes arm from the SAME predicate the flush copy runs on (movie_planes_tap Active(): armed always), whether or not scene records are on.
    if (wwe2k14::movie_planes_tap::Active()) {
      rdr_scene::live::movieplanes::g_guest_planes.store(true, std::memory_order_relaxed);   // MovieOurs takes its planes from the store the plane flush fills
      REXLOG_INFO("[wwe2k14][movie] guest movie planes armed: the plane flush copies every display set; MovieOurs draws our uploads");
    }
    if (REXCVAR_GET(wwe2k14_scene_records)) {
      wwe2k14::scene_live::InstallArena(game_data_root());  // C3: the slot provider + the arena contributor (lane 28)
      rdr_scene::live::RegisterWrestlers();                  // C4: node palettes from the skeleton updates (lane 29)
#if defined(__ANDROID__)   // guestmodel and the PW-2 rows stay off on a non-4 KB page kernel (a conservative extra; the other page-checked readers still run there, with one WARN: check-then-copy, no fault recovery)
      const bool page_checked_readers = wwe2k14::wrestlers::HostPagesOk();
      REXLOG_INFO("[scene][live] page-checked readers (guestmodel CAW bodies, PW-2 weapon rows): {} (host page size {})", page_checked_readers ? "registered" : "NOT registered: the host page size is not 4096 (conservative; no fault recovery for check-then-copy reads)", rex::memory::page_size());
#else
      const bool page_checked_readers = true;
#endif
      if (page_checked_readers) {   // S103 CW-2: the game's finished geometry is read for a model no record can name (the CAW body); the wrestler class sizes the skeletons, a declared link makes a model nameable
        rdr_scene::live::guestmodel::g_want = [](uint32_t m) { return rdr_scene::live::Wrestlers().GuestModelWanted(m); };   // S105 CAWP: a current piece link with a count is read too (the dog tag: the update hook never sizes it)
        rdr_scene::live::guestmodel::g_is_named = [](uint32_t m) { return rdr_scene::live::Wrestlers().RecordCanName(m); };   // S103 CW-2b: the emitter's own three sources (CW2_review bug 1)
        rdr_scene::live::guestmodel::Register();   // off Windows the reads are page-checked (wrestler_hook.h)
      }
      wwe2k14::scene_inputs_glue::Register();                // S103 A: the scene's run-time inputs (post settings, model alpha) read at the latch, outside the walks (after the wrestlers: it reads their kept set)
      wwe2k14::scene_weapons_glue::Register();   // S103 PW-1: the weapon manager's slots (kScWeaponSlots, 59) read at the latch (our drawer needs the rows)
      AddParticleContributor();   // S115 LONGPOLE: S103 F2 / F5 particles, after the inputs (src/scene_live/register_contributors_stage.cpp)
      wwe2k14::q2d_tap::RegisterContributor();               // S103 L2a (LANDING2_PLAN.md P1): the 2D rows + holes into record j at the latch (only with --wwe2k14_rdr_2d_record on)
      rdr_scene::g_skeleton_want_hooks.want = [](uint32_t m, uint32_t n) { rdr_scene::live::Wrestlers().WantSkeleton(m, n); };   // lane 207: own-skeleton pieces (hair, pads) the scene core joined
      rdr_scene::g_skeleton_want_hooks.unwant = [](uint32_t m) { rdr_scene::live::Wrestlers().UnwantSkeleton(m); };
      rdr_scene::live::wlatch::g_ours_fn = [](uint64_t f) { return scene_frame::Ours(f); };   // S103 A8: the wrestler light state is synthesized only on OURS frames (and only behind wlatch::g_on)
      if (REXCVAR_GET(wwe2k14_scene_light_states)) rdr_scene::live::lights::RegisterLightStates();  // S101 lane 109 (LS1): R at every model call -> kScLightStates / kScLightRefs (own switch: F2)
      rdr_scene::live::circles::RegisterCircles();
      rdr_scene::live::plane::RegisterPlane();  // lane 139 (SH3 slice 2): the plane chain constants -> kScPlaneFrames / kScPlaneDraws
      if (REXCVAR_GET(wwe2k14_scene_light_states)) { rdr_scene::live::arenaworld::Worlds().emit_clock = wwe2k14::IsDevBuild() && REXCVAR_GET(wwe2k14_scene_arena_clock_dev);   /* S103: DEV ONLY (dev_cvar_lint) */ rdr_scene::live::arenaworld::RegisterArenaWorlds(); }  // lane 130: the arena's object worlds + the stage clock -> kScArenaWorlds (rides the light-state switch: Check J1)
      // PW-2 copies guest memory at the call: page-checked off Windows (wrestler_hook.h GuestRangeReadable), so it runs on the phone too
      // S103 SMF (BUG2 8): the tracker switches are set BEFORE RegisterWeaponRows() makes the hooks live (plain values read on game threads)
      rdr_scene::live::weaponrows::Rows().tracker.stage_enabled = REXCVAR_GET(wwe2k14_rdr_stage_structs);   // S103 CGF review 1
      rdr_scene::live::weaponrows::Rows().tracker.gm_enabled = rdr_scene::live::weaponrows::Rows().tracker.blood_enabled = REXCVAR_GET(wwe2k14_rdr_gm_sets);   // S103 GBR
      if (page_checked_readers) { rdr_scene::live::weaponrows::RegisterWeaponRows(); rdr_scene::weapons::g_force_arena_fixed_props = REXCVAR_GET(wwe2k14_rdr_arena_fixed_props); }  // S103 LDR: per record the rows draw the steps / desk; the switch forces the old fixed copies  // S103 PW-2: the weapons' per-call rows -> kScWeaponCalls / kScWeaponNodes (read only)
      AddStageFxContributor();   // S115 LONGPOLE: S103 C2 stage writers, after the arena contributor and worlds (src/scene_live/register_contributors_stage.cpp)
      if (page_checked_readers) rdr_scene::live::liquid::RegisterLiquid();   // S103 SWF: the wrestlers' liquid maps (--wwe2k14_rdr_liquid_map, default on): the sweat node's items recorded at its entry (liquid_glue.h); the record's rows feed the host's map pass (live_map_sweat.cpp)
      // Our wrestler draws read the game's sphere occluders: a body with no row draws strength 0. The reads are page-checked off Windows (wrestler_hook.h ReadWord), as the liquid maps above.
      // (S115 DEADPATH: the ring / caster / wrestlers D3 record arms that stood below read switches the stream-free build defines as constant false, removed_switches.h.)
      if (page_checked_readers) rdr_scene::live::spheres::RegisterSpheres();   // S111 SPHEREOCC: the CCSO update's spheres -> record section 27 -> the body's VS c168-c171 (sphere_join.h); read only
      AddScreensContributor();   // S115 LONGPOLE: S103 M stage screens (src/scene_live/register_contributors_stage.cpp)
      AddCrowdContributor();   // S115 LONGPOLE: C2 crowd members / palettes / cards, pose objects, floor people (src/scene_live/register_contributors_stage.cpp)
      wwe2k14::rdr_reader::g_crowd_game_root = game_data_root().string();
      REXLOG_INFO("[scene][live] classes registered: arena, wrestlers, crowd{} (scene records on)", REXCVAR_GET(wwe2k14_scene_light_states) ? ", lights, arena_worlds" : "");
    }
    // S101 Check H2 (run 7075 / 7076): every promoted class reads the player's game folder, not only the record-fed ones: the UI needs no scene
    // records, and the ring / flashes must not depend on the arena switch being on too. The root is only a path; a hook that is off never reads it.
    // Every class is ours: the game folder is always set
    wwe2k14::rdr_reader::g_crowd_game_root = game_data_root().string();
  }
