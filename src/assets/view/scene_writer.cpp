// S115 V2WRITER: see scene_writer.h. The header, the camera and the frame's own facts; the families are in writer_<family>.cpp.
#include "scene_writer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../../renderer_game/scene_kind.h"        // scene_kind::kWalkBit, rdr_own::Pass / Decision (node_switch.h)
#include "../../renderer_scene/rows_inputs.h"      // PostParamsRow, kPpRead
#include "../../renderer_scene/rows_owned.h"       // OwnedStamp
#include "../../renderer_scene/stageless_scene.h"  // kSceneNoStageHeld

namespace view {
namespace {

// The frame's own facts, as the record states them for the drawer (LiveSceneDraw::DrawLive / Warm read both). (The post row is writer_post.cpp's: S115 V3LIGHTPOST.)
// The stage. With no arena object a record has no stage, and READY's no-stage term refuses the frame (a scene change) unless the record says
// "no stage held" (header bit 6) and a model walk asked it (the Scene3D stamp's walk bit): the game's own stageless scene (stageless_scene.h).
// The viewer showing a wrestler alone is that case, so it says so; a record with an arena says nothing (the stage rule as the game's).
void WriteFrameFacts(rdr_scene::SceneTables& out) {
  bool arena = false;
  for (const rdr_scene::Object& o : out.objects) arena = arena || out.Str(o.id).rfind("arena:", 0) == 0;
  if (arena || out.objects.empty()) return;
  out.header.flags |= rdr_scene::stageless::kSceneNoStageHeld;
  rdr_scene::OwnedStamp st;
  st.pass = uint8_t(rdr_own::Pass::Scene3D);
  st.decision = uint8_t(rdr_own::Decision::Ours);
  st.pad = scene_kind::kWalkBit;
  st.guest_frame = out.header.guest_frame;
  out.owned_passes.push_back(st);
}

}  // namespace

Scene SceneOf(const Renderer& r, uint64_t frame) {
  Scene s;
  s.models = &r.Models();
  r.Bounds(s.bmin, s.bmax);
  s.frame = frame;
  s.look.entrance = r.EntranceLook();   // S115 V3LIGHTPOST: the look switches that are rows (writer_lights.cpp, writer_post.cpp)
  s.look.set_edits = &r.SetEdits();
  s.look.override_set = r.OverrideSet();
  for (int c = 0; c < 3; ++c) s.look.clear[c] = r.ClearColour()[c];
  return s;
}

std::string AssetKey(const std::string& pac, const std::string& entry, uint32_t variant) { return pac + "|" + entry + "|" + std::to_string(variant); }

uint32_t SceneWriter::Fill(const Scene& s, const Camera& cam, int w, int h, rdr_scene::SceneTables& out) {
  out.Recycle();
  // S115 V2ROWS: the GAME's rows in the game's space (a Live record; SCENE_RECORD.md "One space rule for Live records"): every reader keyed on the game's rows
  // reads the viewer's too, and the drawer takes the record to its own space once (record_frame.cpp BuildFrame), as it does the game's.
  out.header.source = uint8_t(rdr_scene::Source::Live);
  out.header.guest_frame = s.frame;
  // The camera for a w x h picture: the matrix every viewer backend's shot uses (renderer.cpp MakeFrameCB: the scene's diagonal decides the clip planes),
  // kept combined in `view` with `proj` the identity, and declared so (kCamViewIsViewProj): the viewer's space (SCENE_RECORD.md "Space and projection").
  const float ex = s.bmax[0] - s.bmin[0], ey = s.bmax[1] - s.bmin[1], ez = s.bmax[2] - s.bmin[2];
  const float diag = std::sqrt(ex * ex + ey * ey + ez * ez);
  const Mat4 vp = ViewProj(cam, float(w) / float(std::max(h, 1)), std::max(diag, 100.0f));
  const V3 eye = Eye(cam);
  out.has_camera = true;
  // S115 V2ROWS: the game's camera, S on the world side (view' = S * view, the eye's y negated); record_frame.cpp BuildFrame negates the same entries of a Live
  // record's camera, so the drawer gets the viewer's view-projection back bit for bit. TEST ONLY: CameraSpacePlant (scene_writer.h) writes the viewer's camera
  // unconverted (the other space: the planted twin tools\assets\own_scene_check.py's reference must fail).
  const float sy = CameraSpacePlant() ? 1.f : -1.f;
  std::memcpy(out.camera.view.m, vp.m, sizeof vp.m);
  for (int k = 4; k < 8; ++k) out.camera.view.m[k] *= sy;
  out.camera.proj = rdr_scene::IdentityMat4();
  out.camera.flags = rdr_scene::kCamViewIsViewProj;
  out.camera.eye[0] = eye.x, out.camera.eye[1] = sy * eye.y, out.camera.eye[2] = eye.z;
  out.camera.fov_y_deg = cam.fov;
  const uint32_t skipped = s.models ? WriteModels(s, out) : 0u;
  WriteLights(s, out);   // S115 V3LIGHTPOST
  WritePost(s, out);     // S115 V3LIGHTPOST
  if (!out.engine_objects.empty()) out.engine_objects.resize(out.objects.size(), 0u);   // S115 V2ROWS: the engine-object column is parallel to the objects (live_scene.cpp pads it the same way)
  WriteFrameFacts(out);
  return skipped;
}

}  // namespace view
