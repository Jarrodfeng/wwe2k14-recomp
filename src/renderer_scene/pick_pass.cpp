// S115 V6PICK: see pick_pass.h.
#include "pick_pass.h"

#include <cstddef>
#include <cstring>

#include "../renderer/problem.h"   // rdr::Log
#include "../renderer/shaders/spv/rdr_fullscreen_vert.h"
#include "../renderer/shaders/spv/rdr_outline_frag.h"
#include "../renderer/shaders/spv/rdr_pick_frag.h"
#include "../renderer/shaders/spv/rdr_pick_vert.h"

namespace rdr_scene {

namespace {

constexpr uint16_t kRGB32F = 106, kRG32F = 103, kR32F = 100, kRGBA32F = 109;   // VkFormat
constexpr uint8_t kCompareLessOrEqual = 3;                                     // VkCompareOp (our forward 0..1 depth, cleared to 1)
constexpr uint8_t kBlendZero = 0, kBlendOne = 1, kBlendOneMinusSrcAlpha = 7;   // VkBlendFactor

rdr::DynamicState FullDynamic(uint32_t w, uint32_t h, float flip_y) {
  rdr::DynamicState d{};
  d.viewport[2] = float(w), d.viewport[3] = float(h), d.viewport[5] = 1.f;
  d.scissor.width = w, d.scissor.height = h;
  d.system[0] = 1.f, d.system[1] = flip_y, d.system[2] = 1.f;   // flip_y -1: the viewer's clip y up onto Vulkan's rows (row 0 = the picture's top), as every scene draw
  d.system[9] = 7.f;                                            // (the alpha-test slot: always)
  return d;
}

}  // namespace

PickPass::PickPass(rdr::Renderer& renderer) : r_(renderer) {}

PickPass::~PickPass() {
  for (rdr::ImageId im : {id_, inst_, depth_, white_, rb_[0], rb_[1], rb_[2]})
    if (im != rdr::kNoImage) r_.DestroyImage(im);
}

bool PickPass::EnsurePrograms() {
  if (made_) return true;
  if (failed_) return false;
  rdr::ProgramDesc id;
  id.name = "pick: the Arena Viewer's ID pass";
  id.vertex_spirv = kSpv_rdr_pick_vert, id.vertex_bytes = sizeof(kSpv_rdr_pick_vert);
  id.fragment_spirv = kSpv_rdr_pick_frag, id.fragment_bytes = sizeof(kSpv_rdr_pick_frag);
  id_program_ = r_.AddProgram(id);
  rdr::VertexLayoutDesc l{};
  l.strides[0] = uint32_t(sizeof(PickVertex));
  l.strides[1] = 64;
  l.per_instance[1] = 1;
  l.attributes[l.attribute_count++] = {0, 0, kRGB32F, uint32_t(offsetof(PickVertex, pos))};
  l.attributes[l.attribute_count++] = {1, 0, kRG32F, uint32_t(offsetof(PickVertex, uv))};
  l.attributes[l.attribute_count++] = {2, 0, kR32F, uint32_t(offsetof(PickVertex, alpha))};
  for (uint8_t k = 0; k < 4; ++k) l.attributes[l.attribute_count++] = {uint8_t(3 + k), 1, kRGBA32F, uint32_t(16 * k)};
  id_layout_ = r_.AddVertexLayout(l);
  rdr::ProgramDesc ol;
  ol.name = "pick: the selection outline and hover glow after the post";
  ol.vertex_spirv = kSpv_rdr_fullscreen_vert, ol.vertex_bytes = sizeof(kSpv_rdr_fullscreen_vert);
  ol.fragment_spirv = kSpv_rdr_outline_frag, ol.fragment_bytes = sizeof(kSpv_rdr_outline_frag);
  outline_program_ = r_.AddProgram(ol);
  empty_layout_ = r_.AddVertexLayout(rdr::VertexLayoutDesc{});
  rdr::ImageDesc wd;
  wd.width = wd.height = 1;
  wd.format = rdr::Format::RGBA8;
  wd.usage = rdr::kUsageSampled;
  white_ = r_.CreateImage(wd);
  const uint8_t white[4] = {255, 255, 255, 255};
  if (white_ != rdr::kNoImage) r_.UpdateImage(white_, 0, 0, white, sizeof white);
  rdr::ImageDesc rd;   // the hover read-back: (0, 0) = the mesh word's bytes, (1, 0) = the instance word's
  rd.width = 2, rd.height = 1;
  rd.format = rdr::Format::RGBA8;
  rd.usage = uint8_t(rdr::kUsageSampled | rdr::kUsageTarget);
  for (rdr::ImageId& im : rb_) im = r_.CreateImage(rd);
  if (white_ == rdr::kNoImage || rb_[0] == rdr::kNoImage || rb_[1] == rdr::kNoImage || rb_[2] == rdr::kNoImage) {
    failed_ = true;
    rdr::Log("[pick] the pick pass's images could not be made: picking and the outline are off");
    return false;
  }
  made_ = true;
  PreparePipelines();
  return true;
}

// S112 OWNPIPES: the ID pass's state (RecordIds records with it, PreparePipelines declares it).
rdr::DrawState PickPass::IdState() const {
  rdr::DrawState st{};
  st.program = id_program_, st.vertex_layout = id_layout_;
  st.topology = 3;   // triangle list
  st.cull = 0;       // two-sided, as the old ID pass (a click on a back face still names the part)
  st.front_face = 1;
  st.depth_test = 1, st.depth_write = 1, st.depth_compare = kCompareLessOrEqual;
  st.blend[0].write_mask = st.blend[1].write_mask = 0xF;
  return st;
}

// S112 OWNPIPES: the outline's state (RecordOutline records with it, PreparePipelines declares it).
rdr::DrawState PickPass::OutlineState() const {
  rdr::DrawState st{};
  st.program = outline_program_, st.vertex_layout = empty_layout_;
  st.topology = 3, st.front_face = 1;
  st.blend[0].enable = 1;
  st.blend[0].src_color = kBlendOne, st.blend[0].dst_color = kBlendOneMinusSrcAlpha;   // premultiplied over the picture
  st.blend[0].src_alpha = kBlendZero, st.blend[0].dst_alpha = kBlendOne;
  st.blend[0].write_mask = 0x7;   // rgb: the picture's alpha stays (the old composite's write mask)
  return st;
}

// S112 OWNPIPES: the two pipelines, declared once the programs exist (EnsurePrograms), before the first draw asks for them: the ID pass into id_ + inst_ (both RGBA8,
// EnsureTargets) with depth_ (Format::Depth); the outline onto the finished picture (RGBA8: the viewer's frame image, renderer_own.cpp EnsureFrameImage), no depth.
void PickPass::PreparePipelines() {
  rdr::Renderer::PipelineTargets t;
  t.color[0] = t.color[1] = rdr::Format::RGBA8, t.color_count = 2;
  t.depth = true;
  r_.PreparePipeline(IdState(), t);
  rdr::Renderer::PipelineTargets o;
  o.color[0] = rdr::Format::RGBA8, o.color_count = 1;
  r_.PreparePipeline(OutlineState(), o);
}

bool PickPass::EnsureTargets(uint32_t w, uint32_t h) {
  if (id_ != rdr::kNoImage && tw_ == w && th_ == h) return true;
  for (rdr::ImageId* im : {&id_, &inst_, &depth_})
    if (*im != rdr::kNoImage) r_.DestroyImage(*im), *im = rdr::kNoImage;   // (destroyed after the frames in flight)
  tw_ = th_ = 0;
  if (w == 0 || h == 0 || w > 16384 || h > 16384) return false;
  rdr::ImageDesc d;
  d.width = uint16_t(w), d.height = uint16_t(h);
  d.format = rdr::Format::RGBA8;
  d.usage = uint8_t(rdr::kUsageTarget | rdr::kUsageSampled);
  id_ = r_.CreateImage(d);
  inst_ = r_.CreateImage(d);
  d.format = rdr::Format::Depth;
  d.usage = rdr::kUsageTarget;
  depth_ = r_.CreateImage(d);
  if (id_ == rdr::kNoImage || inst_ == rdr::kNoImage || depth_ == rdr::kNoImage) {
    rdr::Log("[pick] the %ux%u ID targets could not be made", unsigned(w), unsigned(h));
    return false;
  }
  tw_ = w, th_ = h;
  return true;
}

void PickPass::RecordIds(rdr::FrameBuilder& fb, const float* vp, uint32_t w, uint32_t h, const rdr::Rect& scissor) {
  rdr::TargetsOp t;
  t.color[0].image = id_, t.color[1].image = inst_;
  t.color_count = 2;
  t.depth.image = depth_;
  fb.SetTargets(t);
  rdr::ClearOp c;
  c.flags = uint8_t(rdr::kClearColor | rdr::kClearDepth);
  c.full = 1;
  c.depth = 1.f;   // (colour 0: background, both words)
  fb.Clear(c);

  rdr::DynamicState dyn = FullDynamic(w, h, -1.f);
  dyn.scissor = scissor;
  rdr::SamplerDesc sd{};
  sd.mag_filter = sd.min_filter = 1, sd.mip_mode = 1;
  sd.address_u = sd.address_v = sd.address_w = 0;   // repeat (the meshes' own UVs)
  sd.max_anisotropy = 1, sd.max_lod = 1000.f;
  const uint32_t sampler = fb.Sampler(sd);
  const uint32_t state = fb.State(IdState()), dynamic = fb.Dynamic(dyn);
  for (const PickDraw& d : draws_) {
    if (!d.index_count || !d.instances || d.vertex.buffer == rdr::kNoBuffer || d.index.buffer == rdr::kNoBuffer || d.instance.buffer == rdr::kNoBuffer) continue;
    float cols[16];   // the columns of world x view-projection (row vectors): clip.j = dot(cols[j], p)
    for (int i = 0; i < 4; ++i)
      for (int j = 0; j < 4; ++j) {
        float s = 0.f;
        for (int k = 0; k < 4; ++k) s += d.world[i * 4 + k] * vp[k * 4 + j];
        cols[j * 4 + i] = s;
      }
    const uint32_t ids[4] = {d.id, d.clip ? 1u : 0u, 0u, 0u};
    rdr::TextureSet set{};
    set.slots[0].image = d.alpha_map != rdr::kNoImage ? d.alpha_map : white_, set.slots[0].sampler = sampler, set.slots[0].kind = 0;
    rdr::DrawOp op{};
    op.state = state, op.dynamic = dynamic;
    op.textures = fb.Textures(set);
    op.vs_constants = fb.PushConstants(cols, sizeof cols);
    op.fs_constants = fb.PushConstants(ids, sizeof ids);
    op.vertex[0] = d.vertex, op.vertex[1] = d.instance;
    op.index = d.index;
    op.index_32bit = 1;
    op.count = d.index_count;
    op.instances = d.instances;
    fb.Draw(op, rdr::kGrpOther);
  }
}

void PickPass::QueueHover(rdr::FrameBuilder& fb, int x, int y) {
  if (x < 0 || y < 0 || uint32_t(x) >= tw_ || uint32_t(y) >= th_) return;
  int s = -1;
  for (int i = 0; i < kSlots; ++i)
    if (!pending_[i]) { s = i; break; }
  if (s < 0) return;   // all three still in flight: this ask is dropped (the viewer asks again)
  for (int k = 0; k < 2; ++k) {
    rdr::CopyOp cp;
    cp.source.image = k == 0 ? id_ : inst_;
    cp.dest.image = rb_[s];
    cp.source_rect = rdr::Rect{x, y, 1, 1};
    cp.dest_rect = rdr::Rect{k, 0, 1, 1};
    fb.Copy(cp);
  }
  rdr::ImageRef ref;
  ref.image = rb_[s];
  // Bound to the instance word's copy (SF-2 `source`: recorded right after that copy, which follows the mesh word's): a frame the renderer drops before it takes the
  // request (frame_ring_full) leaves it queued, and a later frame that never ran these copies cancels it instead of reading this slot's older bytes.
  if (!r_.QueueReadback(ref, kTagBase | uint64_t(s), inst_)) return;
  pending_[s] = true, dropped_[s] = false, pend_epoch_[s] = epoch_, pend_seq_[s] = ++seq_;
}

void PickPass::RecordOutline(rdr::FrameBuilder& fb, rdr::ImageId color, uint32_t w, uint32_t h) {
  rdr::TargetsOp t;
  t.color[0].image = color;
  t.color_count = 1;
  fb.SetTargets(t);   // (no clear: the finished picture is loaded as it is)
  rdr::SamplerDesc sd{};          // (texelFetch: the filter is never used)
  sd.max_anisotropy = 1, sd.max_lod = 1000.f;
  sd.address_u = sd.address_v = sd.address_w = 2;
  const uint32_t sampler = fb.Sampler(sd);
  rdr::TextureSet set{};
  set.slots[0].image = id_, set.slots[0].sampler = sampler;
  set.slots[1].image = inst_, set.slots[1].sampler = sampler;
  struct {
    uint32_t sel[4], hov[4];
    float selc[4], hovc[4], misc[4];
  } fc{};
  fc.sel[0] = sel_.valid() ? sel_.id : ~0u, fc.sel[1] = sel_.valid() ? sel_.instance : ~0u;
  fc.hov[0] = hov_.valid() ? hov_.id : ~0u, fc.hov[1] = hov_.valid() ? hov_.instance : ~0u;
  std::memcpy(fc.selc, look_.sel, sizeof fc.selc);
  std::memcpy(fc.hovc, look_.hov, sizeof fc.hovc);
  if (!sel_.valid()) fc.selc[3] = 0.f;
  if (!hov_.valid()) fc.hovc[3] = 0.f;
  fc.misc[0] = look_.glow_px, fc.misc[1] = look_.outline_px;
  rdr::DrawOp op{};
  op.state = fb.State(OutlineState());
  op.dynamic = fb.Dynamic(FullDynamic(w, h, 1.f));   // (the triangle is made in the target's own clip space: no flip)
  op.textures = fb.Textures(set);
  op.fs_constants = fb.PushConstants(&fc, sizeof fc);
  op.count = 3;
  op.instances = 1;
  fb.Draw(op, rdr::kGrpOther);
}

void PickPass::Record(Stage stage, const StageCtx& ctx, rdr::FrameBuilder& fb) {
  if (stage != Stage::AfterPost) return;
  const bool outline = sel_.valid() || hov_.valid();
  const bool hover = hover_want_;
  hover_want_ = false;
  if ((!outline && !hover) || !ctx.view_proj || ctx.color == rdr::kNoImage || !ctx.width || !ctx.height) return;
  if (!EnsurePrograms() || !EnsureTargets(ctx.width, ctx.height)) return;
  rdr::Rect sc{0, 0, ctx.width, ctx.height};
  if (!outline) {   // a hover answer only: the one pixel under the cursor is shaded
    if (hover_x_ < 0 || hover_y_ < 0 || uint32_t(hover_x_) >= ctx.width || uint32_t(hover_y_) >= ctx.height) return;
    sc = rdr::Rect{hover_x_, hover_y_, 1, 1};
  }
  RecordIds(fb, ctx.view_proj, ctx.width, ctx.height, sc);
  if (hover) QueueHover(fb, hover_x_, hover_y_);
  if (outline) RecordOutline(fb, ctx.color, ctx.width, ctx.height);
}

bool PickPass::PollHover(PickKey& out) {
  if (!HoverInFlight()) return false;
  std::vector<rdr::Renderer::ReadbackResult> done;
  r_.PollReadbacks(done);
  bool got = false;
  uint64_t best = 0;
  for (const rdr::Renderer::ReadbackResult& res : done) {
    if ((res.tag & ~0xFFull) != kTagBase) continue;   // (no other read-back is queued on the viewer's renderer)
    const int s = int(res.tag & 0xFF);
    if (s >= kSlots) continue;
    pending_[s] = false;
    if (res.cancelled || dropped_[s] || pend_epoch_[s] != epoch_ || res.rgba.size() < 8) continue;
    if (got && pend_seq_[s] < best) continue;
    const uint8_t* b = res.rgba.data();
    out.id = uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
    out.instance = uint32_t(b[4]) | uint32_t(b[5]) << 8 | uint32_t(b[6]) << 16 | uint32_t(b[7]) << 24;
    best = pend_seq_[s], got = true;
  }
  return got;
}

bool PickPass::HoverInFlight() const {
  for (bool p : pending_)
    if (p) return true;
  return false;
}

void PickPass::DropHover() {
  hover_want_ = false;
  for (bool& d : dropped_) d = true;   // (still in flight: their answers are dropped when they come back)
}

bool PickPass::PickNow(const float* view_proj, uint32_t w, uint32_t h, int x, int y, PickKey& out, std::string& err) {
  out = PickKey();
  if (!view_proj || x < 0 || y < 0 || uint32_t(x) >= w || uint32_t(y) >= h) { err = "pick: pixel outside the picture"; return false; }
  if (!EnsurePrograms() || !EnsureTargets(w, h)) { err = "pick: the ID targets could not be made"; return false; }
  rdr::FrameBuilder fb;
  fb.Begin(0);
  RecordIds(fb, view_proj, w, h, rdr::Rect{0, 0, w, h});
  r_.RenderFrame(fb.Finish());
  r_.WaitIdle();
  std::vector<rdr::Renderer::TexelRead> reads(2);
  reads[0].image.image = id_, reads[1].image.image = inst_;
  reads[0].x = reads[1].x = x, reads[0].y = reads[1].y = y;
  if (!r_.ReadTexelsRaw(reads) || !reads[0].ok || !reads[1].ok) { err = "pick: the ID texel could not be read back"; return false; }
  const uint8_t* a = reads[0].raw;
  const uint8_t* b = reads[1].raw;
  out.id = uint32_t(a[0]) | uint32_t(a[1]) << 8 | uint32_t(a[2]) << 16 | uint32_t(a[3]) << 24;
  out.instance = uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
  return true;
}

}  // namespace rdr_scene
