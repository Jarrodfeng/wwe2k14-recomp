// S115 V2WRITER: the models family of the viewer's record (scene_writer.h): arena, props, wrestlers with their attires and pose. Moved here from
// scene_record_out.cpp (S101 lane 14, S106 C4W), which now writes through SceneWriter::Fill.
// S115 V2ROWS (docs\research\s115\V2ROWS.md): written as the GAME writes its rows, in the game's space (the record's source is Live): the arena as its
// stage-slot set and crowd through the game's own writers (writer_arena.cpp WriteArena), each wrestler as "actor:slot:N" with its palette in world
// space under an identity world (wrestler_contrib.cpp EmitItems' form) and its scale in section 68, a prop as before ("prop:N", its world in game space).
#include <cstdio>
#include <cstring>
#include <set>

#include "scene_writer.h"
#include "../../renderer_scene/bone_tag_rows.h"   // S106 C4W: BoneTag, kBoneTagLayout
#include "../../renderer_scene/rows_snapshot.h"   // S115 V2ROWS: BodyScaleRow, kSceneSnapshot (section 68)

namespace view {
namespace {

using RecMat = rdr_scene::Mat4;   // the record's matrix (view::Mat4, camera.h, is the viewer's own type of the same name)

// The engine-object key of a viewer wrestler (the record's engine-object column and its section 68 row): a key of the viewer's own, no game object.
constexpr uint32_t kViewerBodyKey = 0x00010000u;

// p * a * b (row vectors).
RecMat Mul(const RecMat& a, const RecMat& b) {
  RecMat r{};
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) {
      float s = 0.f;
      for (int k = 0; k < 4; ++k) s += a.m[i * 4 + k] * b.m[k * 4 + j];
      r.m[i * 4 + j] = s;
    }
  return r;
}

// The viewer's space to the game's: X -> S X S, S = diag(1, -1, 1, 1) (SCENE_RECORD.md "One space rule for Live records"; record_frame.cpp BuildFrame takes it back).
RecMat ToGame(const RecMat& m) {
  RecMat o = m;
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c)
      if ((r == 1) != (c == 1)) o.m[r * 4 + c] = -m.m[r * 4 + c];
  return o;
}

// The model's place in the viewer's space: turned about Y (x' = x cos + z sin, z' = -x sin + z cos), then moved by its offset (view::Renderer::SetTransform).
RecMat PlaceOf(const GpuModel& gm) {
  RecMat w{};
  w.m[0] = gm.rot_cos, w.m[2] = -gm.rot_sin, w.m[5] = 1.f, w.m[8] = gm.rot_sin, w.m[10] = gm.rot_cos, w.m[15] = 1.f;
  w.m[12] = gm.offset[0], w.m[13] = gm.offset[1], w.m[14] = gm.offset[2];
  return w;
}

// "slot:N" (the actor name viewer_main.cpp DoLoad gives a wrestler loaded with {"slot":N}: the game's character slot) -> N; anything else -1.
int SlotOfActor(const std::string& actor) {
  int n = -1;
  char tail = 0;
  return actor.rfind("slot:", 0) == 0 && std::sscanf(actor.c_str() + 5, "%d%c", &n, &tail) == 1 && n >= 0 ? n : -1;
}

// One AssetRef per distinct asset.
uint32_t AssetIndex(rdr_scene::SceneTables& t, const ModelAsset& p) {
  rdr_scene::AssetRef ar;
  ar.kind = uint8_t(p.kind);
  ar.pac = t.AddString(p.pac);
  ar.entry = t.AddString(p.entry);
  ar.variant = p.variant;
  for (size_t k = 0; k < t.assets.size(); ++k)
    if (t.assets[k].kind == ar.kind && t.assets[k].pac == ar.pac && t.assets[k].entry == ar.entry && t.assets[k].variant == ar.variant) return uint32_t(k);
  t.assets.push_back(ar);
  return uint32_t(t.assets.size() - 1);
}

}  // namespace

ModelAsset AssetOfLabel(const std::string& label) {
  ModelAsset p;
  std::string rest = label;
  if (rest.rfind("actor ", 0) == 0) {
    const size_t sp = rest.find(' ', 6);
    if (sp == std::string::npos) return p;
    p.actor = rest.substr(6, sp - 6);
    rest = rest.substr(sp + 1);
  }
  // A created arena (loader_seam_game.cpp LoadCreated): "'NAME' (arena N)".
  if (!rest.empty() && rest[0] == '\'') {
    const size_t open = rest.rfind(" (arena ");
    if (open != std::string::npos) rest = rest.substr(open + 2);
  }
  int a = 0, b = 0;
  char buf[160];
  if (std::sscanf(rest.c_str(), "arena %d", &a) == 1) {
    std::snprintf(buf, sizeof buf, "pac\\bg\\bg%02d.pac", a);
    p.pac = buf, p.arena = a, p.ok = true;
  } else if (std::sscanf(rest.c_str(), "wrestler %d attire %d", &a, &b) == 2) {
    std::snprintf(buf, sizeof buf, "pac\\ch\\ch%03d.pac", a);
    p.pac = buf, p.entry = "attire", p.variant = uint32_t(b), p.wrestler = a, p.ok = true;
  } else if (std::sscanf(rest.c_str(), "prop %d", &a) == 1) {
    p.pac = "pac\\evt\\evtobj.pac", p.entry = std::to_string(a), p.id = "prop:" + std::to_string(a), p.ok = true;
  }
  return p;
}

uint32_t WriteModels(const Scene& s, rdr_scene::SceneTables& t) {
  using rdr_scene::Object; using rdr_scene::kObjSkinned;
  uint32_t skipped = 0;
  const std::vector<GpuModel>& models = *s.models;
  std::vector<ModelAsset> what(models.size());
  std::set<int> taken;   // the wrestlers' character slots: the ones the viewer was told first; the others take the free slots in load order
  for (size_t i = 0; i < models.size(); ++i) {
    what[i] = AssetOfLabel(models[i].label);
    if (what[i].ok && what[i].wrestler >= 0 && SlotOfActor(what[i].actor) >= 0) taken.insert(SlotOfActor(what[i].actor));
  }
  int next_slot = 0;
  for (size_t i = 0; i < models.size(); ++i) {
    const GpuModel& gm = models[i];
    const ModelAsset& p = what[i];
    if (!p.ok) { ++skipped; continue; }
    if (p.arena >= 0) {   // the arena: its stage-slot set, light sets, screens and crowd, by the game's own writers (writer_arena.cpp)
      if (!WriteArena(gm, p.arena, t)) ++skipped;
      continue;
    }
    Object o;
    o.asset = AssetIndex(t, p);
    o.klass = rdr_adapter::DrawClass::ModelPart;
    const RecMat place = PlaceOf(gm);
    if (p.wrestler < 0) {   // a prop: its object at its place (game space)
      o.id = t.AddString(p.id);
      o.world = ToGame(place);
      t.objects.push_back(o);
      continue;
    }
    int slot = SlotOfActor(p.actor);
    if (slot < 0) {
      while (taken.count(next_slot)) ++next_slot;
      slot = next_slot;
      taken.insert(slot);
    }
    o.id = t.AddString("actor:slot:" + std::to_string(slot));
    // The pose: the viewer's skin palette (one matrix per skeleton node, view::Renderer::SetSkin) times the model's place = the WORLD-space palette under
    // an identity world, as the game writes a body (wrestler_contrib.cpp EmitItems: the root matrix is folded into the palette).
    if (gm.has_bones && !gm.skin_cpu.empty()) {
      o.flags |= kObjSkinned;
      o.world = rdr_scene::IdentityMat4();
      o.bones_first = uint32_t(t.bones.size());
      o.bones_count = uint32_t(gm.skin_cpu.size());
      for (const assets::Matrix& b : gm.skin_cpu) {
        RecMat bm{};
        std::memcpy(bm.m, b.data(), sizeof bm.m);
        t.bones.push_back(ToGame(Mul(bm, place)));
      }
      // S106 C4W: one tag per piece-added (spring-hair) row, ascending, as the live writer does (wrestler_contrib.cpp): without them PlanPalette refuses the palette and the wrestler is a hole.
      // Only when the palette is exactly body rows + the model's extras; otherwise no tags (fail closed, as before).
      if (gm.main_bones && gm.skin_cpu.size() == size_t(gm.main_bones) + gm.extra_tags.size()) {
        for (size_t e = 0; e < gm.extra_tags.size(); ++e) {
          const auto& tg = gm.extra_tags[e];
          t.bone_tags.push_back(rdr_scene::BoneTag{rdr_scene::kBoneTagLayout, o.bones_first + gm.main_bones + uint32_t(e), tg[0], tg[1], tg[2]});
        }
      }
    } else {
      o.world = ToGame(place);   // no palette set: the bind pose at its place (the game always writes a palette; the viewer poses every wrestler it shows)
    }
    // The scale the body is drawn with: the viewer draws the file's size (1), told the way a saved game snapshot tells it (section 68 by engine object,
    // rows_snapshot.h; rf_wrestlers.cpp ApplyWrestlers reads it when the process knows no scale). The game's own per-character scale is not in the viewer's files.
    const uint32_t key = kViewerBodyKey + uint32_t(slot);
    t.engine_objects.resize(t.objects.size(), 0u);
    t.objects.push_back(o);
    t.engine_objects.push_back(key);
    rdr_scene::BodyScaleRow row;
    row.object = key;
    row.scale = 1.f;
    t.body_scales.push_back(row);
    t.header.flags |= rdr_scene::kSceneSnapshot;
  }
  return skipped;
}

}  // namespace view
