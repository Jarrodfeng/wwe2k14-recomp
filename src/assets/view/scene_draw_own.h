// S115 V2WRITER (docs\research\s115\VIEWRDR.md section 5, decision B): the content half of the viewer's own backend. The viewer's scene is written
// as a scene record (scene_writer.h) and drawn by the GAME's own entry, rdr_scene::LiveSceneDraw::DrawLive (live_scene_draw.h), with the models
// the viewer holds as its asset source (viewer_assets.h). A backend (lane V1's renderer_own.cpp; the hidden "rdr_record" backend of
// renderer_record.cpp until V1 calls in here) owns the window, the present and the overlay and calls:
//   Init            -> OwnScene scene(renderer)            (after rdr::Renderer::Create)
//   OnModelAdded    -> its GpuModelData keeps scene.Hold(m) (released with the model: view::Renderer::Clear / RemoveModel)
//   DrawFrame       -> scene.DrawContent(*this, cam, fb, w, h, out, why) into the frame it began, then copies / shows `out`
//   ShotPixels      -> scene.ShotPixels(*this, cam, w, h, px, err)
//   BeforeModelsDrop / the destructor: rdr::Renderer::WaitIdle first; the models (their holds) go before the OwnScene.
// What this draws: the models family (arena, ring, props, wrestlers + attires + pose), their light rows and the post row (S115 V3LIGHTPOST: writer_lights.cpp, writer_post.cpp),
// then the frame's last steps (final_own.h: the final 2D rows, the display curve). The clear is the record's own kSlClearColor row (writer_post.cpp), taken as the game build takes a Live
// record's: with the game's clear switch on (rdr_scene::game_clear, set by OwnScene's constructor; clear_pick.h). Maps, screens and picking are lanes V4-V6.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "camera.h"
#include "renderer.h"
#include "viewer_assets.h"
#include "final_own.h"   // S115 V3LIGHTPOST
#include "../../renderer/frame_builder.h"
#include "../../renderer/renderer.h"
#include "../../renderer_scene/record_io.h"

namespace rdr_scene { class LiveSceneDraw; }

namespace view {

class OwnScene {
 public:
  explicit OwnScene(rdr::Renderer& renderer);
  ~OwnScene();   // the caller waits for the GPU first (rdr::Renderer::WaitIdle) and drops its models (their holds) before
  // The model the viewer just added (view::Renderer::OnModelAdded), held for the drawer under its label's asset key until the returned hold goes.
  // A label the writer does not record (scene_writer.h AssetOfLabel) holds nothing.
  HeldRef Hold(const assets::Model& m);
  // WINDOW: the viewer's scene seen by `cam`, written and recorded into `fb` (already begun) at w x h. `out` = the image the scene ends in (the scene
  // colour: no post yet); false = nothing recorded this frame (`why`: an asset still loading, a draw fault): the caller shows its clear.
  // Never waits: a model not yet in the drawer is loaded on its loader thread and a later frame shows it. Render thread.
  bool DrawContent(const Renderer& viewer, const Camera& cam, rdr::FrameBuilder& fb, uint32_t w, uint32_t h, rdr::ImageId& out, std::string& why);
  // SHOT (hidden shots, render jobs, the importer): the same frame, offscreen, waited for: every asset the record names is loaded first (up to 120 s),
  // the drawer's first frame draws once more so the stage screen's grab holds this scene (FrontEnd::RenderToPixels' seed rule), read back as
  // B8G8R8A8 with alpha 255 (view::Renderer::ShotPixels' format). Host thread, outside any live frame.
  bool ShotPixels(const Renderer& viewer, const Camera& cam, int w, int h, std::vector<uint8_t>& bgra, std::string& err);
  const rdr_scene::SceneTables& LastRecord() const { return rec_; }   // the record of the last DrawContent / ShotPixels
  std::string Census() const;   // the drawer's census line ("" before the first draw)

 private:
  void Ensure();
  rdr::Renderer& r_;
  HeldModels held_;
  std::unique_ptr<rdr_scene::LiveSceneDraw> draw_;
  std::unique_ptr<FinalSteps> final_;   // S115 V3LIGHTPOST: the final 2D rows + the display curve
  rdr_scene::SceneTables rec_;
  uint64_t frame_ = 0, epoch_seen_ = 0;
  bool tables_tried_ = false, seeded_ = false;
};

}  // namespace view
