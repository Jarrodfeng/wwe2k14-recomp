// S115 V2WRITER: see scene_draw_own.h.
#include "scene_draw_own.h"

#include <chrono>
#include <cstdio>
#include <thread>

#include "loader_seam.h"   // ViewerGameFiles (the viewer's own --game files)
#include "scene_writer.h"
#include "stb_image.h"   // (declarations only: pac.h's zlib, reached through effect_table_build.h; the implementation is the seam's)
#include "../../launcher/disc_image.h"   // launcher::GameFiles::root
#include "../../renderer/problem.h"      // rdr::Log
#include "../../renderer_scene/effect_table_build.h"   // read_rule::PublishFromViewerFiles (the wrestlers' effect table rows)
#include "../../renderer_scene/live_scene_draw.h"
#include "../../renderer_scene/props_map_switch.h"   // rdr_scene::game_clear (the record's clear row)

namespace view {

OwnScene::OwnScene(rdr::Renderer& renderer) : r_(renderer), final_(std::make_unique<FinalSteps>(renderer)) {
  final_->InstallCurve();   // S115 V3LIGHTPOST: the present's display curve, the game build's last step (a shot applies the same table: ShotPixels)
  // S115 V3LIGHTPOST review: the viewer's record is Live (S115 V2ROWS) and carries its own clear row (writer_post.cpp: the viewer's SetClearColour, the importer's black / white
  // portrait passes). The game build takes a Live record's row with its clear switch on (start_settings.cpp ApplyStartSettings); this drawer is the game build's drawer, so the same.
  // The header default (off: the offline rigs keep the slate) left both portrait passes on the slate: the alpha from their difference was 1 everywhere.
  rdr_scene::game_clear::g_on.store(true, std::memory_order_relaxed);
}

OwnScene::~OwnScene() {
  draw_.reset();   // (the drawer's loader stops, its front-end goes before the renderer; the caller waited for the GPU)
}

HeldRef OwnScene::Hold(const assets::Model& m) {
  const ModelAsset a = AssetOfLabel(m.label);
  if (!a.ok) return HeldRef();   // not recordable: the writer skips it too (scene_writer.h)
  return HeldRef(&held_, held_.Hold(AssetKey(a.pac, a.entry, a.variant), m));
}

// The drawer, made on first use and remade when a model the viewer held before is held again under the same name (a reload: the drawer's model
// cache would keep the old one). Its loader asks the held models (ViewerAssets), never the files.
void OwnScene::Ensure() {
  if (draw_ && held_.Epoch() != epoch_seen_) {
    r_.WaitIdle();
    draw_.reset();
  }
  if (!tables_tried_) {   // the game's effect tables from the viewer's own game files, once, before the first draw: a wrestler is drawn only with its table row (renderer_rdr.cpp's rule)
    tables_tried_ = true;
    rdr_scene::read_rule::PublishFromViewerFiles(ViewerGameFiles(), [](const std::string& s) { rdr::Log("%s", s.c_str()); });
  }
  if (draw_) return;
  epoch_seen_ = held_.Epoch();
  HeldModels* held = &held_;
  draw_ = std::make_unique<rdr_scene::LiveSceneDraw>(r_, [held]() -> std::unique_ptr<rdr_scene::rf::AssetSource> { return std::make_unique<ViewerAssets>(*held); });
  // The drawer's loader starts once it has a game folder (LiveSceneDraw::SetGameRoot); the maps hook reads the rope proxy's arena pac from it.
  std::string root = "(no game files)";
  if (launcher::GameFiles* gf = ViewerGameFiles()) {
    const std::u8string u = gf->root().u8string();
    root.assign(u.begin(), u.end());
  }
  draw_->SetGameRoot(root);
  seeded_ = false;
}

bool OwnScene::DrawContent(const Renderer& viewer, const Camera& cam, rdr::FrameBuilder& fb, uint32_t w, uint32_t h, rdr::ImageId& out, std::string& why) {
  out = rdr::kNoImage;
  Ensure();
  ++frame_;
  draw_->AdoptLoaded();                // (between frames: what the loader finished goes to the front-end)
  draw_->ReleaseRetiredLive(frame_);
  SceneWriter::Fill(SceneOf(viewer, frame_), cam, int(w), int(h), rec_);
  if (!draw_->DrawLive(rec_, fb, w, h, nullptr, out, why)) return false;
  final_->DrawRows(fb, rec_, out, w, h);   // S115 V3LIGHTPOST: the final-frame 2D rows (the retro overlay) after the post, as the game build's host draws its 2D onto F
  return true;
}

bool OwnScene::ShotPixels(const Renderer& viewer, const Camera& cam, int w, int h, std::vector<uint8_t>& bgra, std::string& err) {
  if (w <= 0 || h <= 0 || w > 16384 || h > 16384) { err = "own: bad shot size"; return false; }
  Ensure();
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
  for (int pass = seeded_ ? 1 : 0; pass < 2;) {
    ++frame_;
    draw_->AdoptLoaded();
    draw_->ReleaseRetiredLive(frame_);
    SceneWriter::Fill(SceneOf(viewer, frame_), cam, w, h, rec_);
    rdr::FrameBuilder fb;
    fb.Begin(0);
    rdr::ImageId out = rdr::kNoImage;
    std::string why;
    bool loading = false;
    if (!draw_->DrawLive(rec_, fb, uint32_t(w), uint32_t(h), nullptr, out, why, nullptr, &loading)) {
      if (!loading) { err = "own: " + why; return false; }
      if (std::chrono::steady_clock::now() > deadline) { err = "own: assets still loading after 120 s (" + why + ")"; return false; }
      std::this_thread::sleep_for(std::chrono::milliseconds(10));   // the drawer's loader thread loads; AdoptLoaded hands them over next turn
      continue;
    }
    final_->DrawRows(fb, rec_, out, uint32_t(w), uint32_t(h));   // S115 V3LIGHTPOST: the final-frame 2D rows, after the post
    r_.RenderFrame(fb.Finish());
    if (++pass < 2) { seeded_ = true; continue; }   // the first frame of this drawer only seeds the stage screen's grab (FrontEnd::RenderToPixels' rule)
    r_.WaitIdle();
    std::vector<uint8_t> rgba;
    uint32_t rw = 0, rh = 0;
    rdr::ImageRef ref;
    ref.image = out;
    if (!r_.ReadImage(ref, rgba, rw, rh) || rw != uint32_t(w) || rh != uint32_t(h)) { err = "own: could not read the frame back"; return false; }
    bgra.resize(rgba.size());
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) bgra[i] = rgba[i + 2], bgra[i + 1] = rgba[i + 1], bgra[i + 2] = rgba[i], bgra[i + 3] = 255;
    FinalSteps::Curve(bgra);   // S115 V3LIGHTPOST: the display curve, last (a window's present applies the same table; rsc_draw the same function)
    std::fprintf(stderr, "[own] shot %dx%d: %s\n", w, h, draw_->ReadyCensusLine(false).c_str());
    // S115 V4MAPS: the drawer's census beside it: its live hooks' maps lines ([scene][maps] / [e2] / [e3], live_maps.cpp LiveMapsHook::CensusLine) say which maps
    // this frame made and name every map not made with its reason (a maps hole is counted there, never in [scene][ready]). tools\assets\own_scene_check.py reads it.
    std::fprintf(stderr, "[own] census: %s\n", draw_->Census().c_str());
    return true;
  }
  err = "own: no frame";
  return false;
}

std::string OwnScene::Census() const { return draw_ ? draw_->Census() : std::string(); }

}  // namespace view
