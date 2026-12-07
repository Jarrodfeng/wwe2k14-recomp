// S115 V2WRITER (docs\research\s115\VIEWRDR.md section 5, decision B): the Arena Viewer as a WRITER of the scene record. Every frame the viewer's
// scene is written into rdr_scene::SceneTables in memory and drawn by the game's own entry (LiveSceneDraw::DrawLive, scene_draw_own.h); the
// `record PATH` command writes the same tables to a .rsc (scene_record_out.cpp). One writer, so a viewer record drawn offline (rsc_draw) and the
// viewer's own picture come from the same rows.
// Families: each lane adds its rows in its OWN writer_<family>.cpp and one call in SceneWriter::Fill (scene_writer.cpp); never in another's file.
//   writer_models.cpp (V2): arena, ring (inside the arena model), props, wrestlers with attires and their pose.
//   scene_writer.cpp  (V2): the header, the camera, and the frame's own facts (the no-stage stamp).
//   writer_lights.cpp (V3): the arena's sets by id, the per-model sets + per-mesh choice, the wrestlers' sets, the entrance flag.
//   writer_post.cpp   (V3): the post settings row (the arena's preset), the clear colour, the retro overlay's final-frame 2D rows (drawn by final_own.h).
//   Empty until their lanes: maps (V4 writer_maps.cpp), screens / flashes / crowd / particles (V5 writer_show.cpp), the highlight (V6: a StageHook, not a row).
// Headers only from src\renderer_scene's record side: no renderer, no game, no SDK.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "camera.h"
#include "renderer.h"
#include "../../renderer_scene/record_io.h"

namespace view {

// What the writer reads: the viewer's models as its backend holds them (view::Renderer::Models), the scene's bounds (the clip planes come from
// their diagonal, as in every backend's shot) and the viewer's frame counter (the record's guest frame: the drawer steps its per-record state on it).
// S115 V3LIGHTPOST: the viewer's look switches that are rows of the record (docs\research\s115\V3LIGHTPOST.md "The viewer's look knobs").
struct Look {
  bool entrance = false;                                       // the entrance look (Renderer::EntranceLook): the kSlEntrance row
  const std::map<int, assets::LightSet>* set_edits = nullptr;  // the lighting director's edits by set id (Renderer::SetEdits)
  const assets::LightSet* override_set = nullptr;              // the A/B override of every non-wrestler mesh (Renderer::OverrideSet); null = off
  float clear[3] = {0.12f, 0.14f, 0.18f};                      // the background, display values (Renderer::ClearColour)
};
struct Scene {
  const std::vector<GpuModel>* models = nullptr;
  float bmin[3] = {0, 0, 0}, bmax[3] = {0, 0, 0};
  uint64_t frame = 0;
  Look look;
};
Scene SceneOf(const Renderer& r, uint64_t frame);

// One viewer model in the record's terms: its asset by name and what it is, from the model's label ("[actor NAME ]arena N",
// "wrestler N attire M[ [custom NAME]]", "prop N", "'NAME' (arena N)" for a created arena). ok = false: not recordable (ring props, entrance pieces).
struct ModelAsset {
  rdr_scene::AssetKind kind = rdr_scene::AssetKind::Model;
  std::string pac, entry, id;   // id: a prop's object id ("prop:N")
  uint32_t variant = 0;
  int arena = -1, wrestler = -1;   // S115 V2ROWS: the arena number / the character id (-1 = not one)
  std::string actor;               // the label's actor name; "slot:N" = the game's character slot the viewer was told (viewer_main.cpp DoLoad {"slot":N})
  bool ok = false;
};
ModelAsset AssetOfLabel(const std::string& label);
// "pac|entry|variant": the key the record's asset is loaded by (viewer_assets.h HeldModels, rf::AssetSource::Load's three arguments).
std::string AssetKey(const std::string& pac, const std::string& entry, uint32_t variant);

// S115 V2ROWS planted twin (TEST ONLY, the load_plants.h form: a flag, never a getenv in player code, tools\scene\getenv_lint.py): true = Fill writes the
// record's camera unconverted (the viewer's space, not the game's), the twin tools\assets\own_scene_check.py's reference must fail. Set only by the
// viewer's --plant-camera-space argument (viewer_main.cpp); nothing a player starts passes it.
inline bool& CameraSpacePlant() {
  static bool v = false;
  return v;
}

class SceneWriter {
 public:
  // Fills `out` (recycled first) with the scene `s` seen by `cam` in a w x h picture. Returns the number of models it could not write (labels not recognised).
  static uint32_t Fill(const Scene& s, const Camera& cam, int w, int h, rdr_scene::SceneTables& out);
};

// The family writers (each appends to `out`, never resets it). Returns the models not written.
uint32_t WriteModels(const Scene& s, rdr_scene::SceneTables& out);   // writer_models.cpp
void WriteLights(const Scene& s, rdr_scene::SceneTables& out);       // writer_lights.cpp (S115 V3LIGHTPOST; after the models: it names their objects' sets)
void WritePost(const Scene& s, rdr_scene::SceneTables& out);         // writer_post.cpp (S115 V3LIGHTPOST)
// S115 V2ROWS: the arena model `arena_model` (arena number `arena`) as the game's rows: its stage-slot set with light sets and screens (ArenaContributor::Emit)
// and its crowd (crowd_contrib Emit). false = nothing written (the model holds no "slot K" part).
bool WriteArena(const GpuModel& arena_model, int arena, rdr_scene::SceneTables& out);   // writer_arena.cpp

}  // namespace view
