// S115 V3LIGHTPOST (docs\research\s115\V3LIGHTPOST.md; VIEWRDR lane V3): the LIGHT family of the viewer's record (scene_writer.h), each row as the game's record path reads it.
//  * kScLights (2): the arena's light sets under their GAME ids are written by the game's own arena writer (S115 V2ROWS: writer_arena.cpp WriteArena -> ArenaContributor::Emit, from
//    GpuModel::lights as the entrance rig rewrites them). The look switches that change a set ride THOSE rows by id (LookOnArenaRows, S115 V3LIGHTPOST review): the lighting director's edit
//    of a set, and the A/B override on every arena set (the arena's meshes have no per-mesh row in the slot form; the wrestlers are lit by their light states, below). The slots' appliers take
//    them by id (rf_c_core.cpp LightsFor); a body takes set 10 as its base (rf_wrestlers.cpp LightSetsById / default_id) and its light state over it.
//  * kScModelLights (38): per model asset that the record names as a whole model (today's viewer form: the whole arena, props, wrestlers), its sets this frame and the set of each source mesh,
//    with the A/B override (view::Renderer::SetLightOverride) on every non-wrestler mesh. Read for ANY asset by the props applier (rf_props.cpp ApplyProps / FromRows) into the front end's
//    ModelLights (front_end.cpp: a mesh takes sets[mesh_set[src]]): the table renderer_rdr.cpp handed the front end by hand, now a row.
//  * kScLightStates + kScLightRefs of a wrestler (S115 V3WLIGHT, docs\research\s115\V3WLIGHT.md): the GAME's form. The game's writer leaves the body's set unknown (Object::light_set
//    stays 0xFFFFFFFF) and its draw node lights the body with the character's own light object, which the record carries as a light STATE joined to the body by a REF (the latch's form:
//    renderer_scene\wrestler_light_latch.h wlight::Apply, kLsSynthetic). rf_wrestlers.cpp ApplyWrestlers takes the state over the set-10 base whole: directions, colours with their lobe
//    weights (the colour's w: a light ROW has none, so a set by id lights the skin with weight 0), the key light, sky / ground, the cube falloffs. The block is the light AS THE VIEWER DRAWS IT
//    (GpuModel::lights: the match light and the rig already turned to the camera, key included): world space, as the game's state is (the drawer does not turn a state's key).
//  * kScStageLook (45) kSlEntrance: the entrance look (view::Renderer::EntranceLook): the ring / prop / yBG classes take their light-map variant (record_frame.cpp BuildFrame -> stage_look.h
//    Entrance), as the game's entrance rig makes them.
// An object finds its model by its asset's name (pac | entry | variant = AssetKey of the model's label), never by its place in the table, so the rows hold for the game's row form too (the arena as
// "arena:slot:K" slot objects, wrestlers as "actor:slot:N": the VIEWRDR V2ROWS lane): there the slots take the kScLights rows by id and only the per-mesh rows of a whole model have no object.
#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <string>

#include "scene_writer.h"
#include "../../renderer_scene/rows_stage_fx.h"
#include "../../scene_live/arena_contrib.h"   // kLightPadFollowKnown (a light row's camera-attached word)
#include "../../renderer_scene/rows_stage_look.h"
#include "../../renderer_scene/rows_lights.h"
#include "../../renderer_scene/wrestler_light_latch.h"   // wlight::ActorSlot, wlight::RefFrameOfRecord (the latch's own join and frame rule)

namespace view {
namespace {

// Set k of model gm as the viewer draws it (renderer.cpp MakeDrawCB): the lighting director's edit of its id when it has one; the default rig (the last set) is never edited.
const assets::LightSet& EditedSet(const GpuModel& gm, size_t k, const Look& lk) {
  const assets::LightSet& ls = gm.lights[k];
  if (lk.set_edits && !lk.set_edits->empty() && k + 1 < gm.lights.size()) {
    const int eid = ls.edit_id == -2 ? ls.id : ls.edit_id;
    const auto ed = eid >= 0 ? lk.set_edits->find(eid) : lk.set_edits->end();
    if (ed != lk.set_edits->end()) return ed->second;
  }
  return ls;
}

bool WrestlerMesh(const GpuModel& gm, const GpuMesh& me) { return me.material >= 0 && size_t(me.material) < gm.materials.size() && gm.materials[size_t(me.material)].wrestler; }

void PushSet(rdr_scene::SceneTables& t, uint32_t asset, int32_t id, const assets::LightSet& ls) {
  rdr_scene::ModelLightRow r;
  r.kind = rdr_scene::kMlSet;
  r.asset = asset;
  r.set = id;
  r.flags = ls.has_pcol ? 1u : 0u;
  std::memcpy(r.dir, ls.dir, sizeof r.dir), std::memcpy(r.col, ls.col, sizeof r.col);
  std::memcpy(r.sky, ls.sky, sizeof r.sky), std::memcpy(r.ground, ls.ground, sizeof r.ground);
  std::memcpy(r.fall, ls.fall, sizeof r.fall), std::memcpy(r.wt, ls.wt, sizeof r.wt);
  std::memcpy(r.hl_dir, ls.hl_dir, sizeof r.hl_dir), std::memcpy(r.hl_col, ls.hl_col, sizeof r.hl_col);
  std::memcpy(r.pcol, ls.pcol, sizeof r.pcol);
  t.model_lights.push_back(r);
}

// One light state + its ref for the body `object` (the record's engine-object key), as the latch writes a character's light object (wlight::Apply): the block in LightState::light's
// order (rows_lights.h: kLsDir directions, kLsCol colours with the lobe weight as w, kLsBlockA / kLsBlockB sky / ground, kLsFall the cube falloffs), the ref at the record's draw-half frame
// (wlight::RefFrameOfRecord: the stamp rf_wrestlers.cpp lights by, shadow_fit_record.h WrestlerLightStamp). kLsSynthetic: no shadow fields (the shadow readers skip it, as the latch's).
void PushState(rdr_scene::SceneTables& t, uint32_t object, const assets::LightSet& ls) {
  using namespace rdr_scene;
  LightState s = {};
  for (int k = 0; k < 4; ++k) {
    std::memcpy(&s.light[kLsDir + 4 * k], ls.dir[k], sizeof ls.dir[k]);
    std::memcpy(&s.light[kLsCol + 4 * k], ls.col[k], sizeof ls.col[k]);
    s.light[kLsCol + 4 * k + 3] = ls.wt[k];
    s.light[kLsFall + k] = ls.fall[k];
  }
  std::memcpy(&s.light[kLsDir + 16], ls.hl_dir, sizeof ls.hl_dir);
  std::memcpy(&s.light[kLsCol + 16], ls.hl_col, sizeof ls.hl_col);
  std::memcpy(&s.light[kLsBlockA], ls.sky, sizeof ls.sky);
  std::memcpy(&s.light[kLsBlockB], ls.ground, sizeof ls.ground);
  s.flags = kLsSynthetic;
  LightRef r;
  r.object = object, r.ordinal = 0, r.state = uint32_t(t.light_states.size()), r.frame = wlight::RefFrameOfRecord(t);
  t.light_states.push_back(s);
  t.light_refs.push_back(r);
}

// The arena's light rows Emit wrote (by set id) take the look switches that change a set: the director's edit of the set, or the override (held as the viewer draws it: no camera turn,
// so its directional rows say "camera-attached: known, off"). A set no switch changes keeps Emit's rows as they are.
void LookOnArenaRows(const GpuModel& gm, const Look& lk, rdr_scene::SceneTables& t) {
  using rdr_scene::LightKind;
  const bool over = lk.override_set != nullptr;
  for (size_t k = 0; k + 1 < gm.lights.size(); ++k) {   // (not the default rig, the last)
    if (gm.lights[k].id < 0) continue;
    const assets::LightSet& ed = EditedSet(gm, k, lk);
    if (!over && &ed == &gm.lights[k]) continue;
    const assets::LightSet& v = over ? *lk.override_set : ed;
    for (rdr_scene::Light& l : t.lights) {
      if (l.set != uint32_t(gm.lights[k].id)) continue;
      if (l.kind == uint8_t(LightKind::Directional) && l.slot < 4) {
        std::memcpy(l.dir_or_pos, v.dir[l.slot], sizeof l.dir_or_pos), std::memcpy(l.color, v.col[l.slot], sizeof l.color);
        if (over) l.pad = rdr_scene::live::arena::kLightPadFollowKnown;
      } else if (l.kind == uint8_t(LightKind::Directional) && l.slot == 4) {
        std::memcpy(l.dir_or_pos, v.hl_dir, sizeof l.dir_or_pos), std::memcpy(l.color, v.hl_col, sizeof l.color);
      } else if (l.kind == uint8_t(LightKind::Ambient) && (l.slot == 5 || l.slot == 6)) {
        std::memcpy(l.color, l.slot == 5 ? v.sky : v.ground, sizeof l.color);
      }
    }
  }
}

}  // namespace

void WriteLights(const Scene& s, rdr_scene::SceneTables& t) {
  if (s.look.entrance) {
    rdr_scene::StageLookRow r;
    r.kind = rdr_scene::kSlEntrance;
    r.flags = rdr_scene::kSlfEntrance;
    t.stage_look.push_back(r);
  }
  if (!s.models) return;
  const Look& lk = s.look;
  std::map<std::string, const GpuModel*> by_key;   // the record's asset name -> the model the viewer holds under it (the first)
  for (const GpuModel& gm : *s.models) {
    const ModelAsset a = AssetOfLabel(gm.label);
    if (!a.ok) continue;
    by_key.emplace(AssetKey(a.pac, a.entry, a.variant), &gm);
    if (a.arena >= 0) LookOnArenaRows(gm, lk, t);   // the arena's sets are Emit's rows (S115 V2ROWS); the look switches ride them by id
  }
  std::set<uint32_t> done;   // the front end keys a model's sets by asset: one table per asset
  for (size_t oi = 0; oi < t.objects.size(); ++oi) {
    rdr_scene::Object& o = t.objects[oi];
    if (o.asset >= t.assets.size()) continue;
    const rdr_scene::AssetRef& ar = t.assets[o.asset];
    const auto it = by_key.find(AssetKey(std::string(t.Str(ar.pac)), std::string(t.Str(ar.entry)), ar.variant));
    if (it == by_key.end()) continue;   // an object the viewer holds no whole model for (a slot of the game's row form): its lights are the kScLights rows by id
    const GpuModel& gm = *it->second;
    if (gm.lights.empty()) continue;
    if (done.insert(o.asset).second) {
      const size_t n = gm.lights.size();
      for (size_t k = 0; k < n; ++k) PushSet(t, o.asset, gm.lights[k].id, EditedSet(gm, k, lk));
      const bool over = lk.override_set != nullptr;
      if (over) PushSet(t, o.asset, lk.override_set->id, *lk.override_set);   // index n
      for (size_t i = 0; i < gm.meshes.size() && i <= 0xFFFF; ++i) {   // (ModelLightRow::mesh is 16 bits)
        const GpuMesh& me = gm.meshes[i];
        rdr_scene::ModelLightRow r;
        r.kind = rdr_scene::kMlMesh;
        r.asset = o.asset;
        r.mesh = uint16_t(i);   // (GpuModel::meshes is in the front end's source-mesh order: renderer_rdr.cpp's ModelLights::mesh_set rule)
        r.set = over && !WrestlerMesh(gm, me) ? int32_t(n) : int32_t(std::clamp(me.light, 0, int(n) - 1));
        t.model_lights.push_back(r);
      }
    }
    // The body's light (head of this file): its set stays unknown; one light state + ref from the set its wrestler meshes are drawn with (edits applied), for an "actor:slot:N" body
    // with an engine object (the latch's own join, wlight::ActorSlot).
    uint32_t slot = 0;
    if (gm.has_wrestler && oi < t.engine_objects.size() && t.engine_objects[oi] && rdr_scene::wlight::ActorSlot(t.Str(o.id), slot)) {
      for (const GpuMesh& me : gm.meshes) {
        if (!WrestlerMesh(gm, me)) continue;
        PushState(t, t.engine_objects[oi], EditedSet(gm, size_t(std::clamp(me.light, 0, int(gm.lights.size()) - 1)), lk));
        break;
      }
    }
  }
}

}  // namespace view
