// S112 RCOMPUTE (docs\research\s112\CROWDCULL.md section 4.1): the renderer's general compute (api.h ComputeOp, kBufUsageStorage / kBufUsageIndirect, DrawOp::indirect).
// Recorded by renderer_parts\compute_buffers.inc (RecordCompute, BufferAccess, PassBufferReads, IssueIndexed); proved by tools\renderer\compute_unit.cpp.
#pragma once
#include <atomic>
#include <cstdint>

namespace rdr {

constexpr uint32_t kMaxComputePrograms = 64;   // Renderer::CreateComputeProgram's table
constexpr uint32_t kComputeSetsPerSlot = 64;   // ComputeOps one Render may record (one descriptor set each, from the frame slot's pool)

// Offline plants (compute_unit only; a player's frame never sets it), each judged by the validation layer (synchronisation with shader accesses: RendererOptions::validation_shader_accesses):
//   1 = after a compute dispatch its written buffers are marked readable by every stage, so the barrier between the dispatch and the draws that read them is left out;
//   2 = the upload barriers do not cover compute / indirect (UploadStagesExtra adds nothing);
//   3 = a compute access gets no barrier (BufferAccess pushes none for a compute-stage access: compute -> compute, draw -> compute).
//   5 = (S112 RCOMPUTE2) a compute step's images are not moved to GENERAL (RecordCompute: no image barrier before the dispatch; compute_unit twin 6).
//   6 = (S112 RCOMPUTE2 review) every program is made on the whole layout (8 storage buffers and 6 storage images whatever it declares); compute_unit twin 7, judged by which
//       programs a small storage-image limit (g_compute_image_limit) refuses.
//   7 = (S112 RCOMPUTE2 review) a keyed step's images take its key when the step is COMPILED, not when it is recorded (a frame built but never recorded still counts);
//       compute_unit twin 8, judged by the keyed step's dispatch counts.
//   Plant 1 (and rdr::g_light_cube_plant 1, light_cubes.h) also marks a step's written IMAGES readable by the fragment stage already: the barrier before their readers is left out.
inline std::atomic<int> g_compute_plant{0};
// Offline only (compute_unit): the storage images a stage CreateComputeProgram takes the device to allow (-1 = the device's own maxPerStageDescriptorStorageImages).
inline std::atomic<int> g_compute_image_limit{-1};

}  // namespace rdr
