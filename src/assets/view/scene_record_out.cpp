// Session 101, lane 14: the viewer's `record PATH` command (see scene_record_out.h). S115 V2WRITER: the record is what SceneWriter::Fill writes
// (scene_writer.h: the one writer of the viewer's scene; the own backend draws the same tables through LiveSceneDraw::DrawLive), saved as a .rsc.
#include "scene_record_out.h"

#include <algorithm>

#include "../../renderer_scene/record_io.h"
#include "json_lite.h"
#include "scene_writer.h"

namespace view {
namespace {

std::string Err(const std::string& m) { return "{\"ok\":false,\"error\":\"" + jl::Esc(m) + "\"}"; }

}  // namespace

std::string RecordScene(const Renderer& r, const Camera& cam, int w, int h, const std::string& path, long long frame) {
  if (path.empty()) return Err("missing path");
  if (!r.HasModel()) return Err("nothing loaded (load an arena first)");
  rdr_scene::SceneTables t;
  const uint32_t skipped = SceneWriter::Fill(SceneOf(r, uint64_t(std::max(0ll, frame))), cam, w, h, t);
  if (t.objects.empty()) return Err("no model of the scene can be recorded (labels not recognised)");

  std::string error;
  if (!rdr_scene::WriteRecord(path, t, error)) return Err(error);
  return "{\"ok\":true,\"path\":\"" + jl::Esc(path) + "\",\"objects\":" + std::to_string(t.objects.size()) + ",\"assets\":" + std::to_string(t.assets.size()) +
         ",\"bones\":" + std::to_string(t.bones.size()) + ",\"skipped\":" + std::to_string(skipped) + "}";
}

}  // namespace view
