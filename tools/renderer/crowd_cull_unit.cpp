// S112 CROWDCULL-GPU unit (offline, a headless GPU renderer, no game files): the crowd cull pass (src\renderer_scene\crowd_cull_pass.h + rdr_crowd_cull.comp) against the CPU
// list it replaces (rows_crowd_words.h crowd_words::ForEachDrawn, the game's block-draw / card-loop rule) on the same words. docs\research\s112\CROWDCULL_GPU.md.
// Built by tools\scene\build_rig.ps1 -> out\tools\crowd_cull_unit.exe.
//   crowd_cull_unit            the real arm, then each planted twin in a fresh renderer: exit 0 only when the real arm passes AND every twin is caught
//   crowd_cull_unit --plant N  that twin alone (exit 1 = caught)
// The frames: (A) three types (768 members = 6 chunks with the gate set; 1 member; 200 members with the gate 0) whose first members walk every flag top-bit combination x
// group word {0, 1, 2, 3, 7, 0xFFFFFFFF}, the rest random, plus noise in the low flag bits; (B) the same set with new words (the per-frame upload); (C) 20 types of a real
// arena's size (6,6xx members). Each bucket is read back by an INDIRECT draw from the pass's own record with the pass's rows as vertex binding 1 (the crowd's draw shape):
// every float of every instance lands bit for bit in an RGBA8 target. Judges per bucket: the rows drawn equal ForEachDrawn's members of the bucket, in its order, bit for bit;
// nothing drawn past them (the instance count); the validation layer silent (core + synchronisation with shader accesses).
// Planted twins (crowd_cull::g_plant, read by the shader): 1 = a group word above 2 drawn in bucket 2; 2 = the gate ignored; 3 = a chunk's members reversed; 4 = one member fewer;
// 5 = the CROWD DENSITY rank keyed on a word that changes every frame (not the member's identity).
// S112 review: the player's CROWD DENSITY in the pass (crowd_density.h MemberRank, stateless): frames A and B again at density 70 (the same set, new words: the reference keeps the
// members whose identity rank is below 70 in both, so a member's fate does not depend on the frame), A at density 0 (nothing drawn) and C at density 70.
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
#include "../../src/renderer/shaders/spv/test_crowd_cull_read_frag.h"
#include "../../src/renderer/shaders/spv/test_crowd_cull_read_vert.h"
#include "../../src/renderer_scene/crowd_cull_pass.h"
#include "../../src/renderer_scene/crowd_density.h"

using namespace rdr;
namespace cc = rdr_scene::crowd_cull;
using rdr_scene::CrowdClassWords;
using rdr_scene::CrowdSetRow;
using rdr_scene::SceneTables;

namespace {

constexpr uint32_t kW = 1024, kH = 512;   // the read-back target (test_crowd_cull_read.vert's 1024-wide rows)
constexpr uint16_t kR32G32 = 103, kR32G32B32A32 = 109;

int g_fail = 0;
void Check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++g_fail;
}

uint32_t g_seed = 777;
uint32_t Rand() {   // a fixed LCG: the same inputs every run (rotated: an LCG's low bits have short periods, and the words take `% 48` / `& 3` of it)
  g_seed = g_seed * 1664525u + 1013904223u;
  return (g_seed >> 16) | (g_seed << 16);
}

const uint32_t kTop[8] = {0u, 0x20000000u, 0x40000000u, 0x60000000u, 0x80000000u, 0xA0000000u, 0xC0000000u, 0xE0000000u};
const uint32_t kGroups[6] = {0u, 1u, 2u, 3u, 7u, 0xFFFFFFFFu};

// One type's words: the first 48 members walk the 8 x 6 combinations, the rest random; low flag bits are noise (the rule tests the top three only).
void Words(uint32_t count, std::vector<uint32_t>& fl, std::vector<uint32_t>& gr) {
  fl.resize(count), gr.resize(count);
  for (uint32_t k = 0; k < count; ++k) {
    const uint32_t c = k < 48 ? k : Rand() % 48;
    fl[k] = kTop[c % 8] | (Rand() & 0x1FFFFFFFu);
    gr[k] = (k >= 48 && (Rand() & 3u) != 0) ? Rand() % 3u : kGroups[c / 8];   // (mostly 0..2 past the walk, as the game's classifier writes)
  }
}

struct Spec { uint32_t type, count, gate; };

// Fills the tables: rows in type order, the pool (flags then groups per row), the set (12 floats a member, every float distinct).
void Fill(SceneTables& t, const std::vector<Spec>& specs, std::shared_ptr<std::vector<CrowdSetRow>>* keep_set) {
  t.crowd_words.clear(), t.crowd_word_pool.clear();
  uint32_t set_n = 0;
  for (const Spec& s : specs) set_n += s.count;
  if (keep_set && *keep_set) {
    t.crowd_set = *keep_set;
  } else {
    auto set = std::make_shared<std::vector<CrowdSetRow>>(set_n);
    for (uint32_t i = 0; i < set_n; ++i)
      for (int q = 0; q < 12; ++q) (*set)[i].c[q] = float(i) * 16.f + float(q) + 0.25f;
    t.crowd_set = set;
    if (keep_set) *keep_set = set;
  }
  uint32_t first = 0;
  for (const Spec& s : specs) {
    CrowdClassWords r;
    r.type = uint8_t(s.type), r.count = s.count, r.gate = s.gate, r.set_first = first, r.words_first = uint32_t(t.crowd_word_pool.size()), r.set_id = 5;
    std::vector<uint32_t> fl, gr;
    Words(s.count, fl, gr);
    t.crowd_word_pool.insert(t.crowd_word_pool.end(), fl.begin(), fl.end());
    t.crowd_word_pool.insert(t.crowd_word_pool.end(), gr.begin(), gr.end());
    t.crowd_words.push_back(r);
    first += s.count;
  }
}

struct ArmResult { int fails = 0; bool validation = false; };

ArmResult RunArm(int plant) {
  g_fail = 0, g_seed = 777;
  ArmResult res;
  cc::g_plant.store(plant);
  static const char* const kNames[] = {"real", "twin 1 (a group word above 2 drawn in bucket 2)", "twin 2 (the gate ignored)", "twin 3 (a chunk reversed)", "twin 4 (one member fewer)",
                                       "twin 5 (the density rank not the member's own)"};
  std::printf("---- arm: %s\n", plant >= 0 && plant <= 5 ? kNames[plant] : "?");
  RendererOptions options;
  options.validation = 1;
  options.validation_shader_accesses = true;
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
  ProgramDesc gd;
  gd.name = "test_crowd_cull_read";
  gd.vertex_spirv = kSpv_test_crowd_cull_read_vert, gd.vertex_bytes = sizeof(kSpv_test_crowd_cull_read_vert);
  gd.fragment_spirv = kSpv_test_crowd_cull_read_frag, gd.fragment_bytes = sizeof(kSpv_test_crowd_cull_read_frag);
  const uint16_t gprog = r.AddProgram(gd);
  VertexLayoutDesc vl{};
  vl.attribute_count = 4;
  vl.attributes[0] = {0, 0, kR32G32, 0};
  vl.attributes[1] = {1, 1, kR32G32B32A32, 0};
  vl.attributes[2] = {2, 1, kR32G32B32A32, 16};
  vl.attributes[3] = {3, 1, kR32G32B32A32, 32};
  vl.strides[0] = 8, vl.strides[1] = 48;
  vl.per_instance[1] = 1;
  const uint16_t layout = r.AddVertexLayout(vl);
  ImageDesc td;
  td.width = uint16_t(kW), td.height = uint16_t(kH), td.format = Format::RGBA8, td.usage = uint8_t(kUsageTarget | kUsageSampled);
  const ImageId target = r.CreateImage(td);
  uint16_t index[12];
  for (uint16_t i = 0; i < 12; ++i) index[i] = i;
  const BufferId index_buf = r.CreateBuffer(sizeof(index), index);
  Check(target != kNoImage && index_buf != kNoBuffer, "the read-back target and the index buffer are made");

  cc::Pass pass(r);
  Check(pass.Ready(), "the cull program is made on the shared compute layout");
  FrameBuilder fb;
  uint64_t tick = 0;
  std::shared_ptr<std::vector<CrowdSetRow>> set_ab;
  // One frame: Plan, the records (one 12-index "mesh" per bucket), the dispatch, then one indirect read-back draw per bucket into its own pixel range. Then the judges.
  const auto frame = [&](const SceneTables& t, const char* label, int density) {
    fb.Begin(++tick);
    const bool planned = pass.Plan(fb.Epoch(), t);
    const size_t nrows = t.crowd_words.size();
    std::vector<uint32_t> rec(nrows * cc::kBuckets, cc::kNone), base(nrows * cc::kBuckets, 0);
    std::vector<float> vb;
    uint32_t px = 0;
    const std::vector<uint32_t> ic = {12};
    for (size_t j = 0; j < nrows; ++j)
      for (uint32_t b = 0; b < cc::kBuckets; ++b) {
        rec[j * cc::kBuckets + b] = pass.AddRecords(uint32_t(j), b, ic);
        base[j * cc::kBuckets + b] = px;
        for (uint32_t f = 0; f < 12; ++f) vb.push_back(float(f)), vb.push_back(float(px));
        px += t.crowd_words[j].count * 12;
      }
    const bool recorded = planned && pass.Record(fb, density);
    char line[200];
    std::snprintf(line, sizeof line, "%s: the pass planned and recorded ONE dispatch (%zu rows)", label, nrows);
    Check(recorded, line);
    const BufferId vbuf = r.CreateBuffer(vb.size() * sizeof(float), vb.data());
    TargetsOp tg;
    tg.color[0].image = target, tg.color_count = 1;
    fb.SetTargets(tg);
    ClearOp cl;
    cl.flags = kClearColor, cl.full = 1;
    for (float& c : cl.color) c = 1.0f;   // 0xFF bytes: a pixel no instance wrote
    fb.Clear(cl);
    DrawState ds{};
    ds.program = gprog, ds.vertex_layout = layout, ds.topology = 0 /* POINT_LIST */, ds.depth_compare = 7 /* ALWAYS */;
    for (BlendState& bs : ds.blend) bs.write_mask = 0xF;
    DynamicState dy{};
    dy.viewport[2] = float(kW), dy.viewport[3] = float(kH), dy.viewport[5] = 1.0f;
    dy.scissor.width = kW, dy.scissor.height = kH;
    dy.stencil_compare_mask = dy.stencil_write_mask = 0xFF;
    for (size_t i = 0; i < rec.size(); ++i) {
      if (rec[i] == cc::kNone) continue;
      DrawOp d{};
      d.state = fb.State(ds);
      d.dynamic = fb.Dynamic(dy);
      d.textures = fb.Textures(TextureSet{});
      d.vertex[0] = {vbuf, uint32_t(i * 12 * 8)};
      d.vertex[1] = {pass.Rows(), pass.RowsOffset(uint32_t(i / cc::kBuckets), uint32_t(i % cc::kBuckets))};
      d.index = {index_buf, 0};
      d.count = 12, d.instances = 0;   // only the GPU's record draws
      d.indirect = {pass.Args(), pass.ArgsOffset(rec[i])};
      fb.Draw(d, 0);
    }
    r.RenderFrame(fb.Finish());
    r.WaitIdle();
    r.DestroyBuffer(vbuf);
    std::vector<uint8_t> img;
    uint32_t w = 0, h = 0;
    ImageRef ref;
    ref.image = target;
    if (!r.ReadImage(ref, img, w, h) || w != kW || h != kH) {
      Check(false, "the target is read back");
      return;
    }
    // the CPU list: ForEachDrawn per (row, bucket), in its order; below density 100 only the members whose identity rank is below it (crowd_density::Decide with MemberRank)
    std::vector<std::vector<uint32_t>> want(rec.size());
    uint32_t game_drawn = 0;
    size_t row_of[rdr_scene::kWordsTypes] = {};
    for (size_t j = 0; j < nrows; ++j) row_of[t.crowd_words[j].type] = j;
    rdr_scene::crowd_words::ForEachDrawn(nrows, [&](size_t j) {
      const CrowdClassWords& cw = t.crowd_words[j];
      return rdr_scene::crowd_words::TypeWords{cw.type, cw.count, cw.gate, t.crowd_word_pool.data() + cw.words_first, t.crowd_word_pool.data() + cw.words_first + cw.count};
    }, [&](uint32_t type, uint32_t k, uint32_t lod, bool card) {
      ++game_drawn;
      if (rdr_scene::crowd_density::Decide(card, false, false, density, [&]() { return rdr_scene::crowd_density::MemberRank(type, k); }) != rdr_scene::crowd_density::Figure::Drawn) return;
      const size_t j = row_of[type];
      want[j * cc::kBuckets + (card ? 3u : lod)].push_back(t.crowd_words[j].set_first + k);
    });
    uint32_t members = 0, buckets_bad = 0, first_bad = cc::kNone;
    for (size_t i = 0; i < rec.size(); ++i) {
      const uint32_t cap = t.crowd_words[i / cc::kBuckets].count;
      bool ok = rec[i] != cc::kNone;
      for (uint32_t m = 0; m < cap && ok; ++m)
        for (uint32_t f = 0; f < 12 && ok; ++f) {
          const size_t p = size_t(base[i]) + size_t(m) * 12 + f;
          uint32_t got;
          std::memcpy(&got, &img[p * 4], 4);
          uint32_t expect = 0xFFFFFFFFu;
          if (m < want[i].size()) std::memcpy(&expect, &(*t.crowd_set)[want[i][m]].c[f], 4);
          ok = got == expect;
        }
      members += uint32_t(want[i].size());
      if (!ok) {
        ++buckets_bad;
        if (first_bad == cc::kNone) first_bad = uint32_t(i);
      }
    }
    std::snprintf(line, sizeof line, "%s: every bucket draws exactly the CPU list's members, in its order, bit for bit (%u members in %zu buckets; %u wrong, first row %d bucket %d)", label, members, rec.size(),
                  buckets_bad, first_bad == cc::kNone ? -1 : int(first_bad / cc::kBuckets), first_bad == cc::kNone ? -1 : int(first_bad % cc::kBuckets));
    Check(buckets_bad == 0, line);
    if (density > 0 && density < 100) {   // the hash is not degenerate: about `density` percent of the game's drawn members are kept (a 10-point band)
      const double kept = game_drawn ? 100.0 * members / game_drawn : 0.0;
      std::snprintf(line, sizeof line, "%s: density %d keeps %.1f %% of the %u members the game draws (within 10 points)", label, density, kept, game_drawn);
      Check(game_drawn > 0 && kept > density - 10.0 && kept < density + 10.0, line);
    }
  };

  SceneTables a;
  Fill(a, {{0, 768, 1}, {5, 1, 1}, {19, 200, 0}}, &set_ab);
  frame(a, "A (every flag x group combination, 6 chunks)", 100);
  SceneTables b;
  Fill(b, {{0, 768, 1}, {5, 1, 1}, {19, 200, 0}}, &set_ab);   // the same set object, new words
  frame(b, "B (the same set, the next frame's words)", 100);
  frame(a, "A at CROWD DENSITY 70", 70);
  frame(b, "B at CROWD DENSITY 70 (the next frame: the same members' ranks)", 70);
  frame(a, "A at CROWD DENSITY 0 (nothing drawn)", 0);
  SceneTables c;
  std::vector<Spec> specs;
  const uint32_t counts[20] = {412, 380, 355, 301, 298, 377, 341, 330, 299, 360, 318, 333, 349, 322, 290, 305, 336, 310, 344, 327};
  for (uint32_t ty = 0; ty < 20; ++ty) specs.push_back({ty, counts[ty], ty % 3 ? 1u : 0u});
  Fill(c, specs, nullptr);
  frame(c, "C (20 types, an arena's size)", 100);
  frame(c, "C at CROWD DENSITY 70", 70);
  r.WaitIdle();
  const uint64_t errors = r.validation_errors() - errors_before;
  res.validation = errors != 0;
  char line[160];
  std::snprintf(line, sizeof line, "no validation error in this arm (core + synchronisation with shader accesses): %llu", static_cast<unsigned long long>(errors));
  Check(errors == 0, line);
  cc::g_plant.store(0);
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
  std::printf("crowd_cull_unit: real arm %s\n", real.fails ? "FAILED" : "passed");
  for (int twin = 1; twin <= 5; ++twin) {
    const ArmResult t = RunArm(twin);
    const bool caught = t.fails > 0;
    std::printf("crowd_cull_unit: twin %d %s\n", twin, caught ? "caught" : "NOT CAUGHT");
    ok &= caught;
  }
  std::printf(ok ? "ALL PASS\n" : "FAILED\n");
  return ok ? 0 : 1;
}
