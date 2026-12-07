// S115 V2ROWS (docs\research\s115\V2ROWS.md): the arena family of the viewer's record, written by the GAME's own writers from the viewer's files.
//  - The stage-slot set and its light sets: the arena contributor (src\scene_live\arena_contrib.cpp ArenaContributor::Emit: "arena:slot:K" objects,
//    their ":r" / ":y" twins, the light sets, the stage screens) fed the snapshot tools\scene\arena_rec.cpp builds from the files (arena_apply.h
//    SnapshotFromParts: the "slot K" parts the viewer's model holds, the slot text of the arena pac's entry 50001, the model's evaluated light sets), under
//    the look the viewer loaded (asset_load_impl.h LoadArena: a staged wrestler, stage_media::Cfg().wrestler >= 0, is the entrance look, else the match look).
//  - The crowd: the crowd contributor (src\scene_live\crowd_contrib.cpp Contributor::Emit) fed the way the game's crowd hooks feed it (SetPalette,
//    BeginDraw, NoteMember, EndDraw), the members and the person types' pose from the files (assets::crowd_body, as tools\scene\crowd_make.cpp does).
//    Without these rows the arena set shows no crowd: the drawer keeps the crowd's meshes out of the arena's families (rf_c_core.cpp PartOf, src_kind 3).
//    Written only when the viewer's arena model holds crowd meshes (the viewer's own crowd switch decides, as before).
// Both contributors are process singletons; the viewer runs no game, so this writer is their one feeder in the viewer's process.
#include "stb_image.h"   // (declarations only: pac.h's zlib; the implementation is the seam's)

#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "loader_seam.h"   // ViewerReadFile, ViewerGameFiles
#include "scene_writer.h"
#include "../asset_load.h"     // load_detail::CrowdPose / CrowdAct / CrowdFrame: the crowd pose the viewer loads its arena with
#include "../crowd_body.h"
#include "../model_create_scale.h"   // kCrowdCreateScale: the crowd's model-create x 10
#include "../pac.h"
#include "../stage_media.h"
#include "../../launcher/disc_image.h"   // launcher::GameFiles::root
#include "../../scene_live/arena_apply.h"
#include "../../scene_live/arena_contrib.h"
#include "../../scene_live/crowd_contrib.h"

namespace view {
namespace {

namespace ar = rdr_scene::live::arena;
namespace crowd = rdr_scene::live::crowd;

std::mutex g_mu;   // the caches below and the two contributors' feed (Fill runs on the own backend's draw and on the `record` command)

// The slot text (pac entry 50001) of an arena, read once per arena. "" when the pac has none or cannot be read (a created arena's id names no
// bgNN.pac; the test seam): every slot is then written with no text row (light set unknown), as Emit does for a slot the text does not list.
const std::string& SlotText(int arena) {
  static std::map<int, std::string> cache;
  const auto it = cache.find(arena);
  if (it != cache.end()) return it->second;
  std::string text;
  char rel[64];
  std::snprintf(rel, sizeof rel, "pac\\bg\\bg%02d.pac", arena);
  std::vector<uint8_t> raw;
  std::string err;
  assets::pac::Pac pc;
  if (ViewerReadFile(rel, raw, err) && assets::pac::OpenBytes(std::move(raw), rel, pc, err) && !pc.pachs.empty()) {
    const assets::Bytes b = assets::pac::Get(pc.bytes, pc.pachs[0], 50001);
    text.assign(reinterpret_cast<const char*>(b.data()), b.size());
  }
  return cache[arena] = std::move(text);
}

// The look the viewer loaded its arena under (the e / g slots it kept): the same rule as the loader's.
ar::Look ViewerLook() { return assets::stage_media::Cfg().wrestler >= 0 ? ar::Look::Entrance : ar::Look::Match; }

// The crowd from the files, read once per (arena, pose), in the GAME's form (game space):
//  - the members: assets::crowd_body::Members gives the viewer's placement, whose linear part carries the crowd's model-create x 10 (asset_load_impl.h AddCrowd
//    `sc` = kCrowdCreateScale x the person's lerp). The game's member matrix carries the person's scale only (AddCrowd's note, S111 CROWDVAR [C]: the 10 is
//    not in the member matrix), so rows 0-2 are divided by kCrowdCreateScale here;
//  - each person type's palette: crowd_body::Palettes gives skin matrices of the 1/10 rig (inverse bind x pose, the stored vertices). The drawer multiplies
//    the stored vertices by kCrowdCreateScale before the palette (live_crowd.cpp kBodyScale, as the game's skin loop reads the x 10 model copy: crowd_live.md
//    lane 36), so the game's palette for the same posed person is that skin with its translation row times kCrowdCreateScale (rotation unchanged):
//    (10 v) x P x W = v x skin x (10 W) for P = skin with t x 10. The viewer's stored pose = every node at its bind (the identity skin).
struct CrowdFiles {
  int arena = -1, mode = -1, act = 0, frame = 0;
  std::vector<assets::crowd_body::Member> members;
  std::vector<std::vector<float>> palettes;   // per person type: nodes * 16 floats; empty = the type is not posed
  std::string error;
};

const CrowdFiles& CrowdOf(int arena) {
  static CrowdFiles c;
  const int mode = int(assets::load_detail::CrowdPose()), act = assets::load_detail::CrowdAct(), frame = assets::load_detail::CrowdFrame();
  if (c.arena == arena && c.mode == mode && c.act == act && c.frame == frame) return c;
  c = CrowdFiles();
  c.arena = arena, c.mode = mode, c.act = act, c.frame = frame;
  launcher::GameFiles* gf = ViewerGameFiles();
  if (!gf) {
    c.error = "no game files";
    return c;
  }
  const std::u8string u = gf->root().u8string();
  if (!assets::crowd_body::Init(std::string(u.begin(), u.end()))) {
    c.error = "crowd_body: no game files";
    return c;
  }
  std::vector<std::vector<assets::Matrix>> pal;
  if (!assets::crowd_body::Members(arena, c.members, c.error) || !assets::crowd_body::Palettes(arena, act, frame, pal, c.error)) {
    c.members.clear();
    return c;
  }
  const bool stored = assets::load_detail::CrowdPose() == assets::load_detail::CrowdPoseMode::kStored;
  c.palettes.assign(pal.size(), {});
  for (size_t type = 0; type < pal.size(); ++type) {
    std::vector<float>& f = c.palettes[type];
    f.resize(pal[type].size() * 16);
    for (size_t i = 0; i < pal[type].size(); ++i)
      for (size_t k = 0; k < 16; ++k) f[i * 16 + k] = stored ? (k % 5 == 0 ? 1.f : 0.f) : pal[type][i][k] * (k >= 12 && k < 15 ? assets::create_scale::kCrowdCreateScale : 1.f);
  }
  return c;
}

// The crowd's rows: every member the arena seats, as the hooks note a drawn member (the stands as block members, the seated floor people as floor
// members, each type's own index), LOD 0 and no cards (the viewer draws every person as a body; the game's LOD / card choice by distance is its run time).
void WriteCrowd(int arena, const rdr_scene::live::FrameInfo& fi, rdr_scene::SceneTables& t) {
  static int last_arena = -2;
  const CrowdFiles& cf = CrowdOf(arena);
  if (cf.members.empty()) return;
  crowd::Contributor& cc = crowd::The();
  if (last_arena != arena) {
    cc.SetArena(arena);       // (drops another arena's snapshot, as the arena hook's call does)
    cc.SetPoseObjects(true);  // the live writer's setting (register_contributors.cpp): each type's LOD 0 palette is always in the record
    last_arena = arena;
  }
  for (uint32_t type = 0; type < cf.palettes.size(); ++type)
    if (!cf.palettes[type].empty()) cc.SetPalette(0, type, 0, cf.palettes[type].data(), uint32_t(cf.palettes[type].size() / 16));
  cc.BeginDraw(0);
  uint32_t stands[20] = {}, floor[20] = {};
  for (const assets::crowd_body::Member& m : cf.members) {
    if (m.type < 0 || m.type >= 20) continue;
    crowd::MemberObs o;
    o.block = uint32_t(m.type);
    o.lod = 0;
    o.floor = !m.stands;
    o.index = m.stands ? stands[m.type]++ : floor[m.type]++;
    for (int r = 0; r < 3; ++r)   // the draw's constants c76-c78: row r = column r of the member's matrix (its rows 0-2 without the create x 10: CrowdOf)
      for (int k = 0; k < 4; ++k) o.c[r * 4 + k] = m.file_world[size_t(k * 4 + r)] / (k < 3 ? assets::create_scale::kCrowdCreateScale : 1.f);
    cc.NoteMember(o);
  }
  cc.EndDraw();
  rdr_scene::live::Counters c;
  cc.Emit(fi, t, c);
}

}  // namespace

bool WriteArena(const GpuModel& gm, int arena, rdr_scene::SceneTables& t) {
  std::lock_guard<std::mutex> lk(g_mu);
  std::vector<std::string> parts;
  parts.reserve(gm.parts.size());
  bool has_crowd = false;
  for (const PartMeta& pm : gm.parts) {
    parts.push_back(pm.part);
    has_crowd = has_crowd || pm.kind == 3;
  }
  // The model's light sets: GpuModel::lights holds them and, always last, the viewer's default rig (view::Renderer::AddModel), which is no arena set.
  // S115 V3LIGHTPOST review: as the game's record holds them: GpuModel::record_lights when the viewer turned its copies to the camera (the camera-attached lights unturned:
  // the drawer turns them once, rf_c_core.cpp MarkFollowView; written turned, they were turned twice and the rows followed the viewer's last turn, not the record's camera).
  const std::vector<assets::LightSet>& src = gm.record_lights.size() == gm.lights.size() ? gm.record_lights : gm.lights;
  const std::vector<assets::LightSet> sets(src.begin(), src.empty() ? src.end() : src.end() - 1);
  const ar::ArenaSnapshot snap = ar::SnapshotFromParts(parts, sets, arena, SlotText(arena), ViewerLook());
  if (snap.slots.empty()) return false;
  ar::PublishAll(snap);   // (also what the drawer's own questions read in this process: ScreenShown, EmittedSlots, SlotLightSet)
  rdr_scene::live::FrameInfo fi;
  fi.guest_frame = t.header.guest_frame;
  rdr_scene::live::Counters c;
  ar::Instance()->Emit(fi, t, c);
  if (has_crowd) WriteCrowd(arena, fi, t);
  return true;
}

}  // namespace view
