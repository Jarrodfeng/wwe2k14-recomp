// S115 V3LIGHTPOST (docs\research\s115\V3LIGHTPOST.md; VIEWRDR lane V3): the Arena Viewer frame's last steps after LiveSceneDraw::DrawLive, as the game build makes them after its 3D + post
// (renderer_host\scene_host.cpp DrawRows, then the present):
//   1. the record's final-frame 2D rows (Quad2D pass kQpFinal: the retro VTGE overlay, writer_post.cpp) drawn onto the frame's picture by the game's own 2D drawer (quads2d_draw.h q2d::Append),
//      their pictures (pac\bg\bgEtc.pac PACH 66 entries 0..2 = STGE/VTGN, the grain flipbook; PACH 67 entry 0 = STGE/VTGL, the corner) read once from the player's files;
//   2. the display curve (display_curve.h): a window's present applies it (rdr::Renderer::SetDisplayCurve, rdr_present.frag, as the game build's present does); a shot applies the same table to
//      its read-back (Curve), as the game build's screenshot hands its picture with the curve.
// ONE frame end for every drawer of a viewer record (review, DECISIONS 2026-12-06 "one draw path"): OwnScene (scene_draw_own.cpp: after LiveSceneDraw::DrawLive, its window and its shots) and
// tools\scene\rsc_draw.cpp (after the frame + post row, through FrontEnd::RenderToPixels' before_finish) call DrawRows, then Curve on the read-back; a new last step goes in here, for both.
// Render thread. Never writes a file.
#pragma once
#include <cstdint>
#include <map>
#include <vector>

#include "../../renderer/frame_builder.h"
#include "../../renderer/renderer.h"
#include "../../renderer_scene/quads2d_draw.h"
#include "../../renderer_scene/record_io.h"

namespace view {

class FinalSteps {
 public:
  explicit FinalSteps(rdr::Renderer& renderer);
  ~FinalSteps();   // the caller waited for the GPU (rdr::Renderer::WaitIdle) first
  // The display table into the renderer's present (once; the table never changes).
  void InstallCurve();
  // Draws `rec`'s kQpFinal rows onto `target` (w x h) in `fb` (already begun, no pass open); returns the rows drawn (0 = none in the record, nothing recorded). A row whose picture is not
  // loaded is refused by the drawer (counted in the returned report's total, never drawn as a guess).
  uint32_t DrawRows(rdr::FrameBuilder& fb, const rdr_scene::SceneTables& rec, rdr::ImageId target, uint32_t w, uint32_t h);
  // The display table applied to an 8-bit read-back (a shot; B8G8R8A8 or R8G8B8A8: the table is the same for every colour channel), alpha untouched.
  static void Curve(std::vector<uint8_t>& px);

 private:
  rdr::TextureSlot Picture(const rdr_scene::Quad2D& row);
  void LoadPictures();
  rdr::Renderer& r_;
  rdr_scene::q2d::Programs programs_;
  bool registered_ = false, pictures_tried_ = false;
  std::map<uint32_t, rdr::ImageId> pictures_;   // retro_look.h picture key -> image
  std::vector<rdr_scene::Quad2D> rows_;         // this frame's final rows (reused)
};

}  // namespace view
