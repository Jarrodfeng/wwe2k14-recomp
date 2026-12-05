// S112 RCOMPUTE unit (offline, a headless GPU renderer, no game files): the renderer's general compute (rdr::ComputeOp), storage / indirect buffers (CreateBuffer usage),
// DrawOp::indirect and the buffer barriers between them (docs\research\s112\CROWDCULL.md section 4.1, docs\research\s112\RCOMPUTE.md; src\renderer\renderer_parts\compute_buffers.inc).
// Built by tools\scene\build_rig.ps1 -> out\tools\compute_unit.exe.
//   compute_unit            the real arm, then each planted twin in a fresh renderer: exit 0 only when the real arm passes AND every twin is caught by ITS judge
//   compute_unit --plant N  that twin alone (its FAIL lines show what caught it; exit 1 = caught)
// The frame: a ComputeOp (rdr_compute_selftest.comp, one workgroup of 64) keeps member i of n = 40 when i % keep == 0, writes the kept members' cell offsets into a storage
// buffer (ascending i) and ONE DrawIndexedIndirect record (instanceCount = the kept count) into a storage + indirect buffer; then a pass draws a one-pixel quad per instance
// with DrawOp::indirect (DrawOp::instances is 0: only the GPU's record can draw anything) into an 8x8 target, read back: pixel (i % 8, i / 8) is white exactly for the kept members.
// The validation is core + synchronisation WITH shader accesses (RendererOptions::validation_shader_accesses): without it the layer (VVL 1.4.363) does not see a dispatch's
// storage-buffer writes, and a missing dispatch -> draw barrier read 0 errors (measured, S112 RCOMPUTE review). The counter is process-wide: each arm judges its own delta.
// Planted twins (each judged by what is GPU-independent; a picture check that also fails is a bonus, never the judge of a barrier twin):
//   1 = rdr::g_compute_plant 1: after a dispatch its written buffers are marked readable by every stage, so the dispatch -> draw barrier is left out. Judge: validation.
//   2 = a wrong indirect argument: the draw names the buffer's second record (offset 20, uploaded zeros: instanceCount 0). Judge: the pictures (nothing is drawn).
//   3 = rdr::g_compute_plant 2: the upload barriers do not cover compute / indirect (UploadStagesExtra adds nothing). Judge: validation (the initial upload -> indirect read,
//       the decoy upload after a compute write, the compute write after that upload).
//   4 = rdr::g_compute_plant 3: a compute access gets no barrier (compute -> compute, draw -> compute). Judge: validation.
//   5 = rdr::g_compute_plant 4: CreateComputeProgram makes a new program for SPIR-V it already made (S112 CROWDSKIN2). Judge: the same program created 100 more times is one id.
//   6 = rdr::g_compute_plant 5: a compute step's images are not moved to GENERAL (no image barrier before the dispatch). Judge: validation.
//   7 = rdr::g_compute_plant 6: every program is made on the whole layout (8 buffers, 6 images). Judge: the shape check (S112 RCOMPUTE2 review: on a device allowing 0 storage images a
//       stage the buffer program is still made, the 1-image program is not; allowing 1, the 1-image program is made and the 2-image one is not: rdr::g_compute_image_limit).
//   8 = rdr::g_compute_plant 7: a keyed step's image takes the key when the step is compiled, not recorded. Judge: the keyed counts (a key-B step in a DisplayOnly frame, where the
//       persistent step is not recorded, must not stop the next Full frame's key-B step: S112 RCOMPUTE2 review, the binder's stale direction table after a dropped frame).
// S112 RCOMPUTE2, the image case (the real arm and twin 6): rdr_compute_image_selftest.comp writes every texel of the six layers of cube A (a storage image, ComputeImage::write 2); its
// COPY_STEP twin reads A and writes B (A's texel with red and blue exchanged) in the next step of the same frame; both are read back exactly. A ComputeOp naming an image made without
// kUsageStorage is dropped whole (compute_bad).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../../src/renderer/compute_ops.h"
#include "../../src/renderer/frame_builder.h"
#include "../../src/renderer/problem.h"
#include "../../src/renderer/renderer.h"
#include "../../src/renderer/shaders/spv/rdr_compute_selftest_comp.h"
#include "../../src/renderer/shaders/spv/rdr_compute_image_selftest_comp.h"        // S112 RCOMPUTE2: the image case
#include "../../src/renderer/shaders/spv/rdr_compute_image_selftest_comp_copy.h"
#include "../../src/renderer/shaders/spv/test_compute_draw_frag.h"
#include "../../src/renderer/shaders/spv/test_compute_draw_vert.h"

using namespace rdr;

namespace {

int g_fail = 0;
bool g_picture_failed = false;
void Check(bool ok, const char* what, bool picture = false) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++g_fail, g_picture_failed |= picture;
}

uint64_t ProblemTotal(const char* name) {
  ProblemCount counts[kMaxProblemNames];
  const int n = ProblemCounts(counts, kMaxProblemNames);
  for (int i = 0; i < n && i < kMaxProblemNames; ++i)
    if (std::strcmp(counts[i].name, name) == 0) return counts[i].count;
  return 0;
}

constexpr uint32_t kSide = 8, kMembers = 40;
constexpr uint16_t kFormatR32G32Sfloat = 103;   // VK_FORMAT_R32G32_SFLOAT

struct ComputeConstants {
  uint32_t p[4];   // n, keep, index_count, -
  float cell[4];   // a cell's NDC width, height, the columns, -
};

struct ArmResult {
  int fails = 0;
  bool validation_flagged = false;   // this arm's own validation errors (delta) were not 0
  bool picture_failed = false;       // a picture check failed
  bool dedupe_failed = false;        // the same SPIR-V created again was not the same program
  bool shape_failed = false;         // S112 RCOMPUTE2 review: a program was made or refused against what it declares
  bool key_failed = false;           // S112 RCOMPUTE2 review: a keyed step was recorded or held against what its image holds
};

// One arm in a fresh renderer.
ArmResult RunArm(int plant) {
  g_fail = 0, g_picture_failed = false;
  ArmResult result;
  g_compute_plant.store(plant == 1 ? 1 : plant == 3 ? 2 : plant == 4 ? 3 : plant == 5 ? 4 : plant == 6 ? 5 : plant == 7 ? 6 : plant == 8 ? 7 : 0);
  static const char* const kNames[] = {"real", "twin 1 (no barrier between the dispatch and the draw)", "twin 2 (the draw names the wrong indirect record)",
                                       "twin 3 (the upload barriers do not cover compute / indirect)", "twin 4 (no barrier before a compute access)",
                                       "twin 5 (a repeated create makes a new program)", "twin 6 (a compute step's images are not moved to GENERAL)",
                                       "twin 7 (every program on the whole layout)", "twin 8 (a keyed step's key taken when it is compiled)"};
  std::printf("---- arm: %s\n", plant >= 0 && plant <= 8 ? kNames[plant] : "?");
  RendererOptions options;
  options.validation = 1;                     // core + synchronisation
  options.validation_shader_accesses = true;  // ... with the shaders' descriptor accesses (else a dispatch's writes are invisible to it)
  options.counts = true;
  std::string error;
  std::unique_ptr<Renderer> renderer = Renderer::Create(options, error);
  if (!renderer) {
    std::printf("FAIL  the renderer did not start: %s\n", error.c_str());
    result.fails = 1;
    return result;
  }
  Renderer& r = *renderer;
  const uint64_t errors_before = r.validation_errors();
  Check(r.validation_active(), "the validation layer is loaded (the barrier twins are judged by it)");
  if (plant == 0 || plant == 7) {   // S112 RCOMPUTE2 review: a program's layout follows what it declares (before any program is made: a made program is found again by its words)
    g_compute_image_limit.store(0);   // a device allowing no storage image a stage
    const bool buffers_made = r.CreateComputeProgram(kSpv_rdr_compute_selftest_comp, sizeof(kSpv_rdr_compute_selftest_comp)) != kNoComputeProgram;
    const bool one_refused = r.CreateComputeProgram(kSpv_rdr_compute_image_selftest_comp, sizeof(kSpv_rdr_compute_image_selftest_comp)) == kNoComputeProgram;
    g_compute_image_limit.store(1);   // ... one
    const bool one_made = r.CreateComputeProgram(kSpv_rdr_compute_image_selftest_comp, sizeof(kSpv_rdr_compute_image_selftest_comp)) != kNoComputeProgram;
    const bool two_refused = r.CreateComputeProgram(kSpv_rdr_compute_image_selftest_comp_copy, sizeof(kSpv_rdr_compute_image_selftest_comp_copy)) == kNoComputeProgram;
    g_compute_image_limit.store(-1);
    result.shape_failed = !(buffers_made && one_refused && one_made && two_refused);
    char shape_line[300];
    std::snprintf(shape_line, sizeof shape_line, "a program's layout is what it declares: 0 storage images allowed: the buffer program made %d (1), the 1-image program refused %d (1); 1 allowed: the 1-image "
                  "program made %d (1), the 2-image program refused %d (1)", int(buffers_made), int(one_refused), int(one_made), int(two_refused));
    Check(!result.shape_failed, shape_line);
    if (plant == 7) {   // twin 7 is judged by the shape check alone (its whole-layout programs make the buffer frames below a counted, fatal compute_bad Problem)
      g_compute_plant.store(0);
      result.fails = g_fail;
      return result;
    }
  }
  const uint16_t prog = r.CreateComputeProgram(kSpv_rdr_compute_selftest_comp, sizeof(kSpv_rdr_compute_selftest_comp));
  Check(prog != kNoComputeProgram, "CreateComputeProgram makes the program on the shared compute layout");
  if (prog == kNoComputeProgram) {
    result.fails = g_fail;
    return result;
  }

  ProgramDesc gd;
  gd.name = "test_compute_draw";
  gd.vertex_spirv = kSpv_test_compute_draw_vert, gd.vertex_bytes = sizeof(kSpv_test_compute_draw_vert);
  gd.fragment_spirv = kSpv_test_compute_draw_frag, gd.fragment_bytes = sizeof(kSpv_test_compute_draw_frag);
  const uint16_t gprog = r.AddProgram(gd);
  VertexLayoutDesc vl{};
  vl.attribute_count = 2;
  vl.attributes[0] = {0, 0, kFormatR32G32Sfloat, 0};
  vl.attributes[1] = {1, 1, kFormatR32G32Sfloat, 0};
  vl.strides[0] = 8, vl.strides[1] = 8;
  vl.per_instance[1] = 1;
  const uint16_t layout = r.AddVertexLayout(vl);

  ImageDesc td;
  td.width = td.height = uint16_t(kSide), td.format = Format::RGBA8, td.usage = uint8_t(kUsageTarget | kUsageSampled);
  const ImageId target = r.CreateImage(td);
  const float cw = 2.0f / float(kSide);
  const float quad[8] = {-1, -1, -1 + cw, -1, -1, -1 + cw, -1 + cw, -1 + cw};
  const uint16_t index[6] = {0, 1, 2, 2, 1, 3};
  const BufferId quad_buf = r.CreateBuffer(sizeof(quad), quad);
  const BufferId index_buf = r.CreateBuffer(sizeof(index), index);
  const BufferId inst_buf = r.CreateBuffer(64 * 8, nullptr, kBufUsageStorage);
  const uint32_t zeros[10] = {};   // two records: [0] the one the shader writes, [1] a decoy of zeros (twin 2 draws it)
  const BufferId args_buf = r.CreateBuffer(sizeof(zeros), zeros, uint8_t(kBufUsageStorage | kBufUsageIndirect));
  // Tracked buffers whose contents are only the CPU's initial data (never written by a dispatch): the first 5 cells' offsets and ONE record drawing 5 instances
  float init_offsets[64 * 2] = {};
  for (uint32_t i = 0; i < 5; ++i) init_offsets[i * 2] = float(i % kSide) * cw, init_offsets[i * 2 + 1] = float(i / kSide) * cw;
  const uint32_t init_record[5] = {6, 5, 0, 0, 0};
  const BufferId init_inst = r.CreateBuffer(sizeof(init_offsets), init_offsets, kBufUsageStorage);
  const BufferId init_args = r.CreateBuffer(sizeof(init_record), init_record, kBufUsageIndirect);
  Check(quad_buf && index_buf && inst_buf && args_buf && init_inst && init_args && target, "the buffers (plain, storage, storage + indirect, indirect) and the target are made");

  FrameBuilder fb;
  uint64_t tick = 0;
  // the frame: `keeps` ComputeOps in a row on the same two buffers (the last one's keep is the picture) -> pass (clear + ONE indirect draw);
  // `bad` = the ComputeOp names the plain vertex buffer (no kBufUsageStorage); `init` = no compute, the draw reads init_inst / init_args; `wait` = WaitIdle after the frame
  struct Spec {
    std::vector<uint32_t> keeps;
    RenderMode mode = RenderMode::Full;
    bool lasting = false, bad = false, init = false, wait = true;
  };
  const auto render = [&](const Spec& s) {
    fb.Begin(++tick);
    for (uint32_t keep : s.keeps) {
      const ComputeConstants k{{kMembers, keep, 6, 0}, {cw, cw, float(kSide), 0}};
      ComputeOp c{};
      c.program = prog;
      c.buffer_count = 2;
      c.buffers[0] = {s.bad ? quad_buf : inst_buf, 0, 0, 1};
      c.buffers[1] = {args_buf, 0, 0, 1};
      c.constants = fb.PushConstants(&k, sizeof(k));
      c.lasting = s.lasting ? 1 : 0;
      fb.Compute(c);
    }
    TargetsOp t;
    t.color[0].image = target, t.color_count = 1;
    fb.SetTargets(t);
    ClearOp cl;
    cl.flags = kClearColor, cl.full = 1, cl.color[3] = 1.0f;
    fb.Clear(cl);
    DrawState ds{};
    ds.program = gprog, ds.vertex_layout = layout, ds.topology = 3 /* TRIANGLE_LIST */, ds.depth_compare = 7 /* ALWAYS */;
    for (BlendState& b : ds.blend) b.write_mask = 0xF;
    DynamicState dy{};
    dy.viewport[2] = dy.viewport[3] = float(kSide), dy.viewport[5] = 1.0f;
    dy.scissor.width = dy.scissor.height = kSide;
    dy.stencil_compare_mask = dy.stencil_write_mask = 0xFF;
    DrawOp d{};
    d.state = fb.State(ds);
    d.dynamic = fb.Dynamic(dy);
    d.textures = fb.Textures(TextureSet{});
    d.vertex[0] = {quad_buf, 0};
    d.vertex[1] = {s.init ? init_inst : inst_buf, 0};
    d.index = {index_buf, 0};
    d.count = 6, d.instances = 0;   // the record's counts are the GPU's: a plain draw of 0 instances draws nothing
    d.indirect = s.init ? BufferRange{init_args, 0} : BufferRange{args_buf, plant == 2 ? 20u : 0u};
    fb.Draw(d, 0);
    r.RenderFrame(fb.Finish(), s.mode);
    if (s.wait) r.WaitIdle();
    return r.LastFrameCounts().total.dispatches;
  };
  // the target read back against `want` (pixel i lit)
  const auto picture = [&](const std::function<bool(uint32_t)>& want, uint32_t& white) {
    std::vector<uint8_t> px;
    uint32_t w = 0, h = 0;
    ImageRef ref;
    ref.image = target;
    white = 0;
    if (!r.ReadImage(ref, px, w, h) || w != kSide || h != kSide) return false;
    bool exact = true;
    for (uint32_t i = 0; i < kSide * kSide; ++i) {
      const bool lit = px[i * 4] == 255 && px[i * 4 + 1] == 255 && px[i * 4 + 2] == 255;
      white += lit ? 1 : 0;
      exact &= lit == want(i) && (lit || (px[i * 4] == 0 && px[i * 4 + 1] == 0 && px[i * 4 + 2] == 0));
    }
    return exact;
  };
  const auto kept = [](uint32_t keep) { return [keep](uint32_t i) { return i < kMembers && i % keep == 0; }; };

  uint32_t white = 0;
  render({{}, RenderMode::Full, false, false, true});
  const bool p0 = picture([](uint32_t i) { return i < 5; }, white);
  Check(p0 && white == 5, "a tracked buffer's initial data (CreateBuffer `initial` with kBufUsageStorage / kBufUsageIndirect) reaches the GPU: the CPU's record draws its 5 cells", true);
  const uint32_t d1 = render({{3}});
  const bool p1 = picture(kept(3), white);
  const FrameCounts& fc = r.LastFrameCounts();
  Check(d1 == 1 && fc.total.indexed_draws == 1, "Full: ONE compute dispatch and ONE indexed (indirect) draw recorded");
  Check(p1 && white == 14, "keep 3: the 14 kept members are drawn, each at its own cell, nothing else (the record's instanceCount and the storage rows are the shader's)", true);
  render({{5}});
  const bool p2 = picture(kept(5), white);
  Check(p2 && white == 8, "keep 5 (the next frame): 8 members drawn: the shader rewrote the record and the rows (compute -> draw -> compute -> draw)", true);
  const uint32_t disp_display = render({{3}, RenderMode::DisplayOnly});
  const uint32_t disp_persist = render({{3}, RenderMode::PersistentOnly});
  Check(disp_display == 1 && disp_persist == 0, "a compute step whose output only a display pass reads runs with the display work (DisplayOnly 1, PersistentOnly 0)");
  const uint32_t last_persist = render({{4}, RenderMode::PersistentOnly, true});
  const uint32_t last_display = render({{4}, RenderMode::DisplayOnly, true});
  const bool p3 = picture(kept(4), white);
  Check(last_persist == 1 && last_display == 0 && p3 && white == 10, "a lasting compute step runs once per game frame (PersistentOnly 1, DisplayOnly 0) and the redraw draws its output (keep 4: 10)", true);
  // compute -> compute in one frame, then (no host wait: the frames overlap on the queue) an upload into the buffer the dispatches wrote, then a dispatch writing it again
  const uint32_t two = render({{2, 3}, RenderMode::Full, false, false, false, false});
  r.UpdateBuffer(args_buf, 20, zeros, 20);   // the decoy record again: a copy after a compute write, before the next one
  render({{6}});
  const bool p4 = picture(kept(6), white);
  Check(two == 2 && p4 && white == 7, "two dispatches on the same buffers in one frame (2 recorded), then an upload into that buffer and a dispatch after it: keep 6 draws 7", true);
  if (plant == 0) {
    g_problem_nonfatal.store(true);
    const uint64_t before = ProblemTotal("compute_bad");
    const uint32_t refused = render({{3}, RenderMode::Full, false, true});
    g_problem_nonfatal.store(false);
    Check(refused == 0 && ProblemTotal("compute_bad") == before + 1, "a ComputeOp naming a buffer made without kBufUsageStorage is dropped whole, as a counted Problem (compute_bad)");
  }
  if (plant == 0 || plant == 6) {   // S112 RCOMPUTE2: storage images: the write step, then the copy step reading what it wrote, in one frame; both images read back
    const uint16_t write_prog = r.CreateComputeProgram(kSpv_rdr_compute_image_selftest_comp, sizeof(kSpv_rdr_compute_image_selftest_comp));
    const uint16_t copy_prog = r.CreateComputeProgram(kSpv_rdr_compute_image_selftest_comp_copy, sizeof(kSpv_rdr_compute_image_selftest_comp_copy));
    ImageDesc sd;
    sd.width = sd.height = uint16_t(kSide), sd.kind = ImageKind::Cube, sd.format = Format::RGBA8, sd.usage = uint8_t(kUsageStorage | kUsageSampled);   // a cube: the renderer's layered image (an Image2D's sampled view is one layer)
    const ImageId ia = r.CreateImage(sd), ib = r.CreateImage(sd);
    Check(write_prog != kNoComputeProgram && copy_prog != kNoComputeProgram && ia != kNoImage && ib != kNoImage, "the image programs and two RGBA8 storage cubes are made");
    fb.Begin(++tick);
    ComputeOp wr{};
    wr.program = write_prog, wr.image_count = 1, wr.images[0] = ComputeImage{ia, 2};
    wr.groups[2] = 6;
    fb.Compute(wr);
    ComputeOp cp{};
    cp.program = copy_prog, cp.image_count = 2, cp.images[0] = ComputeImage{ia, 0}, cp.images[1] = ComputeImage{ib, 2};
    cp.groups[2] = 6;
    fb.Compute(cp);
    r.RenderFrame(fb.Finish(), RenderMode::Full);
    r.WaitIdle();
    const uint32_t steps = r.LastFrameCounts().total.dispatches;
    bool a_ok = true, b_ok = true;
    for (uint8_t layer = 0; layer < 6; ++layer) {
      std::vector<uint8_t> pa, pb;
      uint32_t aw = 0, ah = 0, bw = 0, bh = 0;
      ImageRef ra, rb;
      ra.image = ia, ra.layer = layer, rb.image = ib, rb.layer = layer;
      const bool read_a = r.ReadImage(ra, pa, aw, ah), read_b = r.ReadImage(rb, pb, bw, bh);
      a_ok = a_ok && read_a && aw == kSide && ah == kSide && pa.size() >= size_t(kSide) * kSide * 4;
      b_ok = b_ok && read_b && bw == kSide && bh == kSide && pb.size() >= size_t(kSide) * kSide * 4;
      for (uint32_t i = 0; i < kSide * kSide && a_ok && b_ok; ++i) {
        const uint32_t x = i % kSide, y = i / kSide;
        const uint8_t red = ((x + y + layer) & 1u) ? 255 : 0, green = (x & 1u) ? 255 : 0, blue = ((y >> 1) & 1u) ? 255 : 0;
        a_ok = pa[i * 4] == red && pa[i * 4 + 1] == green && pa[i * 4 + 2] == blue && pa[i * 4 + 3] == 255;
        b_ok = pb[i * 4] == blue && pb[i * 4 + 1] == green && pb[i * 4 + 2] == red && pb[i * 4 + 3] == 255;
      }
    }
    Check(steps == 2, "the image frame records its two compute steps (write A; read A, write B)");
    Check(a_ok, "image A holds the write step's pattern on all six layers (a storage-image write, read back)", true);
    Check(b_ok, "image B is A with red and blue exchanged on all six layers: the copy step read A after the write step (the image barrier between two compute steps)", true);
    if (plant == 0) {
      ImageDesc plain = sd;
      plain.usage = kUsageSampled;
      const ImageId ic = r.CreateImage(plain);
      g_problem_nonfatal.store(true);
      const uint64_t before = ProblemTotal("compute_bad");
      fb.Begin(++tick);
      ComputeOp bad{};
      bad.program = write_prog, bad.image_count = 1, bad.images[0] = ComputeImage{ic, 2};
      bad.groups[2] = 6;
      fb.Compute(bad);
      r.RenderFrame(fb.Finish(), RenderMode::Full);
      r.WaitIdle();
      const uint32_t refused = r.LastFrameCounts().total.dispatches;
      g_problem_nonfatal.store(false);
      Check(refused == 0 && ProblemTotal("compute_bad") == before + 1, "a ComputeOp naming an image made without kUsageStorage is dropped whole, as a counted Problem (compute_bad)");
    }
  }
  if (plant == 0 || plant == 8) {   // S112 RCOMPUTE2 review: a keyed step is recorded only when its image does not hold the key from a RECORDED step (ComputeOp::content_key)
    const uint16_t write_prog = r.CreateComputeProgram(kSpv_rdr_compute_image_selftest_comp, sizeof(kSpv_rdr_compute_image_selftest_comp));
    ImageDesc kd;
    kd.width = kd.height = uint16_t(kSide), kd.kind = ImageKind::Cube, kd.format = Format::RGBA8, kd.usage = uint8_t(kUsageStorage | kUsageSampled | kUsageLasting);   // lasting: its writer is persistent
    const ImageId ik = r.CreateImage(kd);
    const auto keyed = [&](uint64_t key, RenderMode mode) {
      fb.Begin(++tick);
      ComputeOp op{};
      op.program = write_prog, op.image_count = 1, op.images[0] = ComputeImage{ik, 2}, op.content_key = key;
      op.groups[2] = 6;
      fb.Compute(op);
      r.RenderFrame(fb.Finish(), mode);
      r.WaitIdle();
      return r.LastFrameCounts().total.dispatches;
    };
    const uint64_t records_before = r.KeyedComputeRecords();
    const uint32_t a1 = keyed(11, RenderMode::Full), a2 = keyed(11, RenderMode::Full);
    const uint32_t b_display = keyed(22, RenderMode::DisplayOnly);   // built, never recorded (a persistent step in a redraw; live: a frame dropped before recording)
    const uint32_t b1 = keyed(22, RenderMode::Full), plain = keyed(0, RenderMode::Full), b2 = keyed(22, RenderMode::Full);
    const uint64_t records = r.KeyedComputeRecords() - records_before;
    result.key_failed = !(write_prog != kNoComputeProgram && ik != kNoImage && a1 == 1 && a2 == 0 && b_display == 0 && b1 == 1 && plain == 1 && b2 == 1 && records == 3);
    char key_line[400];
    std::snprintf(key_line, sizeof key_line, "a keyed step: key A recorded %u (1), key A again %u (0: held), key B in a DisplayOnly frame %u (0), key B in the next Full frame %u (1: the frame that "
                  "was not recorded keyed nothing), an unkeyed write %u (1), key B again %u (1: the unkeyed write cleared it); keyed records %llu (3)", a1, a2, b_display, b1, plain, b2,
                  static_cast<unsigned long long>(records));
    Check(!result.key_failed, key_line);
  }
  {   // S112 CROWDSKIN2: the same SPIR-V created again is the same program (CreateComputeProgram finds it by its words), so no caller fills the table by repeating a create
    bool same = true;
    for (int k = 0; k < 100; ++k) same = r.CreateComputeProgram(kSpv_rdr_compute_selftest_comp, sizeof(kSpv_rdr_compute_selftest_comp)) == prog && same;
    result.dedupe_failed = !same;
    Check(same, "the same program created 100 more times is the same id (one slot of the 64-program table)");
  }
  r.WaitIdle();
  const uint64_t errors = r.validation_errors() - errors_before;
  result.validation_flagged = errors != 0;
  char line[200];
  std::snprintf(line, sizeof line, "no validation error in this arm (core + synchronisation with shader accesses): %llu", static_cast<unsigned long long>(errors));
  Check(errors == 0, line);
  g_compute_plant.store(0);
  result.fails = g_fail, result.picture_failed = g_picture_failed;
  std::printf("arm %d: %d fail (validation %s, pictures %s)\n", plant, g_fail, result.validation_flagged ? "flagged" : "clean", result.picture_failed ? "wrong" : "right");
  return result;
}

}  // namespace

int main(int argc, char** argv) {
  int only = -1;
  for (int i = 1; i + 1 < argc; ++i)
    if (std::string(argv[i]) == "--plant") only = std::atoi(argv[i + 1]);
  if (only >= 0) return RunArm(only).fails ? 1 : 0;
  const ArmResult real = RunArm(0);
  bool ok = real.fails == 0;
  std::printf("compute_unit: real arm %s\n", real.fails ? "FAILED" : "passed");
  for (int twin = 1; twin <= 8; ++twin) {
    const ArmResult t = RunArm(twin);
    // each twin by its own judge: a barrier by the validation layer, the wrong record by the pictures, the repeated create by its ids, the whole layout by the shape check, the compiled key by the keyed counts
    const bool caught = twin == 2 ? t.picture_failed : twin == 5 ? t.dedupe_failed : twin == 7 ? t.shape_failed : twin == 8 ? t.key_failed : t.validation_flagged;
    std::printf("compute_unit: twin %d %s (by %s)\n", twin, caught ? "caught" : "NOT CAUGHT",
                twin == 2 ? "the pictures" : twin == 5 ? "the program ids" : twin == 7 ? "the shape check" : twin == 8 ? "the keyed counts" : "the validation layer");
    ok &= caught;
  }
  std::printf(ok ? "ALL PASS\n" : "FAILED\n");
  return ok ? 0 : 1;
}
