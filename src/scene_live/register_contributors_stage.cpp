// S115 LONGPOLE: Wwe2k14App, the stage-side live scene contributors (particles, stage fx, screens, crowd). Carved out of
// RegisterSceneContributors (src/scene_live/register_contributors.cpp) by include family: each statement moved verbatim, a call of the
// member below in its place (same order, same scene-records block). A unit of the main group (CMakeLists.txt WWE2K14_MAIN_SOURCES)
// and of the App's units (tools/compile/app_units.py EXTRA). tools/scene/register_switch_lint.py reads these bodies (REG_BODIES).
#include "../wwe2k14_app.h"

#include "crowd_contrib.h"
#include "crowd_hooks.h"
#include "particle_glue.h"
#include "screen_planes_glue.h"
#include "stage_fx_glue.h"

void Wwe2k14App::AddParticleContributor() {
      wwe2k14::scene_particle_glue::Register(game_data_root().string());   // S103 F5 (the namer's root); S103 F2: the particles read at the latch from the live node (after the inputs: same reader; registers its contributor)
  }

void Wwe2k14App::AddStageFxContributor() {
      wwe2k14::scene_stagefx_glue::Register();               // S103 C2: the stage's live writers (moving slot worlds, screen rows), read at the latch; AFTER the arena contributor (its Targets / Movies) and the arena worlds (the cross-check reads them)
  }

void Wwe2k14App::AddScreensContributor() {
      wwe2k14::scene_screens_glue::Register();               // S103 M: the stage screens' live PlaneSource / ScreenSource (copies at the movie flush; the built-in key -> channel table, STAGE_LIVE_WRITERS.md 2b; --wwe2k14_rdr_screen_bind is a dev override)
  }

void Wwe2k14App::AddCrowdContributor() {
      wwe2k14::crowd_live::RegisterCrowd();                  // C2: members, type palettes, cards (lane 27; its arena from the C3 hook)
      // The crowd is ours: pose objects on, the game folder set (S101 lane 35: the LOD 0 palette of every used type), the floor people observed (S101 lane 82: their op 21)
      rdr_scene::live::crowd::The().SetPoseObjects(true);
      wwe2k14::crowd_live::g_floor_observe.store(true, std::memory_order_relaxed);
  }
