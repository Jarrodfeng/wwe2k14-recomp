// S115 V6PICK (docs\research\s115\V6PICK.md; VIEWRDR.md section 5 lane V6): the viewer's side of click-to-inspect on our renderer ("own" backend, renderer_own.cpp).
// The GPU pass itself is rdr_scene::PickPass (src\renderer_scene\pick_pass.h); this file holds what only the viewer knows:
//   PickModel : per uploaded model, the ID pass's own geometry (positions, UVs, vertex alpha; 32-bit mesh-local indices), its placed copies' matrices, and a CPU pose of the
//               skinned meshes made from the viewer's palette (view::Renderer::SetSkin -> UploadBones) only when a pick or a highlight needs it.
//   OwnPick   : the PickPass, and the frame's draw list built from view::Renderer::Models(): mesh word = (model << 20 | mesh) + 1, instance word = copy + 1, the same words the
//               old backends wrote (Renderer::MakePickCB / DecodeId), so a click selects what it selected before (PickSkip parts are left out; cut-outs clip at alpha 0.5).
// Render thread. Nothing here is drawn until a hover, a highlight or a PickAt asks.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "../asset_model.h"
#include "../../renderer/renderer.h"
#include "../../renderer_scene/pick_pass.h"
#include "pick.h"
#include "renderer.h"

namespace view {

class PickModel {
 public:
  PickModel() = default;
  PickModel(const PickModel&) = delete;
  PickModel& operator=(const PickModel&) = delete;
  ~PickModel();
  void Bind(rdr::Renderer* r) { r_ = r; }
  int AddMesh(const assets::Mesh& m);                          // the mesh's slot (view::Renderer UploadMesh's `buf` = GpuMesh::buf)
  void AddPlacement(const std::vector<assets::Matrix>& t);     // the next placement (UploadPlacement order = GpuMesh::placement)
  void Upload();                                               // after the last mesh (FinishModel): the buffers made, the CPU copies dropped
  void SetPalette(const std::vector<assets::Matrix>& full);    // UploadBones' palette (empty = DropBones: drawn rigid)
  // The ID pass's inputs of mesh `slot` (posed when it is skinned and a palette is set) and of placement `placement` (-1 = one identity copy).
  bool Mesh(int slot, rdr::BufferRange& vertex, rdr::BufferRange& index, uint32_t& index_count);
  bool Instances(int placement, rdr::BufferRange& range, uint32_t& count) const;

 private:
  struct Part { uint32_t first_vertex = 0, vertex_count = 0, first_index = 0, index_count = 0; bool skinned = false; uint32_t skin_first = 0; };
  struct SkinSource { float pos[3]; uint16_t bones[4]; float weights[4]; };
  void EnsurePosed();
  rdr::Renderer* r_ = nullptr;
  std::vector<Part> parts_;
  std::vector<rdr_scene::PickVertex> verts_;   // until Upload
  std::vector<uint32_t> indices_;              // until Upload (mesh-local)
  std::vector<rdr_scene::PickVertex> skin_verts_;   // the skinned meshes' vertices as stored (kept: every pose starts from them)
  std::vector<SkinSource> skin_src_;
  std::vector<std::vector<float>> placements_;     // 16 floats a copy
  std::vector<uint32_t> placement_counts_;
  std::vector<assets::Matrix> palette_;
  uint64_t pose_gen_ = 0, posed_gen_ = 0;
  rdr::BufferId vb_ = rdr::kNoBuffer, ib_ = rdr::kNoBuffer, posed_ = rdr::kNoBuffer, ident_ = rdr::kNoBuffer;
  std::vector<rdr::BufferId> inst_;
  bool uploaded_ = false;
};

class OwnPick {
 public:
  explicit OwnPick(rdr::Renderer& r);
  ~OwnPick();
  // How the backend's model data is reached (renderer_own.cpp RdrModel).
  struct Source {
    std::function<PickModel*(const GpuModel&)> model;
    std::function<rdr::ImageId(const GpuModel&, int texture)> texture;   // the picture of texture slot `texture` (kNoImage = none / not 2D)
    std::function<bool(const GpuModel&, size_t mesh)> skip;              // not a part you click (Renderer::PickSkip, the hidden eyelid layer)
  };
  // The ID pass's draws for every model, as the scene is placed now.
  void Build(const std::vector<GpuModel>& models, const Source& src);
  rdr_scene::PickPass& Pass() { return *pass_; }
  static rdr_scene::PickKey KeyOf(const PickHit& h) {
    rdr_scene::PickKey k;
    if (h.valid()) k.id = (uint32_t(h.model) << 20 | uint32_t(h.mesh)) + 1, k.instance = uint32_t(h.instance) + 1;
    return k;
  }
  static rdr_scene::OutlineLook LookOf(const CompCB& cc);

 private:
  std::unique_ptr<rdr_scene::PickPass> pass_;
};

}  // namespace view
