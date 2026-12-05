// S112 RELEASEFULL unit (offline, no game files, 0 game runs): a released front-end model frees its CPU side too and its slot is reused by a later AddModel (oldest released
// first), so FrontEnd::models_ stops growing; the holders keyed by the id drop it at release (rf::ModelCache: the key at retire, the id's listeners at ReleaseRetired; ForgetKeys
// for an owner that releases its models itself, rf::c's arena sets).
//   model_slot_unit [--plant keep_cpu]   exit 0 = every check passed. The plant (g_plant_release_keeps_cpu: the old release, GPU only, the slot never reused) must exit 1.
// Linked with the rig's objects (build_rig.ps1 -> out\tools\model_slot_unit.exe): the REAL FrontEnd (a headless renderer) and the REAL rf::ModelCache (record_frame.cpp).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/renderer/renderer.h"
#include "../../src/renderer_scene/frame_hooks.h"
#include "../../src/renderer_scene/front_end.h"
#include "../../src/renderer_scene/record_frame.h"

namespace rdr_scene {
struct LiveMapsTestAccess {   // (as tools\scene\cs1b_unit.cpp: LiveMapsHook's friend, for the caster entries)
  static bool Measure(LiveMapsHook& h, const SceneFrame& f, uint32_t& n) { float c[3]; float r; return h.MeasureCasters(f, c, r, n); }
  static size_t Casters(const LiveMapsHook& h) { return h.casters_.size(); }
};
}  // namespace rdr_scene

using rdr_scene::FrontEnd;
static int g_fail = 0;
static void Check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++g_fail;
}

// One triangle with a 4x4 RGBA8 texture and one light set: a CPU side the release must free.
static assets::Model Tri(const char* label) {
  assets::Model m;
  m.label = label;
  assets::Texture t;
  t.name = "tri", t.format = assets::TexFormat::kR8G8B8A8, t.width = t.height = 4, t.mips = 1;
  t.data.assign(4 * 4 * 4, 0x11);
  m.textures.push_back(t);
  assets::Mesh me;
  me.part = "tri";
  me.vertices.resize(3);
  me.indices = {0, 1, 2};
  m.meshes.push_back(me);
  m.light_sets.resize(1);
  return m;
}

// A guest body that casts (cs1b_unit.cpp GuestBody: one skinned yCh_skin triangle, char_part) and a frame drawing it, for the caster-cache check.
static assets::Model GuestBody() {
  assets::Model m;
  m.label = "guest body";
  assets::Material mat;
  mat.shader = "yCh_skin";
  mat.char_part = true;
  m.materials.push_back(mat);
  assets::Mesh me;
  me.part = "body";
  me.material = 0;
  me.skinned = true;
  me.vertices.resize(3);
  for (int i = 0; i < 3; ++i) {
    assets::Vertex& v = me.vertices[size_t(i)];
    std::memset(&v, 0, sizeof v);
    v.pos[0] = float(i), v.pos[1] = float(i * 2), v.pos[2] = 0.5f * float(i);
    v.normal[1] = 1.f;
    v.color = 0xFFFFFFFFu;
    v.weights[0] = 1.f;
  }
  me.indices = {0, 1, 2};
  m.meshes.push_back(me);
  return m;
}

static rdr_scene::SceneFrame FrameOf(int model) {
  rdr_scene::SceneFrame f;
  f.viewer_space = false;
  f.bones.resize(1);
  std::memset(&f.bones[0], 0, sizeof(rdr_scene::Mat4));
  f.bones[0].m[0] = f.bones[0].m[5] = f.bones[0].m[10] = f.bones[0].m[15] = 1.f;
  rdr_scene::Object o;
  o.asset = uint32_t(model);
  o.flags = rdr_scene::kObjVisible | rdr_scene::kObjSkinned;
  std::memset(&o.world, 0, sizeof o.world);
  o.world.m[0] = o.world.m[5] = o.world.m[10] = o.world.m[15] = 1.f;
  o.bones_first = 0, o.bones_count = 1;
  f.objects.push_back(o);
  return f;
}

struct NoSource final : rdr_scene::rf::AssetSource {
  bool Load(const std::string&, const std::string&, uint32_t, assets::Model&, std::string& error) override {
    error = "unit: no files";
    return false;
  }
};

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::string(argv[i]) == "--plant" && std::string(argv[i + 1]) == "keep_cpu") rdr_scene::g_plant_release_keeps_cpu = true;
  std::string err;
  rdr::RendererOptions ro;
  auto renderer = rdr::Renderer::Create(ro, err);
  if (!renderer) { std::printf("FAIL renderer: %s\n", err.c_str()); return 1; }
  {
    FrontEnd fe(*renderer);
    std::vector<std::string> warn;
    const int a = fe.AddModel(Tri("a"), warn), b = fe.AddModel(Tri("b"), warn);
    Check(a >= 0 && b >= 0 && a != b && fe.model_slots() == 2, "two models: two slots");
    Check(fe.ModelLive(a) && fe.ModelHeldEntries(a) > 0, "a live model holds its CPU side");
    fe.ReleaseModel(a);
    Check(!fe.ModelLive(a), "released: not live");
    Check(fe.ModelHeldEntries(a) == 0, "released: the slot holds no CPU data (meshes, materials, placements, light sets, label, bind caches)");
    float lo[3] = {}, hi[3] = {};
    Check(!fe.ModelBounds(a, lo, hi) && fe.ModelNodeCount(a) == 0 && fe.ModelExtraTags(a).empty() && fe.ModelExtraInfoOf(a, 0) == nullptr && !fe.ModelHasPieceMesh(a, 0),
          "released: the readers that tested only non-null answer 'gone'");
    Check(fe.free_model_slots() == 1, "released: the slot is free");
    fe.ReleaseModel(a);
    Check(fe.free_model_slots() == 1, "a second release of the same id frees nothing twice");
    const int c = fe.AddModel(Tri("c"), warn);
    Check(c == a && fe.model_slots() == 2 && fe.free_model_slots() == 0, "AddModel reuses the free slot: models_ does not grow");
    Check(fe.ModelLive(c) && fe.ModelHeldEntries(c) > 0, "the reused slot holds the NEW model");
    fe.ReleaseModel(b), fe.ReleaseModel(c);
    const int d = fe.AddModel(Tri("d"), warn);
    Check(d == b, "the slot released first is reused first (a later release waits longest)");
    for (int i = 0; i < 200; ++i) {
      const int x = fe.AddModel(Tri("x"), warn);
      fe.ReleaseModel(x);
    }
    Check(fe.model_slots() == 2, "200 add / release cycles: still two slots (the Streak growth is gone)");

    // the ModelCache holders: a retired key is gone before its id can be reused, and ReleaseRetired tells the id's listeners (FrameHooks: the maps' caster caches)
    NoSource src;
    rdr_scene::rf::ModelCache cache(fe, src, true);
    std::vector<int> told;
    cache.SetOnRelease([&](int id) { told.push_back(id); });
    const int k1 = cache.Put("unit:one", Tri("k1"));
    cache.RetireOther("unit:one", "\x01");
    Check(cache.Find("unit:one") < 0 && fe.ModelLive(k1), "retired: the key is gone at once, the model waits for ReleaseRetired");
    cache.ReleaseRetired();
    Check(told.size() == 1 && told[0] == k1 && !fe.ModelLive(k1), "ReleaseRetired releases the model and tells the id's listeners");
    const int k2 = cache.Put("unit:two", Tri("k2"));
    Check(k2 == k1 && cache.Find("unit:two") == k2 && cache.Find("unit:one") < 0, "the reused id is reached only through its new key (a stale key is refused: Find < 0)");
    // ForgetKeys: an owner that releases its models itself (rf::c's arena sets, through TakeRetired) drops their keys; nothing is retired twice
    const int s1 = cache.Put("c:arena:1:00:slot1", Tri("s1"));
    cache.ForgetKeys("c:arena:1:00:");
    Check(cache.Find("c:arena:1:00:slot1") < 0 && cache.retired_pending() == 0 && fe.ModelLive(s1), "ForgetKeys: the key goes, the model stays the owner's to release (never retired twice)");
    // S112 RELEASEFULL review: the REAL wiring (FrameHooks -> ModelCache::SetOnRelease -> LiveMapsHook::ForgetAsset). A released guest's caster entry goes at the release itself, with no sweep
    // between: the sweep drops only an entry whose model the provider no longer holds, and once the id is reused a new CPU copy at the freed copy's address would pass CasterOf's pointer compare.
    {
      NoSource gsrc;
      rdr_scene::rf::ModelCache gcache(fe, gsrc, false);
      rdr_scene::FrameHooksOptions ho;
      ho.particles = false;
      rdr_scene::FrameHooks hooks(*renderer, gcache, ho);   // turns the casters' CPU copies on and wires the release (declared after the cache: destroyed first)
      const int g = gcache.PutGuest("guest|g1|", GuestBody(), rdr::kGrpWrestler);
      uint32_t n = 0;
      const bool measured = hooks.maps() && rdr_scene::LiveMapsTestAccess::Measure(*hooks.maps(), FrameOf(g), n);
      Check(g >= 0 && measured && n > 0 && rdr_scene::LiveMapsTestAccess::Casters(*hooks.maps()) == 1, "FrameHooks: the guest body's caster entry is made (the setup of the next check)");
      gcache.RetireOther("guest|g1|", "\x01");
      gcache.ReleaseRetired();
      Check(hooks.maps() && rdr_scene::LiveMapsTestAccess::Casters(*hooks.maps()) == 0,
            "FrameHooks: ReleaseRetired drops the id's caster entry at the release (LiveMapsHook::ForgetAsset), before any sweep and before the id can be reused");
    }
    fe.ReleaseModel(s1);
    cache.SetOnRelease(nullptr);
    fe.ReleaseModel(d), fe.ReleaseModel(k2);
    renderer->WaitIdle();
  }
  std::printf(g_fail ? "FAILED %d\n" : "ALL PASS\n", g_fail);
  return g_fail ? 1 : 0;
}
