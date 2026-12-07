// S115 V6PICK: see pick_own.h.
#include "pick_own.h"

#include <cmath>
#include <cstring>

namespace view {

// ---- PickModel ----------------------------------------------------------------------------------------------------------

PickModel::~PickModel() {
  if (!r_) return;
  for (rdr::BufferId b : {vb_, ib_, posed_, ident_})
    if (b != rdr::kNoBuffer) r_->DestroyBuffer(b);
  for (rdr::BufferId b : inst_)
    if (b != rdr::kNoBuffer) r_->DestroyBuffer(b);
}

int PickModel::AddMesh(const assets::Mesh& m) {
  Part p;
  p.first_vertex = uint32_t(verts_.size()), p.vertex_count = uint32_t(m.vertices.size());
  p.first_index = uint32_t(indices_.size()), p.index_count = uint32_t(m.indices.size());
  p.skinned = m.skinned;
  p.skin_first = uint32_t(skin_verts_.size());
  for (const assets::Vertex& v : m.vertices) {
    rdr_scene::PickVertex pv;
    std::memcpy(pv.pos, v.pos, sizeof pv.pos);
    pv.uv[0] = v.uv0[0], pv.uv[1] = v.uv0[1];
    pv.alpha = float((v.color >> 24) & 0xFF) / 255.f;   // (Vertex::color is RGBA8 as stored: alpha in the top byte, the byte the old ID pass's i.c.a read)
    verts_.push_back(pv);
    if (m.skinned) {
      skin_verts_.push_back(pv);
      SkinSource s;
      std::memcpy(s.pos, v.pos, sizeof s.pos);
      std::memcpy(s.bones, v.bones, sizeof s.bones);
      std::memcpy(s.weights, v.weights, sizeof s.weights);
      skin_src_.push_back(s);
    }
  }
  indices_.insert(indices_.end(), m.indices.begin(), m.indices.end());   // (mesh-local: each draw's vertex range starts at its mesh)
  parts_.push_back(p);
  return int(parts_.size() - 1);
}

void PickModel::AddPlacement(const std::vector<assets::Matrix>& t) {
  std::vector<float> m;
  m.reserve(t.size() * 16);
  for (const assets::Matrix& x : t) m.insert(m.end(), x.begin(), x.end());
  placement_counts_.push_back(uint32_t(t.size()));
  placements_.push_back(std::move(m));
}

void PickModel::Upload() {
  if (!r_ || uploaded_) return;
  uploaded_ = true;
  if (!verts_.empty()) vb_ = r_->CreateBuffer(verts_.size() * sizeof(rdr_scene::PickVertex), verts_.data());
  if (!indices_.empty()) ib_ = r_->CreateBuffer(indices_.size() * sizeof(uint32_t), indices_.data());
  if (!skin_verts_.empty()) posed_ = r_->CreateBuffer(skin_verts_.size() * sizeof(rdr_scene::PickVertex), skin_verts_.data());
  const assets::Matrix id = assets::Identity();
  ident_ = r_->CreateBuffer(sizeof(float) * 16, id.data());
  for (const std::vector<float>& m : placements_) inst_.push_back(m.empty() ? rdr::kNoBuffer : r_->CreateBuffer(m.size() * sizeof(float), m.data()));
  std::vector<rdr_scene::PickVertex>().swap(verts_);   // (the GPU copy is the one drawn; the skinned meshes keep skin_verts_ / skin_src_ for posing)
  std::vector<uint32_t>().swap(indices_);
  std::vector<std::vector<float>>().swap(placements_);
}

void PickModel::SetPalette(const std::vector<assets::Matrix>& full) {
  palette_ = full;
  ++pose_gen_;
}

// The skinned meshes posed by the palette on the CPU, written over the posed buffer (staged; the next frame's uploads write it, ordered after the frames that read it).
// Row vectors: p' = sum_k w_k * (p * Palette[bone_k]), as the old ID pass's IdTransform (viewer_hlsl.h kPick); a bone past the palette is the identity.
void PickModel::EnsurePosed() {
  if (posed_ == rdr::kNoBuffer || palette_.empty() || posed_gen_ == pose_gen_) return;
  posed_gen_ = pose_gen_;
  std::vector<rdr_scene::PickVertex> out(skin_verts_);
  for (size_t i = 0; i < skin_src_.size(); ++i) {
    const SkinSource& s = skin_src_[i];
    float p[3] = {0.f, 0.f, 0.f};
    float wsum = 0.f;
    for (int k = 0; k < 4; ++k) {
      const float w = s.weights[k];
      if (w == 0.f) continue;
      wsum += w;
      if (size_t(s.bones[k]) >= palette_.size()) {
        for (int j = 0; j < 3; ++j) p[j] += w * s.pos[j];
        continue;
      }
      const float* m = palette_[s.bones[k]].data();
      for (int j = 0; j < 3; ++j) p[j] += w * (s.pos[0] * m[j] + s.pos[1] * m[4 + j] + s.pos[2] * m[8 + j] + m[12 + j]);
    }
    if (wsum != 0.f) std::memcpy(out[i].pos, p, sizeof p);
  }
  r_->UpdateBuffer(posed_, 0, out.data(), out.size() * sizeof(rdr_scene::PickVertex), rdr::kBufPosed);
}

bool PickModel::Mesh(int slot, rdr::BufferRange& vertex, rdr::BufferRange& index, uint32_t& index_count) {
  if (slot < 0 || size_t(slot) >= parts_.size() || vb_ == rdr::kNoBuffer || ib_ == rdr::kNoBuffer) return false;
  const Part& p = parts_[size_t(slot)];
  if (!p.index_count) return false;
  if (p.skinned && !palette_.empty() && posed_ != rdr::kNoBuffer) {
    EnsurePosed();
    vertex = {posed_, uint32_t(p.skin_first * sizeof(rdr_scene::PickVertex))};
  } else {
    vertex = {vb_, uint32_t(p.first_vertex * sizeof(rdr_scene::PickVertex))};
  }
  index = {ib_, uint32_t(p.first_index * sizeof(uint32_t))};
  index_count = p.index_count;
  return true;
}

bool PickModel::Instances(int placement, rdr::BufferRange& range, uint32_t& count) const {
  if (placement < 0) {
    if (ident_ == rdr::kNoBuffer) return false;
    range = {ident_, 0}, count = 1;
    return true;
  }
  if (size_t(placement) >= inst_.size() || inst_[size_t(placement)] == rdr::kNoBuffer) return false;
  range = {inst_[size_t(placement)], 0}, count = placement_counts_[size_t(placement)];
  return count != 0;
}

// ---- OwnPick ------------------------------------------------------------------------------------------------------------

OwnPick::OwnPick(rdr::Renderer& r) : pass_(std::make_unique<rdr_scene::PickPass>(r)) {}

OwnPick::~OwnPick() = default;

rdr_scene::OutlineLook OwnPick::LookOf(const CompCB& cc) {
  rdr_scene::OutlineLook l;
  std::memcpy(l.sel, cc.sel, sizeof l.sel);
  std::memcpy(l.hov, cc.hov, sizeof l.hov);
  l.glow_px = cc.misc[0], l.outline_px = cc.misc[1];
  return l;
}

void OwnPick::Build(const std::vector<GpuModel>& models, const Source& src) {
  std::vector<rdr_scene::PickDraw>& out = pass_->Draws();
  out.clear();
  for (size_t mi = 0; mi < models.size(); ++mi) {
    const GpuModel& gm = models[mi];
    PickModel* pm = src.model ? src.model(gm) : nullptr;
    if (!pm) continue;
    // the model's place: turned about Y (x' = x cos + z sin, z' = -x sin + z cos), then moved by its offset (row vectors; renderer_own.cpp ShotPixels' object matrix)
    float world[16] = {gm.rot_cos, 0.f, -gm.rot_sin, 0.f, 0.f, 1.f, 0.f, 0.f, gm.rot_sin, 0.f, gm.rot_cos, 0.f, gm.offset[0], gm.offset[1], gm.offset[2], 1.f};
    for (size_t k = 0; k < gm.meshes.size(); ++k) {
      if (src.skip && src.skip(gm, k)) continue;
      const GpuMesh& me = gm.meshes[k];
      rdr_scene::PickDraw d;
      if (!pm->Mesh(me.buf, d.vertex, d.index, d.index_count) || !pm->Instances(me.placement, d.instance, d.instances)) continue;
      std::memcpy(d.world, world, sizeof world);
      d.id = (uint32_t(mi) << 20 | uint32_t(k)) + 1;   // Renderer::MakePickCB's word (DecodeId reads it back)
      if (me.material >= 0 && size_t(me.material) < gm.materials.size()) {
        const GpuMaterial& mt = gm.materials[size_t(me.material)];
        d.clip = mt.alpha_blend || mt.alpha_test;   // the old IdClip: alpha-tested (flags.z) or blended (pickMode.x) materials clip at 0.5
        if (d.clip && mt.diffuse >= 0 && src.texture) d.alpha_map = src.texture(gm, mt.diffuse);
      }
      out.push_back(d);
    }
  }
}

}  // namespace view
