// S112 CROWDCULL-GPU (docs\research\s112\CROWDCULL_GPU.md; the design: CROWDCULL.md section 4.2, lane 3): the crowd's stands members and far cards placed on the GPU from the
// game's own words (record version 3: rows_crowd_words.h), through the renderer's general compute (rdr::ComputeOp, renderer_parts\compute_buffers.inc).
// The game's classifier (sub_8250E110, src\nf\frustum_cull.h) stays where it is and writes the words; this pass only reads them: rdr_crowd_cull.comp buckets each member by the
// game's draw tests (crowd_words::ForEachDrawn's rule: the block draw sub_82518340, the card loop sub_82512F70), writes each bucket's member rows in the game's member order and
// the DrawIndexedIndirect records the crowd's instanced draws take their instance counts from (FrontEnd::DrawInstanced, InstancedDraw::gpu_rows / gpu_args). The CPU no longer
// walks the members or pushes a row per member per frame.
// - The member set (CrowdSetRow, 48 bytes a member, every member drawn or not) is uploaded when it changes: another set object, set id or size (crowd_words.h EnsureSet makes
//   a new set, with a new id, when the game's record / scale words change).
// - Per Record: the record's word pool (8 bytes a member: the flag and group words, host order) is uploaded; each row's buckets get 4 x count instance slots (the worst case);
//   the records (one per (bucket, mesh of the bucket's model)) are listed, then ONE dispatch (one workgroup per row) writes the rows and the records. A second Record into the
//   same FrameBuilder epoch appends its regions after the first's.
// - The record region is zeroed by an upload before the dispatch: a dispatch the renderer refused leaves draws of 0 instances, never a stale count.
// Proved against the CPU list (crowd_words::ForEachDrawn) by tools\renderer\crowd_cull_unit.cpp on a headless renderer, with its planted twins (g_plant).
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
#include "../renderer/shaders/spv/rdr_crowd_cull_comp.h"
#include "record_io.h"
#include "rows_crowd_words.h"

namespace rdr_scene::crowd_cull {

constexpr uint32_t kBuckets = 4;                               // LOD group 0..2 bodies, the card (kWordsCardLayer)
constexpr uint32_t kRowBytes = 48;                             // an instance row: CrowdSetRow (c76-c78)
constexpr uint32_t kArgBytes = 20;                             // VkDrawIndexedIndirectCommand
constexpr uint32_t kSlots = rdr::kComputeConstantBytes / 16;   // the uvec4 slots of the constants block (512)
constexpr uint32_t kMaxRows = kWordsTypes;                     // a CrowdClassWords row per type at most
constexpr uint32_t kMaxRecords = (kSlots - 1 - 2 * kMaxRows) * 2;   // 942: two records a slot after the header and the rows
constexpr uint32_t kAlign = 256;                               // the storage offset alignment every device meets
constexpr uint32_t kNone = 0xFFFFFFFFu;

// Planted twins (UNIT ONLY: tools\renderer\crowd_cull_unit.cpp sets it; a player's frame never does). Read by the shader from the constants header:
//   1 = a group word above 2 draws its body in bucket 2 (the min(gr, 2) the CROWDCULL-REC review corrected);  2 = the card bucket ignores the gate word;
//   3 = each chunk's members written in reverse order;  4 = each bucket's record draws one member fewer;  5 = the CROWD DENSITY rank keyed on a word that changes every frame
//   (not the member's identity: crowd_density.h MemberRank).
inline std::atomic<int> g_plant{0};

class Pass {
 public:
  explicit Pass(rdr::Renderer& r) : r_(r) {}
  ~Pass() {
    for (rdr::BufferId b : {set_.id, words_.id, rows_.id, args_.id})
      if (b != rdr::kNoBuffer) r_.DestroyBuffer(b);
  }
  Pass(const Pass&) = delete;
  Pass& operator=(const Pass&) = delete;

  // The program, made at the first ask. False = no compute program (CreateComputeProgram logged why): the caller keeps the CPU list.
  bool Ready() {
    if (!tried_) tried_ = true, program_ = r_.CreateComputeProgram(kSpv_rdr_crowd_cull_comp, sizeof(kSpv_rdr_crowd_cull_comp));
    return program_ != rdr::kNoComputeProgram;
  }

  // A Record's pass from the record's words tables (they must pass CrowdWordsProblem). `epoch` = FrameBuilder::Epoch(). Uploads the set when it changed and the word pool;
  // assigns each row's instance slots. False = nothing planned (no program, no buffer, too many rows): the caller keeps the CPU list.
  bool Plan(uint64_t epoch, const SceneTables& t) {
    planned_ = false;
    rows_n_ = 0, records_.clear();
    if (!Ready() || !t.crowd_set || t.crowd_words.empty() || t.crowd_words.size() > kMaxRows || t.crowd_word_pool.empty()) return false;
    if (epoch != epoch_) epoch_ = epoch, words_.used = rows_.used = args_.used = 0;
    const std::vector<CrowdSetRow>& set = *t.crowd_set;
    const uint32_t set_id = t.crowd_words[0].set_id;
    if (set.empty()) return false;
    if (&set != set_ptr_ || set_id != set_id_ || set.size() != set_n_ || set_.id == rdr::kNoBuffer) {   // a new set: one upload (its rows are const once built)
      set_.used = 0;
      uint32_t at = 0;
      if (!Region(set_, set.size() * sizeof(CrowdSetRow), rdr::kBufUsageStorage, at)) return false;
      r_.UpdateBuffer(set_.id, at, set.data(), set.size() * sizeof(CrowdSetRow));
      set_ptr_ = &set, set_id_ = set_id, set_n_ = set.size();
    }
    words_bytes_ = uint32_t(t.crowd_word_pool.size() * sizeof(uint32_t));
    if (!Region(words_, words_bytes_, rdr::kBufUsageStorage, words_at_)) return false;
    r_.UpdateBuffer(words_.id, words_at_, t.crowd_word_pool.data(), words_bytes_);
    uint32_t slots = 0;
    for (const CrowdClassWords& w : t.crowd_words) {
      Row& row = rows_cpu_[rows_n_++];
      row.words_first = w.words_first, row.set_first = w.set_first, row.count = w.count, row.gate = w.gate, row.slot = slots, row.type = w.type;
      slots += kBuckets * w.count;
    }
    rows_bytes_ = slots * kRowBytes;
    if (!Region(rows_, rows_bytes_, rdr::kBufUsageStorage, rows_at_)) return false;
    planned_ = true;
    return true;
  }

  // The records of one bucket's draw: one per mesh of its model, `index_counts` in the model's mesh order. Returns the first record (the rest follow), kNone when not planned or the
  // constants block is full (the caller skips that draw, counted).
  uint32_t AddRecords(uint32_t row, uint32_t bucket, const std::vector<uint32_t>& index_counts) {
    if (!planned_ || row >= rows_n_ || bucket >= kBuckets || index_counts.empty() || records_.size() + index_counts.size() > kMaxRecords) return kNone;
    const uint32_t first = uint32_t(records_.size());
    for (uint32_t ic : index_counts) records_.push_back({(row << 2) | bucket, ic});
    return first;
  }

  // The Record's dispatch: after the last AddRecords, before the first draw that reads Rows() / Args(). Returns false when nothing was recorded (not planned, no record, no buffer):
  // the caller's draws are then skipped. `density` = the player's CROWD DENSITY (0..100, 100 = every member): below 100 a member is kept while crowd_density::MemberRank(type, k) is
  // below it, in the shader (stateless: the same members every frame, bodies and cards alike).
  bool Record(rdr::FrameBuilder& fb, int density = 100) {
    if (!planned_ || records_.empty()) return false;
    planned_ = false;
    const uint32_t nrec = uint32_t(records_.size());
    if (!Region(args_, nrec * kArgBytes, uint8_t(rdr::kBufUsageStorage | rdr::kBufUsageIndirect), args_at_)) return false;
    zeros_.assign(size_t(nrec) * 5, 0u);
    r_.UpdateBuffer(args_.id, args_at_, zeros_.data(), size_t(nrec) * kArgBytes);   // (a refused dispatch leaves 0 instances)
    words_cpu_.assign(size_t(1 + 2 * rows_n_ + (nrec + 1) / 2) * 4, 0u);
    words_cpu_[0] = rows_n_, words_cpu_[1] = nrec, words_cpu_[2] = uint32_t(g_plant.load(std::memory_order_relaxed)), words_cpu_[3] = uint32_t(std::clamp(density, 0, 100));
    for (uint32_t j = 0; j < rows_n_; ++j) {
      const Row& row = rows_cpu_[j];
      uint32_t* q = &words_cpu_[size_t(1 + 2 * j) * 4];
      q[0] = row.words_first, q[1] = row.set_first, q[2] = row.count, q[3] = row.slot;
      q[4] = row.gate, q[5] = row.type;
    }
    for (uint32_t r = 0; r < nrec; ++r) {
      uint32_t* q = &words_cpu_[size_t(1 + 2 * rows_n_) * 4 + size_t(r) * 2];
      q[0] = records_[r].bucket_key, q[1] = records_[r].index_count;
    }
    rdr::ComputeOp op{};
    op.program = program_;
    op.buffer_count = 4;
    op.buffers[0] = {set_.id, 0, 0, 0};
    op.buffers[1] = {words_.id, words_at_, words_bytes_, 0};
    op.buffers[2] = {rows_.id, rows_at_, rows_bytes_, 1};
    op.buffers[3] = {args_.id, args_at_, nrec * kArgBytes, 1};
    op.constants = fb.PushConstants(words_cpu_.data(), uint32_t(words_cpu_.size() * sizeof(uint32_t)));
    op.groups[0] = rows_n_, op.groups[1] = 1, op.groups[2] = 1;
    fb.Compute(op);
    return true;
  }

  // Valid for draws recorded after Record in this epoch:
  rdr::BufferId Rows() const { return rows_.id; }
  uint32_t RowsOffset(uint32_t row, uint32_t bucket) const { return row < rows_n_ ? rows_at_ + (rows_cpu_[row].slot + bucket * rows_cpu_[row].count) * kRowBytes : 0u; }   // the bucket's first instance row
  rdr::BufferId Args() const { return args_.id; }
  uint32_t ArgsOffset(uint32_t record) const { return args_at_ + record * kArgBytes; }

 private:
  struct Row { uint32_t words_first = 0, set_first = 0, count = 0, gate = 0, slot = 0, type = 0; };
  struct Rec { uint32_t bucket_key, index_count; };
  struct Buf { rdr::BufferId id = rdr::kNoBuffer; size_t cap = 0, used = 0; };
  // `bytes` from the buffer's next aligned offset (`at`); a buffer too small is replaced by a larger one (the old one is destroyed after the frames that may still read it).
  bool Region(Buf& b, size_t bytes, uint8_t usage, uint32_t& at) {
    if (bytes == 0) bytes = 4;
    const size_t start = (b.used + kAlign - 1) / kAlign * kAlign;
    if (b.id != rdr::kNoBuffer && start + bytes <= b.cap) {
      at = uint32_t(start), b.used = start + bytes;
      return true;
    }
    const size_t cap = std::max(bytes, std::max(b.cap * 2, size_t(65536)));
    const rdr::BufferId nb = r_.CreateBuffer(cap, nullptr, usage);
    if (nb == rdr::kNoBuffer) return false;
    if (b.id != rdr::kNoBuffer) r_.DestroyBuffer(b.id);
    b.id = nb, b.cap = cap, b.used = bytes, at = 0;
    if (&b == &set_) set_ptr_ = nullptr;   // (a new set buffer holds nothing yet)
    return true;
  }

  rdr::Renderer& r_;
  bool tried_ = false, planned_ = false;
  uint16_t program_ = rdr::kNoComputeProgram;
  uint64_t epoch_ = 0;
  Buf set_, words_, rows_, args_;
  const std::vector<CrowdSetRow>* set_ptr_ = nullptr;
  uint32_t set_id_ = 0;
  size_t set_n_ = 0;
  uint32_t words_at_ = 0, words_bytes_ = 0, rows_at_ = 0, rows_bytes_ = 0, args_at_ = 0;
  Row rows_cpu_[kMaxRows];
  uint32_t rows_n_ = 0;
  std::vector<Rec> records_;
  std::vector<uint32_t> words_cpu_, zeros_;
};

}  // namespace rdr_scene::crowd_cull
