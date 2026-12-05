// S112 CROWDSKIN unit (offline, a headless GPU renderer, no game files): the crowd's pose on the GPU (src\renderer_scene\crowd_pose_pass.h + rdr_crowd_pose.comp) against the
// GAME's skin rule (S112 CROWDSKIN2: the four crowd skin loops crowd_manager_update sub_8250BAF0 calls, docs\research\s112\CROWDSKIN_LAND.md claims), written here from the
// listing as the reference: per vertex, the mesh's `pairs` (slot byte, file weight) pairs; pair j < pairs - 1 weighs its file weight, the last 1 minus the earlier weights (a 255
// pair counts 0.0 there), a lone pair 1; a slot byte of 255 drops its term; the terms are summed with nothing divided.
// Built by tools\scene\build_rig.ps1 -> out\tools\crowd_pose_unit.exe.
//   crowd_pose_unit            the real arm, then each planted twin in a fresh renderer: exit 0 only when the real arm passes AND every twin is caught
//   crowd_pose_unit --plant N  that twin alone (exit 1 = caught)
// The frame: two body classes (meshes of 300 vertices with 2 pairs, 7 with 1, 129 with 4; 1000 with 3) with random pairs (slot bytes of 255 with weight left, weights 0 or
// negative, pairs whose node the loader could not name, node indices past the palettes), posed by 10 jobs (22-node palettes, a 5-node one, a 30-node one, the stored pose;
// more than one dispatch's constants block, so the pass makes 2 dispatches); the posed buffer is then drawn as vertex binding 0 (as the crowd's instanced draws bind it) by
// test_crowd_pose_read.vert/.frag, every float written bit for bit into an RGBA8 target and read back. Judges: every posed float within float tolerance of the game's rule
// (stored-pose / uv floats exactly equal), the first vertex (2 pairs: slot 3 weight 0.7, slot byte 255 weight 0.3) at 0.7 x (p M) (the game's shrink toward the origin), the
// bad-reference census equal to the reference's count per job, the dispatches 2, the validation layer silent (core + synchronisation with shader accesses).
// Planted twins (crowd_pose::g_plant): 1 = the palette rows packed as columns (judge: the posed floats); 2 = the census counts past count + 1 (judge: the census);
// 3 = our old renormalising rule in GamePairs (judge: the posed floats).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "../../src/renderer/compute_ops.h"
#include "../../src/renderer/frame_builder.h"
#include "../../src/renderer/renderer.h"
#include "../../src/renderer/shaders/spv/test_crowd_pose_read_frag.h"
#include "../../src/renderer/shaders/spv/test_crowd_pose_read_vert.h"
#include "../../src/renderer_scene/crowd_pose_pass.h"

using namespace rdr;
namespace cp = rdr_scene::crowd_pose;

namespace {

constexpr uint32_t kSide = 256;                  // the read-back target (test_crowd_pose_read.vert's 256 x 256)
constexpr uint32_t kMaxRead = kSide * kSide / 8;  // posed vertices one read-back holds
constexpr uint16_t kR32G32B32 = 106, kR32G32 = 103;

int g_fail = 0;
void Check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++g_fail;
}

uint32_t g_seed = 12345;
float Rand(float lo, float hi) {   // a fixed LCG: the same inputs every run
  g_seed = g_seed * 1664525u + 1013904223u;
  return lo + (hi - lo) * float(g_seed >> 8) / float(1u << 24);
}

// One vertex as the file stores its skin: the mesh's pair count, each pair's slot byte (255 = none) and file weight, and the node the loader names for the slot.
struct RawVertex {
  float pos[3], normal[3], uv[2];
  uint32_t pairs = 1;
  uint8_t slot[4] = {255, 255, 255, 255};
  float file_w[4] = {0, 0, 0, 0};
  uint16_t node[4] = {cp::kNoNode, cp::kNoNode, cp::kNoNode, cp::kNoNode};
};

// The game's skin loops on one vertex (the reference): `out` 8 floats, `mag` = per float the sum of the absolute terms (the tolerance's scale). Returns the references that
// move the vertex (a node and a weight other than 0) past the palette: the pass adds nothing for them.
uint32_t GameRef(const RawVertex& v, const float* palette, uint32_t count, float* out, float* mag) {
  std::memcpy(out + 6, v.uv, sizeof v.uv);
  for (int c = 0; c < 6; ++c) mag[c] = 0.f;
  mag[6] = mag[7] = 0.f;
  if (!palette) {   // ours: no palette = the stored pose
    std::memcpy(out, v.pos, sizeof v.pos), std::memcpy(out + 3, v.normal, sizeof v.normal);
    return 0;
  }
  uint32_t bad = 0;
  float p[3] = {0, 0, 0}, n[3] = {0, 0, 0};
  float last_w = 1.f;   // the game's last weight: ((1 - f0) - f1) - f2, f = 0.0 ([0x8218B8CC]) for a 255 pair
  for (uint32_t j = 0; j < v.pairs; ++j) {
    const bool last = j + 1 == v.pairs;
    const float w = v.pairs == 1 ? 1.f : last ? last_w : v.file_w[j];
    if (!last) last_w = last_w - (v.slot[j] == 255 ? 0.f : v.file_w[j]);
    if (v.slot[j] == 255 || v.node[j] == cp::kNoNode || w == 0.f) continue;
    if (v.node[j] >= count) { ++bad; continue; }
    const float* t = palette + size_t(v.node[j]) * 16;
    for (int c = 0; c < 3; ++c) {
      p[c] += w * (v.pos[0] * t[c] + v.pos[1] * t[4 + c] + v.pos[2] * t[8 + c] + t[12 + c]);
      n[c] += w * (v.normal[0] * t[c] + v.normal[1] * t[4 + c] + v.normal[2] * t[8 + c]);
      mag[c] += std::fabs(w) * (std::fabs(v.pos[0] * t[c]) + std::fabs(v.pos[1] * t[4 + c]) + std::fabs(v.pos[2] * t[8 + c]) + std::fabs(t[12 + c]));
      mag[3 + c] += std::fabs(w) * (std::fabs(v.normal[0] * t[c]) + std::fabs(v.normal[1] * t[4 + c]) + std::fabs(v.normal[2] * t[8 + c]));
    }
  }
  for (int c = 0; c < 3; ++c) out[c] = p[c], out[3 + c] = n[c];
  return bad;
}

struct Body {
  std::vector<RawVertex> raw;
  std::vector<cp::SourceVertex> src;
};

void AddMesh(Body& b, size_t n, uint16_t span, uint32_t pairs) {
  for (size_t i = 0; i < n; ++i) {
    RawVertex r;
    for (int c = 0; c < 3; ++c) r.pos[c] = Rand(-90.f, 90.f), r.normal[c] = Rand(-1.f, 1.f);
    r.uv[0] = Rand(0.f, 1.f), r.uv[1] = Rand(0.f, 1.f);
    r.pairs = pairs;
    for (uint32_t j = 0; j < pairs; ++j) {
      const bool none = pairs > 1 && Rand(0.f, 1.f) < 0.15f;   // a 255 pair (its weight stays in the file and counts 0.0 for the last pair); never on a lone pair
      r.slot[j] = none ? 255 : uint8_t(uint32_t(Rand(0.f, float(span))) % span);
      const float x = Rand(0.f, 1.f);
      r.file_w[j] = x < 0.1f ? 0.f : x < 0.15f ? -0.2f * x : x / float(pairs);
      r.node[j] = r.slot[j] == 255 || Rand(0.f, 1.f) < 0.03f ? cp::kNoNode : uint16_t(r.slot[j]);   // (3 %: a slot the loader could not name)
    }
    if (b.raw.empty() && pairs == 2) {   // the 255-with-weight vertex: slot 3 weighs 0.7, the second pair is a 255 with 0.3 in the file
      r.slot[0] = 3, r.file_w[0] = 0.7f, r.node[0] = 3;
      r.slot[1] = 255, r.file_w[1] = 0.3f, r.node[1] = cp::kNoNode;
    }
    cp::SourceVertex s;
    std::memcpy(s.pos, r.pos, sizeof s.pos), std::memcpy(s.normal, r.normal, sizeof s.normal), std::memcpy(s.uv, r.uv, sizeof s.uv);
    cp::GamePairs(r.pairs, r.slot, r.file_w, r.node, s);
    b.raw.push_back(r), b.src.push_back(s);
  }
}

std::vector<float> MakePalette(uint32_t nodes) {
  std::vector<float> m(size_t(nodes) * 16, 0.f);
  for (uint32_t k = 0; k < nodes; ++k) {
    float* t = &m[size_t(k) * 16];
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c) t[4 * r + c] = Rand(-1.2f, 1.2f);
    for (int c = 0; c < 3; ++c) t[12 + c] = Rand(-600.f, 600.f);
    t[15] = 1.f;
  }
  return m;
}

struct ArmResult { int fails = 0; bool pose_wrong = false, census_wrong = false, validation = false; };

ArmResult RunArm(int plant) {
  g_fail = 0;
  ArmResult res;
  g_seed = 12345;
  cp::g_plant.store(plant);
  static const char* const kNames[] = {"real", "twin 1 (the palette rows packed as columns)", "twin 2 (the census counts past count + 1)", "twin 3 (our old renormalising rule)"};
  std::printf("---- arm: %s\n", plant >= 0 && plant <= 3 ? kNames[plant] : "?");
  RendererOptions options;
  options.validation = 1;
  options.validation_shader_accesses = true;
  options.counts = true;
  std::string error;
  std::unique_ptr<Renderer> renderer = Renderer::Create(options, error);
  if (!renderer) {
    std::printf("FAIL  the renderer did not start: %s\n", error.c_str());
    res.fails = 1;
    return res;
  }
  Renderer& r = *renderer;
  const uint64_t errors_before = r.validation_errors();
  Check(r.validation_active(), "the validation layer is loaded");
  {
    cp::Pass pass(r);
    Check(pass.Ready(), "the pose program is made on the shared compute layout (CreateComputeProgram)");
    // two classes: A = meshes 300 (2 pairs) / 7 (1 pair) / 129 (4 pairs), the model's order, one source run; B = 1000 (3 pairs)
    Body a, b;
    AddMesh(a, 300, 24, 2), AddMesh(a, 7, 24, 1), AddMesh(a, 129, 24, 4);
    AddMesh(b, 1000, 26, 3);
    const uint32_t src_a = pass.AddSource(a.src), src_b = pass.AddSource(b.src);
    Check(src_a == 0 && src_b == uint32_t(a.src.size()), "the classes' stored vertices share one source buffer, one after the other");
    std::vector<uint32_t> refs_a, refs_b;
    cp::RefsFrom(a.src, refs_a), cp::RefsFrom(b.src, refs_b);
    struct JobIn { bool cls_b; uint32_t count; int palette; };   // palette -1 = the stored pose
    // (the constants words: 1 head + per job 1 + 3 x nodes, nodes = min(count, the class's slots): 1 + 7 x 67 (22 nodes) + 16 (5) + 79 (30 -> B's 26 slots) + 1 (stored) = 566 > 512,
    //  so the last job goes to a second dispatch: its row base and posed offset start past the first block's)
    const JobIn in[10] = {{false, 22, 0}, {true, 22, 1}, {false, 5, 2}, {true, 30, 3}, {true, 22, 2}, {false, 22, 4}, {false, 22, 5}, {true, 22, 6}, {false, 0, -1}, {true, 22, 7}};
    std::vector<std::vector<float>> palettes;
    for (int k = 0; k < 8; ++k) palettes.push_back(MakePalette(k == 3 ? 30u : 22u));
    FrameBuilder fb;
    fb.Begin(1);
    pass.BeginFrame(fb.Epoch());
    uint32_t jobs[10], total = 0;
    for (int k = 0; k < 10; ++k) {
      const Body& body = in[k].cls_b ? b : a;
      const std::vector<uint32_t>& refs = in[k].cls_b ? refs_b : refs_a;
      const uint32_t slots = uint32_t(refs.size() - 1);
      const float* pal = in[k].palette >= 0 ? palettes[size_t(in[k].palette)].data() : nullptr;
      jobs[k] = pass.Add(in[k].cls_b ? src_b : src_a, uint32_t(body.src.size()), pal, pal ? std::min(in[k].count, slots) : 0u);   // (LiveCrowd's Impl::Pose: the rows a reference can reach)
      total += uint32_t(body.src.size());
    }
    const uint32_t made = pass.Record(fb);
    Check(made == 2, "10 poses (22-node palettes) fill more than one constants block: 2 dispatches");
    bool all_done = true;
    for (uint32_t j : jobs) all_done = all_done && pass.Done(j);
    Check(all_done && total <= kMaxRead, "every job is in a recorded dispatch");
    // the read-back draw
    ProgramDesc pd;
    pd.name = "test_crowd_pose_read";
    pd.vertex_spirv = kSpv_test_crowd_pose_read_vert, pd.vertex_bytes = sizeof(kSpv_test_crowd_pose_read_vert);
    pd.fragment_spirv = kSpv_test_crowd_pose_read_frag, pd.fragment_bytes = sizeof(kSpv_test_crowd_pose_read_frag);
    const uint16_t prog = r.AddProgram(pd);
    VertexLayoutDesc vl{};
    vl.attribute_count = 3;
    vl.attributes[0] = {0, 0, kR32G32B32, 0};
    vl.attributes[1] = {1, 0, kR32G32B32, 12};
    vl.attributes[2] = {2, 0, kR32G32, 24};
    vl.strides[0] = cp::kPosedBytes;
    const uint16_t layout = r.AddVertexLayout(vl);
    ImageDesc td;
    td.width = td.height = uint16_t(kSide), td.format = Format::RGBA8, td.usage = uint8_t(kUsageTarget | kUsageSampled);
    const ImageId target = r.CreateImage(td);
    std::vector<uint32_t> index(total);
    for (uint32_t i = 0; i < total; ++i) index[i] = i;
    const BufferId index_buf = r.CreateBuffer(index.size() * sizeof(uint32_t), index.data());
    TargetsOp t;
    t.color[0].image = target, t.color_count = 1;
    fb.SetTargets(t);
    ClearOp cl;
    cl.flags = kClearColor, cl.full = 1;
    fb.Clear(cl);
    DrawState ds{};
    ds.program = prog, ds.vertex_layout = layout, ds.topology = 0 /* POINT_LIST */, ds.depth_compare = 7 /* ALWAYS */;
    for (BlendState& bs : ds.blend) bs.write_mask = 0xF;
    DynamicState dy{};
    dy.viewport[2] = dy.viewport[3] = float(kSide), dy.viewport[5] = 1.0f;
    dy.scissor.width = dy.scissor.height = kSide;
    dy.stencil_compare_mask = dy.stencil_write_mask = 0xFF;
    DrawOp d{};
    d.state = fb.State(ds);
    d.dynamic = fb.Dynamic(dy);
    d.textures = fb.Textures(TextureSet{});
    d.vertex[0] = {pass.Posed(), 0};
    d.index = {index_buf, 0};
    d.index_32bit = 1;
    d.count = total, d.instances = 8;
    fb.Draw(d, 0);
    r.RenderFrame(fb.Finish());
    r.WaitIdle();
    Check(r.LastFrameCounts().total.dispatches == 2, "the renderer recorded the 2 dispatches");
    std::vector<uint8_t> px;
    uint32_t w = 0, h = 0;
    ImageRef ref;
    ref.image = target;
    const bool read = r.ReadImage(ref, px, w, h) && w == kSide && h == kSide;
    Check(read, "the read-back target is read");
    const auto got_at = [&](uint32_t vertex, int c) {
      uint32_t bits;
      std::memcpy(&bits, &px[(size_t(vertex) * 8 + size_t(c)) * 4], 4);
      float f;
      std::memcpy(&f, &bits, 4);
      return f;
    };
    // judge every posed float against the game's rule
    uint32_t exact_bad = 0, tol_bad = 0, census_bad = 0;
    double worst = 0;
    for (int k = 0; k < 10 && read; ++k) {
      const Body& body = in[k].cls_b ? b : a;
      const std::vector<uint32_t>& refs = in[k].cls_b ? refs_b : refs_a;
      const float* pal = in[k].palette >= 0 ? palettes[size_t(in[k].palette)].data() : nullptr;
      uint32_t ref_bad = 0;
      const uint32_t first = pass.First(jobs[k]);
      for (size_t i = 0; i < body.raw.size(); ++i) {
        float want[8], mag[8];
        ref_bad += GameRef(body.raw[i], pal, pal ? in[k].count : 0, want, mag);
        for (int c = 0; c < 8; ++c) {
          const float got = got_at(first + uint32_t(i), c), exp = want[c], scale = mag[c];
          if (scale == 0.f) {   // copied floats (uv, the stored pose) are the same bits; a posed float with no term is 0 by value (the GPU's sum of zero-weight terms may be -0.0)
            const bool empty_sum = pal && c < 6;
            exact_bad += (empty_sum ? !(got == exp) : std::memcmp(&got, &exp, 4) != 0) ? 1 : 0;
            continue;
          }
          const double err = std::fabs(double(got) - double(exp)), lim = 1e-5 * double(scale) + 1e-6;
          if (!(err <= lim)) ++tol_bad;
          if (err / lim > worst) worst = err / lim;
        }
      }
      const uint32_t gpu_bad = pal ? cp::BadRefs(refs, in[k].count) : 0u;
      census_bad += ref_bad != gpu_bad ? 1 : 0;
    }
    char line[260];
    std::snprintf(line, sizeof line, "every posed float of the 10 poses equals the game's rule: copied floats bit for bit (%u off), skinned floats within 1e-5 of their terms' scale (%u off, worst %.3g of the bound)", exact_bad, tol_bad, worst);
    Check(read && exact_bad == 0 && tol_bad == 0, line);
    // the 255-with-weight vertex (class A's first, job 0: palette 0, 22 nodes): 0.7 x (p M[3]), not renormalised to p M[3]
    bool shrink = read;
    if (read) {
      const RawVertex& v = a.raw[0];
      const float* m3 = palettes[0].data() + 3 * 16;
      for (int c = 0; c < 3; ++c) {
        const float full = v.pos[0] * m3[c] + v.pos[1] * m3[4 + c] + v.pos[2] * m3[8 + c] + m3[12 + c];
        shrink = shrink && std::fabs(double(got_at(pass.First(jobs[0]), c)) - 0.7 * double(full)) <= 1e-3 * (std::fabs(double(full)) + 1.0);
      }
    }
    Check(shrink, "a 2-pair vertex whose second slot byte is 255 (file weights 0.7 / 0.3) lands at 0.7 x (p M): the game's shrink toward the origin, nothing renormalised");
    res.pose_wrong = !read || exact_bad != 0 || tol_bad != 0 || !shrink;
    std::snprintf(line, sizeof line, "the census of references past the palette (BadRefs) equals the reference's count for every pose (%u differ)", census_bad);
    Check(census_bad == 0, line);
    res.census_wrong = census_bad != 0;
    r.DestroyBuffer(index_buf);
    r.DestroyImage(target);
  }
  r.WaitIdle();
  const uint64_t errors = r.validation_errors() - errors_before;
  res.validation = errors != 0;
  char vline[160];
  std::snprintf(vline, sizeof vline, "no validation error in this arm (core + synchronisation with shader accesses): %llu", static_cast<unsigned long long>(errors));
  Check(errors == 0, vline);
  cp::g_plant.store(0);
  res.fails = g_fail;
  std::printf("arm %d: %d fail\n", plant, g_fail);
  return res;
}

}  // namespace

int main(int argc, char** argv) {
  int only = -1;
  for (int i = 1; i + 1 < argc; ++i)
    if (std::string(argv[i]) == "--plant") only = std::atoi(argv[i + 1]);
  if (only >= 0) return RunArm(only).fails ? 1 : 0;
  const ArmResult real = RunArm(0);
  bool ok = real.fails == 0;
  std::printf("crowd_pose_unit: real arm %s\n", real.fails ? "FAILED" : "passed");
  const ArmResult t1 = RunArm(1);
  std::printf("crowd_pose_unit: twin 1 %s (by the posed floats)\n", t1.pose_wrong ? "caught" : "NOT CAUGHT");
  const ArmResult t2 = RunArm(2);
  std::printf("crowd_pose_unit: twin 2 %s (by the census)\n", t2.census_wrong ? "caught" : "NOT CAUGHT");
  const ArmResult t3 = RunArm(3);
  std::printf("crowd_pose_unit: twin 3 %s (by the posed floats)\n", t3.pose_wrong ? "caught" : "NOT CAUGHT");
  ok = ok && t1.pose_wrong && t2.census_wrong && t3.pose_wrong;
  std::printf(ok ? "ALL PASS\n" : "FAILED\n");
  return ok ? 0 : 1;
}
