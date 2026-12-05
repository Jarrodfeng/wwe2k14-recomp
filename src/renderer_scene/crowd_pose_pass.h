// S112 CROWDSKIN (docs\research\s112\CROWDSKIN_LAND.md; the design: docs\research\s112\CROWDSKIN.md, CROWDCULL.md section 4.1 / 5 lane 4): the crowd's pose on the GPU, through
// the renderer's general compute (rdr::ComputeOp, renderer_parts\compute_buffers.inc).
// The game poses each (LOD group, type) slot mesh ONCE a frame and draws every member of it from that one buffer through the member's own c76-c78 rows (crowd_manager_update's
// four skin loops, docs\systems\crowd.md "Who reads the skinned ring"). This pass keeps that shape: ONE pose per (class, palette) a frame (LiveCrowd's Impl::Pose dedups),
// written into a storage + vertex buffer that the members' and the card bake's instanced draws read as their vertex binding 0 (FrontEnd::DrawInstanced, InstancedDraw::gpu_posed).
// The rule is the game's (S112 CROWDSKIN2: GamePairs below makes each vertex's weights as the four skin loops do; rdr_crowd_pose.comp sums w x (M p) over the terms whose node is
// inside the palette, nothing divided), proved against the game's rule written from the listing by tools\renderer\crowd_pose_unit.cpp (with its planted twins).
// - The stored vertices of every class of the arena live in ONE source buffer (uploaded once, at the class's build; grown by a new buffer when a class does not fit).
// - Per frame (per FrameBuilder epoch: a second Record into the same builder appends): each pose is a job; jobs are packed into as few dispatches as the constants block holds
//   (one uvec4 head, one uvec4 a job, three uvec4 rows a palette node: about seven 22-node poses a dispatch); the posed buffer is grown when the epoch needs more.
// Header only (users: live_crowd.cpp, the unit). Render thread only. No game includes.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

#include "../renderer/api.h"
#include "../renderer/frame_builder.h"
#include "../renderer/renderer.h"
#include "../renderer/shaders/spv/rdr_crowd_pose_comp.h"

namespace rdr_scene::crowd_pose {

constexpr uint32_t kSourceFloats = 16;                         // a stored vertex: position xyz, normal xyz, uv xy, weights x4, node indices x4 (as floats: exact)
constexpr uint32_t kPosedBytes = 32;                           // a posed vertex: front_end.h InstVertex (position, normal, uv)
constexpr uint32_t kGroup = 64;                                // rdr_crowd_pose.comp local_size_x
constexpr uint32_t kWords = rdr::kComputeConstantBytes / 16;   // the uvec4 slots of one dispatch's constants block (512)
constexpr uint32_t kMaxDispatches = 32;                        // of the renderer's 64 compute steps a Render (compute_ops.h kComputeSetsPerSlot); about 220 poses
constexpr uint32_t kNone = 0xFFFFFFFFu;
constexpr uint16_t kNoNode = 0xFFFF;                           // SourceVertex::bones: no term (a slot byte 255, or a pair with no known node); never below a palette's node count

// Planted twins (UNIT ONLY: tools\renderer\crowd_pose_unit.cpp sets it; a player's frame never does):
//   1 = the palette rows packed as columns (m[4 r + k] instead of m[4 k + r]): the pose is wrong;
//   2 = BadRefs counts the references to nodes past count + 1 instead of past count: the census is off;
//   3 = GamePairs keeps our old rule (a 255 pair dropped, the rest renormalised by their sum): the pose is wrong where a dropped pair carried weight.
inline std::atomic<int> g_plant{0};

// One stored vertex as a class keeps it (positions at the game's scale: the caller applies the model-create scale).
struct SourceVertex {
  float pos[3], normal[3], uv[2];
  uint16_t bones[4];
  float weights[4];
};

inline void Pack(const SourceVertex& v, float* o) {
  std::memcpy(o, v.pos, sizeof v.pos), std::memcpy(o + 3, v.normal, sizeof v.normal), std::memcpy(o + 6, v.uv, sizeof v.uv);
  for (int j = 0; j < 4; ++j) o[8 + j] = v.weights[j], o[12 + j] = float(v.bones[j]);
}

// S112 CROWDSKIN2: one vertex's skin pairs by the GAME's rule, the four crowd skin loops crowd_manager_update (sub_8250BAF0) calls by the mesh's pair count (sub_825085F8 one
// pair, sub_82508738 two, sub_82508958 three, sub_82508C08 four; the claims of docs\research\s112\CROWDSKIN_LAND.md): pair j < pairs - 1 weighs its file weight, the last pair
// weighs 1 minus those earlier weights in order (a pair whose slot byte is 255 counts as 0.0 there: [0x8218B8CC]), a lone pair weighs 1; a slot byte of 255 drops its term;
// nothing is divided by a weight sum, so a dropped pair that carried weight shrinks the vertex toward the origin as the game's does. node[j] = the skeleton node of pair j's
// slot (kNoNode = none known: the term is dropped; the one-pair loop reads no 255 test, so a lone 255 pair, which the game would pose by palette entry 255, is dropped here [L]).
// Writes out.bones / out.weights only (kNoNode / 0 for a dropped term).
inline void GamePairs(uint32_t pairs, const uint8_t slot[4], const float file_w[4], const uint16_t node[4], SourceVertex& out) {
  pairs = std::clamp<uint32_t>(pairs, 1u, 4u);
  for (int j = 0; j < 4; ++j) out.bones[j] = kNoNode, out.weights[j] = 0.f;
  if (g_plant.load(std::memory_order_relaxed) == 3) {   // planted twin 3: our old rule
    float sum = 0.f;
    for (uint32_t j = 0; j < pairs; ++j) {
      const float w = pairs == 1 ? 1.f : file_w[j];
      if (slot[j] == 255 || node[j] == kNoNode || !(w > 0.f)) continue;
      out.bones[j] = node[j], out.weights[j] = w, sum += w;
    }
    if (sum > 0.f)
      for (float& w : out.weights) w /= sum;
    return;
  }
  float rest = 1.f;
  for (uint32_t j = 0; j < pairs; ++j) {
    const bool drop = slot[j] == 255;
    const float w = pairs == 1 ? 1.f : j + 1 < pairs ? file_w[j] : rest;
    if (j + 1 < pairs && !drop) rest -= file_w[j];
    if (drop || node[j] == kNoNode) continue;
    out.bones[j] = node[j], out.weights[j] = w;
  }
}

// The class's census of the node references that move a vertex (a term with a node and a weight other than 0), made once at its build: refs_from[k] = such (vertex, pair)
// references with node >= k, k = 0 .. 1 + the highest such node. A pose with a `count`-node palette meets BadRefs(count) references past its palette (the pass adds nothing for them).
inline void RefsFrom(const std::vector<SourceVertex>& v, std::vector<uint32_t>& refs_from) {
  uint32_t top = 0;
  for (const SourceVertex& s : v)
    for (int j = 0; j < 4; ++j)
      if (s.bones[j] != kNoNode && s.weights[j] != 0.f) top = std::max(top, uint32_t(s.bones[j]) + 1u);
  refs_from.assign(size_t(top) + 1, 0u);
  for (const SourceVertex& s : v)
    for (int j = 0; j < 4; ++j)
      if (s.bones[j] != kNoNode && s.weights[j] != 0.f) ++refs_from[s.bones[j]];
  for (size_t k = top; k-- > 0;) refs_from[k] += refs_from[k + 1];
}
inline uint32_t BadRefs(const std::vector<uint32_t>& refs_from, uint32_t count) {
  if (g_plant.load(std::memory_order_relaxed) == 2) ++count;
  return count < refs_from.size() ? refs_from[count] : 0u;
}

class Pass {
 public:
  explicit Pass(rdr::Renderer& r) : r_(r) {}
  ~Pass() {
    Release();
    if (posed_ != rdr::kNoBuffer) r_.DestroyBuffer(posed_);
  }
  Pass(const Pass&) = delete;
  Pass& operator=(const Pass&) = delete;

  // The program, made at the first ask. False = the renderer has no compute program for it (CreateComputeProgram logged why): the caller refuses the crowd's bodies (a counted
  // hard failure: rf_crowd.cpp ApplyCrowd then attaches no crowd, so the stream-free build draws the frame with empty stands and the stream build keeps the game's frame);
  // nothing is posed on the CPU.
  bool Ready() {
    if (!tried_) tried_ = true, program_ = r_.CreateComputeProgram(kSpv_rdr_crowd_pose_comp, sizeof(kSpv_rdr_crowd_pose_comp));
    return program_ != rdr::kNoComputeProgram;
  }

  // A class's stored vertices (every kept mesh, the model's order) join the source buffer, uploaded once. Returns the class's first vertex there; kNone when no buffer could be made.
  uint32_t AddSource(const std::vector<SourceVertex>& v) {
    if (v.empty() || !Ready()) return kNone;
    const size_t first = src_cpu_.size() / kSourceFloats;
    src_cpu_.resize(src_cpu_.size() + v.size() * kSourceFloats);
    for (size_t i = 0; i < v.size(); ++i) Pack(v[i], &src_cpu_[(first + i) * kSourceFloats]);
    const size_t need = src_cpu_.size() / kSourceFloats;
    if (need > src_cap_ || src_ == rdr::kNoBuffer) {   // a new buffer holding every class so far (the old one is destroyed after the frames that may still read it: DestroyBuffer's delay)
      const size_t cap = std::max(need, src_cap_ * 2);
      const rdr::BufferId nb = r_.CreateBuffer(cap * kSourceFloats * sizeof(float), nullptr, rdr::kBufUsageStorage);
      if (nb == rdr::kNoBuffer) {
        src_cpu_.resize(first * kSourceFloats);
        return kNone;
      }
      r_.UpdateBuffer(nb, 0, src_cpu_.data(), src_cpu_.size() * sizeof(float));
      if (src_ != rdr::kNoBuffer) r_.DestroyBuffer(src_);
      src_ = nb, src_cap_ = cap;
    } else {
      r_.UpdateBuffer(src_, first * kSourceFloats * sizeof(float), &src_cpu_[first * kSourceFloats], v.size() * kSourceFloats * sizeof(float));
    }
    return uint32_t(first);
  }
  // The arena's classes are gone (the caller waited for the GPU): the source buffer goes; the posed buffer is kept for the next arena.
  void Release() {
    if (src_ != rdr::kNoBuffer) r_.DestroyBuffer(src_);
    src_ = rdr::kNoBuffer, src_cap_ = 0;
    src_cpu_.clear(), src_cpu_.shrink_to_fit();
    jobs_.clear(), rows_.clear();
  }

  // A frame's poses start (`epoch` = FrameBuilder::Epoch(): a second Record into the same builder keeps the earlier Record's posed vertices and appends after them).
  void BeginFrame(uint64_t epoch) {
    jobs_.clear(), rows_.clear(), recorded_ = false;
    if (epoch != epoch_) epoch_ = epoch, posed_used_ = 0, dispatches_ = 0;
  }
  // One pose: `vertices` stored vertices from `src_first`, posed by `nodes` row-vector matrices of 16 floats (palette null or nodes 0 = the stored pose). Returns the job (First / Done
  // name its vertices), kNone when refused: after Record, no source, or a palette larger than one dispatch's block.
  uint32_t Add(uint32_t src_first, uint32_t vertices, const float* palette, uint32_t nodes) {
    if (recorded_ || src_first == kNone || vertices == 0) return kNone;
    if (!palette) nodes = 0;
    if (2 + 3 * nodes > kWords) return kNone;
    const bool cols = g_plant.load(std::memory_order_relaxed) == 1;
    Job j{src_first, vertices, posed_used_, nodes, uint32_t(rows_.size()), false, palette != nullptr};   // (a palette with no node reached: every term dropped, the vertices at 0 as the game's sum)
    for (uint32_t n = 0; n < nodes; ++n) {
      const float* m = palette + size_t(n) * 16;
      for (int r = 0; r < 3; ++r)
        for (int k = 0; k < 4; ++k) rows_.push_back(cols ? m[4 * r + k] : m[4 * k + r]);   // row r = {m[r], m[4 + r], m[8 + r], m[12 + r]} (live_crowd.cpp WorldRows' form)
    }
    jobs_.push_back(j);
    posed_used_ += vertices;
    return uint32_t(jobs_.size() - 1);
  }
  // The frame's dispatches: after the last Add, before the first draw that reads Posed(). Returns the dispatches recorded; a job left over (the dispatch cap, no program, no
  // buffer) is not Done and its draws are skipped by the caller.
  uint32_t Record(rdr::FrameBuilder& fb) {
    recorded_ = true;
    if (jobs_.empty() || !Ready() || src_ == rdr::kNoBuffer) return 0;
    if (posed_used_ > posed_cap_ || posed_ == rdr::kNoBuffer) {
      const uint32_t cap = std::max(posed_used_, std::max<uint32_t>(posed_cap_ * 2, 16384u));
      const rdr::BufferId nb = r_.CreateBuffer(size_t(cap) * kPosedBytes, nullptr, rdr::kBufUsageStorage);
      if (nb == rdr::kNoBuffer) return 0;
      if (posed_ != rdr::kNoBuffer) r_.DestroyBuffer(posed_);
      posed_ = nb, posed_cap_ = cap;
    }
    uint32_t made = 0;
    size_t at = 0;
    while (at < jobs_.size() && dispatches_ < kMaxDispatches) {
      size_t end = at;
      uint32_t used = 1, most = 0;
      while (end < jobs_.size() && used + 1 + 3 * jobs_[end].nodes <= kWords) used += 1 + 3 * jobs_[end].nodes, most = std::max(most, jobs_[end].vertices), ++end;
      const uint32_t nj = uint32_t(end - at);
      words_.assign(size_t(used) * 4, 0u);
      words_[0] = nj;
      uint32_t row = 1 + nj;
      for (uint32_t k = 0; k < nj; ++k) {
        const Job& j = jobs_[at + k];
        uint32_t* q = &words_[size_t(1 + k) * 4];
        q[0] = j.src, q[1] = j.vertices, q[2] = j.dst, q[3] = row | (j.nodes << 16) | (j.posed ? 0x80000000u : 0u);   // (row < 512, nodes <= 170: the fields never meet)
        if (j.nodes) std::memcpy(&words_[size_t(row) * 4], &rows_[j.rows], size_t(j.nodes) * 12 * sizeof(float));
        row += 3 * j.nodes;
      }
      rdr::ComputeOp op{};
      op.program = program_;
      op.buffer_count = 2;
      op.buffers[0] = {src_, 0, 0, 0};
      op.buffers[1] = {posed_, 0, 0, 1};
      op.constants = fb.PushConstants(words_.data(), uint32_t(words_.size() * sizeof(uint32_t)));
      op.groups[0] = (most + kGroup - 1) / kGroup, op.groups[1] = nj, op.groups[2] = 1;
      fb.Compute(op);
      for (size_t k = at; k < end; ++k) jobs_[k].done = true;
      ++dispatches_, ++made;
      at = end;
    }
    return made;
  }

  rdr::BufferId Posed() const { return posed_; }                  // the posed vertices (32 bytes each), valid for draws recorded after Record in this epoch
  uint32_t First(uint32_t job) const { return job < jobs_.size() ? jobs_[job].dst : 0u; }   // the job's first posed vertex
  bool Done(uint32_t job) const { return job < jobs_.size() && jobs_[job].done; }
  rdr::BufferId Source() const { return src_; }

 private:
  struct Job {
    uint32_t src, vertices, dst, nodes, rows;
    bool done, posed;   // posed: a palette was given (false = the stored pose)
  };
  rdr::Renderer& r_;
  bool tried_ = false;
  uint16_t program_ = rdr::kNoComputeProgram;
  rdr::BufferId src_ = rdr::kNoBuffer;
  size_t src_cap_ = 0;            // vertices
  std::vector<float> src_cpu_;    // every class's packed vertices (a grown buffer is made from it)
  rdr::BufferId posed_ = rdr::kNoBuffer;
  uint32_t posed_cap_ = 0, posed_used_ = 0;   // vertices
  uint64_t epoch_ = 0;
  uint32_t dispatches_ = 0;
  bool recorded_ = false;
  std::vector<Job> jobs_;
  std::vector<float> rows_;
  std::vector<uint32_t> words_;
};

}  // namespace rdr_scene::crowd_pose
