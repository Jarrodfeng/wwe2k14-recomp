// S115 RECDIFF (docs\research\s115\RECDIFF.md): the scene-record diff. Two independent writers of one format: the GAME writes the scene record
// live (src\scene_live\*_contrib.h and the latch's InputsContributor, saved as .rsc by the capture sink or SceneHost::RequestRecordSave), the
// Arena Viewer writes it from the files (src\assets\view\scene_writer.h SceneWriter::Fill, one writer_<family>.cpp per family). This tool
// compares a GAME record with the viewer's record of the same inputs, family by family, row by row, field by field: rows equal / differ /
// only in one, and for every difference the field, both values and the two writers of that family. Rows the viewer cannot write from the
// files (the camera, the pose, the crowd's and the particles' state, the game's run-time rows) are BORROWED: counted, never "equal".
//
//   rsc_diff GAME.rsc VIEWER.rsc [--alias GAMEASSET=VIEWERASSET ...] [--max N]   the report (exit 0; 2 = a record does not read)
//   rsc_diff --inputs GAME.rsc     the run-time inputs the viewer needs, JSON on stdout: the arena id, the visible wrestlers (character,
//                                  model key, the exact asset name) (tools\scene\recdiff.py feeds them to the viewer)
//   rsc_diff --selftest GAME.rsc   the record against itself (no finding), then planted twins on an in-memory copy: one field changed, the
//                                  report must name exactly that field; a change inside a tolerance, a renamed asset with its alias and the
//                                  copy moved into the viewer's space must name none. Ends "selftest: PASS|FAIL (...)"; exit 0 / 1.
//
// GAMEASSET / VIEWERASSET = "pac|entry|variant" as the report prints them: the same model named two ways (the game by its model key
// "model_key:K", the viewer by its attire ordinal "attire" + variant; recdiff.py makes the pair from the viewer's own answer to its load).
// THE FAMILY TABLE (Families) is where a lane flips its family when its writer lands: V3 "lights" (and "post" leaves its placeholder), V4 "maps" /
// "ring", V5 "screens" (and says what it writes of the crowd / particles). A section no family names is reported unclassified. A family's whole
// sections are compared word for word, exact, each record in its OWN space: a section whose rows hold game-space matrices / vectors (the ring's
// nodes, the weapon nodes, light directions) or floats both writers compute also needs its field rule here when it is flipped (the X -> S X S
// conversion and a tolerance, as CompareObject applies to Object::world), or every such word reports a difference.
// Build: pwsh -NoProfile -File tools\scene\build_rsc_diff.ps1 (record code only: record_io.cpp; no game, no renderer, no SDK).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../src/renderer_scene/cam_gate.h"   // kSceneFactMask (header bits 1 / 2)
#include "../../src/renderer_scene/record_all.h"

// Everything lives in namespace recdiff (not an anonymous one beside a global using-directive), so a name of ours never meets an rdr_scene name of the same spelling.
namespace recdiff {
using namespace rdr_scene;

enum class Mode { Compared, Borrowed, NotYet };

// One family of the scene record as the two writers own it.
struct Family {
  std::string name;
  Mode mode;
  std::string lane;      // the viewer lane that writes (or will write) it
  std::string viewer;    // the viewer's writer: file + function
  std::string game;      // the game's writer(s): file + function
  std::vector<uint32_t> sections;   // whole sections of this family, compared generically (word by word, exact) when the family is compared
  bool objects;          // the family owns Object rows (ObjectFamily below), with their assets, params and spring-hair tags
  std::string note;
};

const char* const kViewerModels = "src/assets/view/writer_models.cpp WriteModels";
const char* const kViewerFacts = "src/assets/view/scene_writer.cpp WriteFrameFacts";

const std::vector<Family>& Families() {
  static const std::vector<Family> f = {
      {"frame", Mode::Compared, "V2", "src/assets/view/scene_writer.cpp SceneWriter::Fill + WriteFrameFacts (flags bit 6)",
       "src/scene_live/inputs_contrib.h InputsContributor::Emit (flags bits 1, 2, 6); src/renderer_host/scene_host.cpp SceneHost::FinishRecordSave (bit 5: a saved snapshot)",
       {}, false, "the header: source is not compared (both Live since S115 V2ROWS; a tool's record may still be 0 Viewer); guest_frame and time_s are the clock (borrowed); flags (but the run-time bits, kHeaderBorrowed) and address are compared"},
      {"camera", Mode::Borrowed, "V2", "src/assets/view/scene_writer.cpp SceneWriter::Fill (the viewer's own camera)",
       "src/scene_live/inputs_contrib.h InputsContributor::Emit (the engine's slot-0 camera)", {kScCamera}, false,
       "the viewer cannot know the game's camera from the files"},
      {"arena", Mode::Compared, "V2", "src/assets/view/writer_arena.cpp WriteArena (through ArenaContributor::Emit)", "src/scene_live/arena_contrib.cpp ArenaContributor::Emit", {}, true,
       "rows pair by object id: both writers write one object per drawn slot (\"arena:slot:N\" and its :r / :y twins) through the same Emit (S115 V2ROWS; "
       "before it the viewer wrote ONE whole model \"arena:N\", which pairs with nothing)"},
      {"ring", Mode::NotYet, "V4 writer_maps.cpp", "- (the ring's slots 951-982 are arena slot objects: writer_arena.cpp WriteArena; its ring rows are V4's)",
       "src/scene_live/ring_rows_contrib.h RingRowsContributor::Emit; src/scene_live/ring_recompute_contrib.h", {kScRingRows, kScRingNodes}, false, ""},
      {"props", Mode::Compared, "V2", kViewerModels, "src/scene_live/weapon_rows_contrib.h WeaponRowsContributor::Emit (weapon rows, sections 59-61)",
       {weapons::kScWeaponSlots, weapons::kScWeaponCalls, weapons::kScWeaponNodes}, true,
       "the viewer writes a prop as an object (\"prop:N\", pac\\evt\\evtobj.pac); the game writes props as weapon rows, never objects: the two forms do not pair"},
      {"skeletons", Mode::Borrowed, "- (the viewer writes none: S115 V2ROWS)", "-", "src/scene_live/wrestler_contrib.cpp WrestlerContributor::EmitItems (\"skel:ADDR\": no character slot claims it)", {}, true,
       "invisible run-time skeletons (managers, waiting entrance models, SUBM pieces): no reader draws one as a model of its own for a named body (rf_wrestlers.cpp ApplyWrestlers: an unrouted row only decides a hole, a drawn-by-owner row is drawn by its owner's model; the guest route needs a guest-row owner): counted, never compared"},
      {"wrestlers", Mode::Compared, "V2", kViewerModels, "src/scene_live/wrestler_contrib.cpp WrestlerContributor::EmitItems", {}, true,
       "rows pair by character (\"chNNN\"; \"hidden chNNN\" for a body the game does not show; \"skel:\" rows are the skeletons family); the object id is "
       "compared (the game's row name \"actor:slot:N\", which the viewer writes from S115 V2ROWS; \"actor:wN\" before it); world and the palette values "
       "are the pose (borrowed); bones_count and the spring-hair tags (section 66) are compared"},
      {"pose", Mode::Borrowed, "V2", "src/assets/view/writer_models.cpp WriteModels (the viewer's own stance / motion)",
       "src/scene_live/wrestler_contrib.cpp WrestlerContributor::EmitItems (the latch's palettes)", {kScBones}, false,
       "the palettes are the game's run-time pose (their row count per wrestler is compared under wrestlers)"},
      {"post", Mode::Compared, "V3", "src/assets/view/writer_post.cpp WritePost", "src/scene_live/inputs_contrib.h InputsContributor::Emit",
       {kScPostParams}, false, "V3 writes the arena's preset (sub_827F19C0's stores) with the module on; the depth of field (S+4, and S+8..+32 the game rewrites every frame "
       "from its camera controllers) is the viewer's named hole: those words differ by design"},
      {"owned passes", Mode::Compared, "V2", kViewerFacts, "src/renderer_scene/live_scene.cpp BuildFrame", {kScOwnedPasses}, false,
       "rows pair by pass id; the viewer stamps Scene3D only for a scene with no arena (the stageless facts)"},
      {"lights", Mode::Compared, "V3", "src/assets/view/writer_lights.cpp WriteLights; the arena's sets: writer_arena.cpp WriteArena (ArenaContributor::Emit)",
       "src/scene_live/arena_contrib.cpp ArenaContributor::Emit (lights); src/scene_live/stage_fx_contrib.h; src/scene_live/inputs_contrib.h (light objects)",
       {kScLights, kScModelLights, kScStageFx, kScStageLook, kScLightObjects, kScSphereOcc, kScPartClocks}, false,
       "S115 V3LIGHTPOST review: rows pair by what they are, never by table order: a light by (set, kind, slot), a model light row by its asset's NAME (the asset index "
       "is each record's own: borrowed) and set id / mesh, a stage-fx row by (kind, slot), a stage-look row by kind. Values are compared as written: both records are Live, "
       "so a direction is game space in both (a y-sign difference is a space finding, not a rule here). The wrestlers' light is a light state (the family below), never a set of "
       "the viewer's own (S115 V3WLIGHT); never written by the viewer: light objects, sphere occluders, part clocks (the game's run time)"},
      {"wrestler light", Mode::Borrowed, "V3WLIGHT", "src/assets/view/writer_lights.cpp WriteLights (PushState: one state + ref per \"actor:slot:N\", kLsSynthetic)",
       "src/renderer_scene/wrestler_light_latch.h wlight::Apply (light states)", {kScLightStates, kScLightRefs}, false,
       "the character's light object as its draw node installs it: a ref's object is each record's own engine key (the viewer's body key, the game's address) and the light is the run "
       "time's (the viewer's match light / rig, the game's light object): counted, never compared"},
      {"maps", Mode::NotYet, "V4 writer_maps.cpp", "-",
       "src/scene_live/caster_contrib.h; circle_contrib.h; plane_contrib.h; inputs_contrib.h (props light)",
       {kScCasterCalls, kScCasterStates, kScCasterNodes, kScCasterExtras, kScCasterMats, kScPropsLight, kScCircleShadows,
        kScCircleMesh, kScPlaneFrames, kScPlaneDraws, kScPlaneEyes},
       false, ""},
      {"screens", Mode::NotYet, "V5 writer_show.cpp", "-",
       "src/scene_live/arena_contrib.cpp ArenaContributor::Emit (stage screens: movies, targets); src/scene_live/quads2d_contrib.h (the 2D layer)",
       {kScSprites, kScTexts, kScMovies, kScTargets, kScQuads2D}, false, ""},
      {"crowd", Mode::Borrowed, "V2ROWS", "src/assets/view/writer_arena.cpp WriteCrowd (through the crowd contributor: every seated member at LOD 0, the viewer's pose)",
       "src/scene_live/crowd_contrib.cpp (Contributor::EmitRuns and the plain members)",
       {kScCrowdRuns, kScCrowdMembers, kScCrowdClassWords, kScCrowdWordPool, kScCrowdMemberSet, kScCrowdProps, kScCrowdSingles, kScCrowdPictures}, true,
       "who stands, sits, holds a sign and how they move is the game's run time"},
      {"particles", Mode::Borrowed, "V5 writer_show.cpp (the viewer's own)", "-", "src/scene_live/particle_contrib.cpp",
       {kScParticleBatches, kScParticles, kScParticleStatus, kScParticleScreen}, false, "the particles alive this frame are the game's run time"},
      {"run-time state", Mode::Borrowed, "- (no viewer lane)", "-",
       "src/scene_live (latched rows: engine objects, arena worlds, model runtime, input stamps, parameter overrides, liquids, change colours, body scales, cloth, guest models)",
       {kScEngineObjects, kScArenaWorlds, kScModelRuntime, kScInputStamps, kScParamOverrides, kScLiquidMaps, kScLiquidItems, kScLiquidPictures, kScChangeColour,
        kScBodyScales, kScLiquidImages, kScLiquidBytes, kScClothParts, kScClothVerts, kScGuestModelParts, kScGuestModelBlobs, kScGuestModelTextures,
        kScGuestModelParams, kScGuestModelMats, kScGuestModelTexNames},
       false, ""},
      {"other objects", Mode::Compared, "V2", kViewerModels, "src/scene_live (an object no other family claims)", {}, true, "paired by object id"},
  };
  return f;
}

// The sections read through the typed tables with the Object rows (not generic): the strings, the assets, the objects, their params and tags.
bool TypedSection(uint32_t id) { return id == kScStrings || id == kScAssets || id == kScObjects || id == kScParams || id == kScBoneTags; }

// kWorldRel: an object's world matrix written by two writers. The viewer builds its rotation from cos / sin of its yaw and its position from
// its own float offset (writer_models.cpp WriteModels); the game's are its own float products (arena_contrib.cpp: the identity or a mirror for a
// slot). Two float computations of one matrix differ by a few ulps (1 ulp = 6e-8 relative); 1e-4 relative (about 1700 ulps) hides that and
// nothing a picture shows (1e-4 of a 1000-unit position is 0.1 unit). The selftest moves one entry by 1 ulp (equal) and by 1 % + 1 (a difference).
// Every other field is compared exactly: both writers write the same integers, names and constants.
constexpr float kWorldRel = 1e-4f;

bool Close(float a, float b, float rel) {
  if (a == b || (std::isnan(a) && std::isnan(b))) return true;
  if (!std::isfinite(a) || !std::isfinite(b)) return false;   // (an infinite entry: rel * its scale is infinite too, and would call it close to anything)
  const float scale = std::max(1.f, std::max(std::fabs(a), std::fabs(b)));
  return std::fabs(a - b) <= rel * scale;
}

std::string S(const SceneTables& t, uint32_t field) { return std::string(t.Str(field)); }
bool Starts(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }
std::string Hex(uint64_t v) {
  char b[32];
  std::snprintf(b, sizeof b, "0x%llX", static_cast<unsigned long long>(v));
  return b;
}
std::string Dec(uint64_t v) { return std::to_string(v); }
std::string Flt(float v) {
  char b[48];
  std::snprintf(b, sizeof b, "%.9g", double(v));
  return b;
}
std::string Word(uint32_t w) {
  float f;
  std::memcpy(&f, &w, 4);
  char b[64];
  std::snprintf(b, sizeof b, "0x%08X (%.9g)", w, double(f));
  return b;
}
std::string Esc(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '\\' || c == '"') o += '\\', o += c;
    else if (static_cast<unsigned char>(c) < 0x20) {
      char b[8];
      std::snprintf(b, sizeof b, "\\u%04X", unsigned(static_cast<unsigned char>(c)));
      o += b;
    } else o += c;
  }
  return o;
}

// A record: the typed tables (ParseRecord) and the file's own directory, so every section can be compared row by row as written.
struct Rec {
  std::string path;
  SceneTables t;
  std::vector<uint8_t> bytes;
  std::map<uint32_t, SectionEntry> dir;
};

bool FromBytes(std::vector<uint8_t> bytes, const std::string& path, Rec& r, std::string& err) {
  r.path = path;
  r.bytes = std::move(bytes);
  r.dir.clear();
  if (!ParseRecord(r.bytes.data(), r.bytes.size(), r.t, err)) return false;
  SceneHeader h;
  std::memcpy(&h, r.bytes.data(), sizeof h);   // (ParseRecord checked the size, the magic and the directory)
  for (uint32_t i = 0; i < h.section_count; ++i) {
    SectionEntry e;
    std::memcpy(&e, r.bytes.data() + sizeof(SceneHeader) + size_t(i) * sizeof(SectionEntry), sizeof e);
    if (e.element_size && e.offset <= r.bytes.size() && e.count <= (r.bytes.size() - e.offset) / e.element_size) r.dir.emplace(e.id, e);
  }
  return true;
}

bool LoadRec(const std::string& path, Rec& r, std::string& err) {
  std::ifstream f(std::filesystem::path(path), std::ios::binary);
  if (!f) {
    err = "cannot open " + path;
    return false;
  }
  std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (!FromBytes(std::move(b), path, r, err)) {
    err = path + ": " + err;
    return false;
  }
  return true;
}

// Game space (Live / Recording records) or the viewer's (Viewer records): SCENE_RECORD.md "One space rule for Live records".
bool ViewerSpace(const Rec& r) { return r.t.header.source == uint8_t(Source::Viewer); }
// X -> S X S, S = diag(1, -1, 1, 1): the entries with exactly one index on the Y axis change sign (the same rule rsc_draw applies to a Live record).
Mat4 FlipY(const Mat4& m) {
  Mat4 o = m;
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c)
      if ((r == 1) != (c == 1)) o.m[r * 4 + c] = -m.m[r * 4 + c];
  return o;
}

std::string PacOf(const SceneTables& t, const Object& o) { return o.asset < t.assets.size() ? S(t, t.assets[o.asset].pac) : std::string(); }
std::string AssetName(const SceneTables& t, uint32_t a) {
  if (a >= t.assets.size()) return "(asset " + std::to_string(a) + ": outside the table)";
  const AssetRef& r = t.assets[a];
  return S(t, r.pac) + "|" + S(t, r.entry) + "|" + std::to_string(r.variant);
}
uint64_t KindOf(const SceneTables& t, uint32_t a) { return a < t.assets.size() ? t.assets[a].kind : 255u; }

// The family an Object row belongs to (by its id and its asset's pac).
std::string ObjectFamily(const SceneTables& t, const Object& o) {
  const std::string id = S(t, o.id), pac = PacOf(t, o);
  if (Starts(id, "crowd:")) return "crowd";
  if (Starts(id, "skel:")) return "skeletons";   // S115 V2ROWS: a skeleton no character slot claims (borrowed: Families)
  if (Starts(pac, "pac\\ch\\") || Starts(id, "actor:")) return "wrestlers";
  if (Starts(pac, "pac\\evt\\") || Starts(id, "prop:")) return "props";
  if (Starts(id, "arena:") || Starts(pac, "pac\\bg\\")) return "arena";
  return "other objects";
}

// The key two writers' rows pair by (repeats get " #n" in record order).
std::string ObjectKey(const SceneTables& t, const Object& o, const std::string& fam) {
  if (fam == "wrestlers") {
    int ch = -1;
    if (std::sscanf(PacOf(t, o).c_str(), "pac\\ch\\ch%d.pac", &ch) == 1) return std::string((o.flags & kObjVisible) ? "" : "hidden ") + "ch" + std::to_string(ch);
  }
  if (fam == "props") return AssetName(t, o.asset);
  return S(t, o.id);
}

std::vector<std::string> Unique(std::vector<std::string> keys) {
  std::map<std::string, int> seen;
  for (std::string& k : keys) {
    const int n = seen[k]++;
    if (n) k += " #" + std::to_string(n);
  }
  return keys;
}

struct Diff {
  std::string field, a, b;
};
struct RowDiff {
  std::string key;
  std::vector<Diff> diffs;
};
struct FamilyResult {
  const Family* fam = nullptr;   // null = the unclassified sections
  uint64_t rows_game = 0, rows_viewer = 0, equal = 0, differ = 0, only_game = 0, only_viewer = 0;
  std::vector<std::string> only_game_keys, only_viewer_keys, notes;
  std::vector<RowDiff> diffs;
};

std::string ParamsText(const SceneTables& t, const Object& o) {
  std::vector<std::string> v;
  for (uint64_t i = o.params_first; i < uint64_t(o.params_first) + o.params_count && i < t.params.size(); ++i) {
    const ParamValue& p = t.params[size_t(i)];
    v.push_back(S(t, p.name) + "=(" + Flt(p.value[0]) + " " + Flt(p.value[1]) + " " + Flt(p.value[2]) + " " + Flt(p.value[3]) + ")");
  }
  std::sort(v.begin(), v.end());
  std::string s;
  for (const std::string& x : v) s += (s.empty() ? "" : "; ") + x;
  return s;
}

struct Tag {
  uint32_t row, piece_id, node, piece_nodes;
};
std::vector<Tag> TagsOf(const SceneTables& t, const Object& o) {
  std::vector<Tag> r;
  for (const BoneTag& b : t.bone_tags)
    if (b.bone >= o.bones_first && uint64_t(b.bone) < uint64_t(o.bones_first) + o.bones_count) r.push_back({b.bone - o.bones_first, b.piece_id, b.node, b.piece_nodes});
  return r;
}

void CompareObject(const Rec& g, const Rec& v, const Object& a, const Object& b, const std::string& fam, const std::map<std::string, std::string>& alias,
                   std::vector<Diff>& out) {
  const auto U = [&](const std::string& f, uint64_t x, uint64_t y, bool hex) {
    if (x != y) out.push_back({f, hex ? Hex(x) : Dec(x), hex ? Hex(y) : Dec(y)});
  };
  const std::string an = AssetName(g.t, a.asset), bn = AssetName(v.t, b.asset);
  const auto al = alias.find(an);
  if ((al != alias.end() ? al->second : an) != bn) out.push_back({"asset", an, bn});
  if (fam == "wrestlers") {   // (the rows pair by character, so the id is a field here: the game's "actor:slot:N" names the character slot)
    const std::string ia = S(g.t, a.id), ib = S(v.t, b.id);
    if (ia != ib) out.push_back({"id", "\"" + ia + "\"", "\"" + ib + "\""});
  }
  U("asset.kind", KindOf(g.t, a.asset), KindOf(v.t, b.asset), false);
  U("klass", static_cast<uint64_t>(a.klass), static_cast<uint64_t>(b.klass), false);
  U("layer", a.layer, b.layer, false);
  U("pad", a.pad, b.pad, false);
  U("flags", a.flags, b.flags, true);
  if (fam != "wrestlers") {   // (a wrestler's world is its placement: the pose, borrowed)
    const Mat4 wa = ViewerSpace(g) == ViewerSpace(v) ? a.world : FlipY(a.world);
    for (int k = 0; k < 16; ++k)
      if (!Close(wa.m[k], b.world.m[k], kWorldRel)) out.push_back({"world[" + std::to_string(k) + "]", Flt(wa.m[k]), Flt(b.world.m[k])});
  }
  U("bones_count", a.bones_count, b.bones_count, false);
  const std::string pa = ParamsText(g.t, a), pb = ParamsText(v.t, b);
  if (pa != pb) out.push_back({"params", pa.empty() ? "(none)" : pa, pb.empty() ? "(none)" : pb});
  U("mesh_mask_lo", a.mesh_mask_lo, b.mesh_mask_lo, true);
  U("mesh_mask_hi", a.mesh_mask_hi, b.mesh_mask_hi, true);
  U("light_set", a.light_set, b.light_set, true);
  for (int k = 0; k < 4; ++k)
    if (!(a.tint[k] == b.tint[k]) && !(std::isnan(a.tint[k]) && std::isnan(b.tint[k]))) out.push_back({"tint[" + std::to_string(k) + "]", Flt(a.tint[k]), Flt(b.tint[k])});
  if (fam != "wrestlers") return;
  const std::vector<Tag> ta = TagsOf(g.t, a), tb = TagsOf(v.t, b);
  U("bone_tags.count", ta.size(), tb.size(), false);
  for (size_t k = 0; k < std::min(ta.size(), tb.size()); ++k) {
    const std::string p = "bone_tags[" + std::to_string(k) + "].";
    U(p + "row", ta[k].row, tb[k].row, false);
    U(p + "piece_id", ta[k].piece_id, tb[k].piece_id, false);
    U(p + "node", ta[k].node, tb[k].node, false);
    U(p + "piece_nodes", ta[k].piece_nodes, tb[k].piece_nodes, false);
  }
}

// Generic rows: a name per word where a lane gave one, "+OFF" otherwise.
std::string FieldName(uint32_t id, size_t off) {
  if (id == kScPostParams) {
    if (off < offsetof(PostParamsRow, flags)) return "layout";
    if (off < offsetof(PostParamsRow, frame)) return "flags";
    if (off < offsetof(PostParamsRow, settings_addr)) return "frame";
    if (off < offsetof(PostParamsRow, gsf_code)) return "settings_addr";
    if (off < offsetof(PostParamsRow, s)) return "gsf_code";
    if (off < offsetof(PostParamsRow, fx)) {
      const size_t w = (off - offsetof(PostParamsRow, s)) / 4;
      return "s[" + std::to_string(w) + "] (S+" + std::to_string(w * 4) + ")";
    }
    if (off < offsetof(PostParamsRow, fx) + sizeof(PostParamsRow::fx)) return "fx[" + std::to_string((off - offsetof(PostParamsRow, fx)) / 4) + "]";
  }
  if (id == kScOwnedPasses) {
    if (off < offsetof(OwnedStamp, inputs_mask)) return "pass/decision/why_not/pad";
    if (off < offsetof(OwnedStamp, guest_frame)) return "inputs_mask";
    return "guest_frame";
  }
  return "+" + std::to_string(off);
}
// Words that are the clock or a guest address: borrowed, never a difference.
bool FieldBorrowed(uint32_t id, size_t off) {
  if (id == kScPostParams) return off >= offsetof(PostParamsRow, frame) && off < offsetof(PostParamsRow, gsf_code);   // the latch's frame, S's guest address
  if (id == kScOwnedPasses) return off >= offsetof(OwnedStamp, guest_frame);
  if (id == kScModelLights) return off >= offsetof(ModelLightRow, asset) && off < offsetof(ModelLightRow, set);   // S115 V3LIGHTPOST review: each record's own asset index (the key carries the NAME)
  return false;
}
std::string RowKey(const SceneTables& t, uint32_t id, const uint8_t* row, uint32_t size, uint64_t i) {
  if (id == kScOwnedPasses && size >= 1) return "pass " + std::to_string(row[0]);
  // S115 V3LIGHTPOST review: the lights family's rows by what they are (Families "lights")
  if (id == kScLights && size >= sizeof(Light)) {
    Light l;
    std::memcpy(&l, row, sizeof l);
    return "set " + std::to_string(l.set) + " kind " + std::to_string(l.kind) + " slot " + std::to_string(l.slot);
  }
  if (id == kScModelLights && size >= sizeof(ModelLightRow)) {
    ModelLightRow m;
    std::memcpy(&m, row, sizeof m);
    return AssetName(t, m.asset) + (m.kind == kMlMesh ? " mesh " + std::to_string(m.mesh) : " set " + std::to_string(m.set));
  }
  if (id == kScStageFx && size >= sizeof(StageFxRow)) {
    StageFxRow f;
    std::memcpy(&f, row, sizeof f);
    return "kind " + std::to_string(f.kind) + " slot " + std::to_string(f.slot);
  }
  if (id == kScStageLook && size >= 1) return "kind " + std::to_string(row[0]);
  return "row " + std::to_string(i);
}

std::vector<std::string> SectionKeys(const Rec& r, uint32_t id) {
  std::vector<std::string> k;
  const auto e = r.dir.find(id);
  if (e == r.dir.end()) return k;
  for (uint64_t i = 0; i < e->second.count; ++i) k.push_back(RowKey(r.t, id, r.bytes.data() + e->second.offset + i * e->second.element_size, e->second.element_size, i));
  return Unique(k);
}
uint64_t Count(const Rec& r, uint32_t id) {
  const auto e = r.dir.find(id);
  return e == r.dir.end() ? 0 : e->second.count;
}

void CompareSection(const Rec& g, const Rec& v, uint32_t id, FamilyResult& fr) {
  const uint64_t ng = Count(g, id), nv = Count(v, id);
  fr.rows_game += ng, fr.rows_viewer += nv;
  if (!ng && !nv) return;
  const std::string sec = SectionName(id);
  if (ng && nv && g.dir.at(id).element_size != v.dir.at(id).element_size) {
    fr.notes.push_back("section " + sec + ": element size game " + Dec(g.dir.at(id).element_size) + ", viewer " + Dec(v.dir.at(id).element_size) +
                       " (two layouts): its " + Dec(std::max(ng, nv)) + " rows are not compared, counted as differ");
    fr.differ += std::max(ng, nv);
    fr.diffs.push_back({sec + " (all rows)", {{"element_size", Dec(g.dir.at(id).element_size), Dec(v.dir.at(id).element_size)}}});
    return;
  }
  const std::vector<std::string> kg = SectionKeys(g, id), kv = SectionKeys(v, id);
  std::map<std::string, uint64_t> vi;
  for (uint64_t i = 0; i < kv.size(); ++i) vi[kv[size_t(i)]] = i;
  std::set<std::string> used;
  for (uint64_t i = 0; i < kg.size(); ++i) {
    const auto it = vi.find(kg[size_t(i)]);
    if (it == vi.end()) {
      ++fr.only_game, fr.only_game_keys.push_back(sec + " " + kg[size_t(i)]);
      continue;
    }
    used.insert(it->first);
    const SectionEntry& eg = g.dir.at(id);
    const SectionEntry& ev = v.dir.at(id);
    const uint8_t* a = g.bytes.data() + eg.offset + i * eg.element_size;
    const uint8_t* b = v.bytes.data() + ev.offset + it->second * ev.element_size;
    std::vector<Diff> d;
    uint64_t borrowed = 0;
    for (size_t off = 0; off < eg.element_size; off += 4) {
      const size_t n = std::min<size_t>(4, eg.element_size - off);
      uint32_t wa = 0, wb = 0;
      std::memcpy(&wa, a + off, n);
      std::memcpy(&wb, b + off, n);
      if (wa == wb) continue;
      if (FieldBorrowed(id, off)) {
        ++borrowed;
        continue;
      }
      d.push_back({FieldName(id, off), Word(wa), Word(wb)});
    }
    if (borrowed) fr.notes.push_back("section " + sec + " " + kg[size_t(i)] + ": " + Dec(borrowed) + " words differ that are the clock / a guest address (borrowed)");
    if (d.empty()) ++fr.equal;
    else ++fr.differ, fr.diffs.push_back({sec + " " + kg[size_t(i)], d});
  }
  for (const std::string& k : kv)
    if (!used.count(k)) ++fr.only_viewer, fr.only_viewer_keys.push_back(sec + " " + k);
}

// Header bits that are the game's run time or the way the record was saved, never a fact the viewer writes from the files (borrowed): bit 0 the
// stage push was playing (scene_record.h kSceneStagePlaying), bits 1 / 2 the game's "scene geometry this frame" decision (cam_gate.h
// kSceneFactMask; a viewer record leaves them 0 = not read = drawn), bit 5 a saved snapshot (rows_snapshot.h kSceneSnapshot). Every other bit
// (bit 6 stageless_scene.h kSceneNoStageHeld, any later one) is compared.
constexpr uint32_t kHeaderBorrowed = kSceneStagePlaying | kSceneFactMask | kSceneSnapshot;

void CompareHeader(const Rec& g, const Rec& v, FamilyResult& fr) {
  fr.rows_game = fr.rows_viewer = 1;
  std::vector<Diff> d;
  const uint32_t fg = g.t.header.flags & ~kHeaderBorrowed, fv = v.t.header.flags & ~kHeaderBorrowed;
  if (fg != fv) d.push_back({"flags", Hex(fg), Hex(fv)});
  if ((g.t.header.flags ^ v.t.header.flags) & kHeaderBorrowed)
    fr.notes.push_back("flags game " + Hex(g.t.header.flags) + ", viewer " + Hex(v.t.header.flags) + ": the bits " + Hex((g.t.header.flags ^ v.t.header.flags) & kHeaderBorrowed) +
                       " are the game's run time or the save (stage push, scene facts, snapshot: kHeaderBorrowed), borrowed");
  const std::string ag = S(g.t, g.t.header.address), av = S(v.t, v.t.header.address);
  if (ag != av) d.push_back({"address", "\"" + ag + "\"", "\"" + av + "\""});
  fr.notes.push_back("source game " + Dec(g.t.header.source) + ", viewer " + Dec(v.t.header.source) + ": by design, not compared");
  fr.notes.push_back("guest_frame game " + Dec(g.t.header.guest_frame) + ", viewer " + Dec(v.t.header.guest_frame) + "; time_s game " + Flt(float(g.t.header.time_s)) +
                     ", viewer " + Flt(float(v.t.header.time_s)) + ": the clock, borrowed");
  if (d.empty()) ++fr.equal;
  else ++fr.differ, fr.diffs.push_back({"header", d});
}

std::map<std::string, std::vector<size_t>> ObjectsByFamily(const SceneTables& t) {
  std::map<std::string, std::vector<size_t>> m;
  for (size_t i = 0; i < t.objects.size(); ++i) m[ObjectFamily(t, t.objects[i])].push_back(i);
  return m;
}

void CompareObjects(const Rec& g, const Rec& v, const std::vector<size_t>& og, const std::vector<size_t>& ov, const std::string& fam,
                    const std::map<std::string, std::string>& alias, FamilyResult& fr) {
  fr.rows_game += og.size(), fr.rows_viewer += ov.size();
  std::vector<std::string> kg, kv;
  for (size_t i : og) kg.push_back(ObjectKey(g.t, g.t.objects[i], fam));
  for (size_t i : ov) kv.push_back(ObjectKey(v.t, v.t.objects[i], fam));
  kg = Unique(kg), kv = Unique(kv);
  std::map<std::string, size_t> vi;
  for (size_t i = 0; i < kv.size(); ++i) vi[kv[i]] = i;
  std::set<std::string> used;
  for (size_t i = 0; i < kg.size(); ++i) {
    const auto it = vi.find(kg[i]);
    if (it == vi.end()) {
      ++fr.only_game, fr.only_game_keys.push_back(kg[i]);
      continue;
    }
    used.insert(it->first);
    std::vector<Diff> d;
    CompareObject(g, v, g.t.objects[og[i]], v.t.objects[ov[it->second]], fam, alias, d);
    if (d.empty()) ++fr.equal;
    else ++fr.differ, fr.diffs.push_back({kg[i], d});
  }
  for (const std::string& k : kv)
    if (!used.count(k)) ++fr.only_viewer, fr.only_viewer_keys.push_back(k);
}

std::vector<FamilyResult> DiffAll(const Rec& g, const Rec& v, const std::map<std::string, std::string>& alias) {
  std::vector<FamilyResult> out;
  const auto og = ObjectsByFamily(g.t), ov = ObjectsByFamily(v.t);
  static const std::vector<size_t> kNone;
  const auto Of = [](const std::map<std::string, std::vector<size_t>>& m, const std::string& k) -> const std::vector<size_t>& {
    const auto it = m.find(k);
    return it == m.end() ? kNone : it->second;
  };
  std::set<uint32_t> named;
  for (const Family& f : Families()) {
    FamilyResult fr;
    fr.fam = &f;
    named.insert(f.sections.begin(), f.sections.end());
    if (f.name == "frame") CompareHeader(g, v, fr);
    if (f.mode == Mode::Compared) {
      if (f.objects) CompareObjects(g, v, Of(og, f.name), Of(ov, f.name), f.name, alias, fr);
      for (uint32_t id : f.sections) CompareSection(g, v, id, fr);
    } else {   // borrowed / not yet: the rows are counted, never compared
      if (f.objects) fr.rows_game += Of(og, f.name).size(), fr.rows_viewer += Of(ov, f.name).size();
      for (uint32_t id : f.sections) fr.rows_game += Count(g, id), fr.rows_viewer += Count(v, id);
      if (f.mode == Mode::NotYet && fr.rows_viewer)
        fr.notes.push_back("WARN the viewer writes " + Dec(fr.rows_viewer) + " rows of a family marked not yet written: its lane has landed; make the family compared (rsc_diff.cpp Families)");
    }
    out.push_back(std::move(fr));
  }
  FamilyResult un;
  std::set<uint32_t> ids;
  for (const auto& e : g.dir) ids.insert(e.first);
  for (const auto& e : v.dir) ids.insert(e.first);
  for (uint32_t id : ids) {
    if (TypedSection(id) || named.count(id)) continue;
    un.rows_game += Count(g, id), un.rows_viewer += Count(v, id);
    un.notes.push_back("WARN section " + Dec(id) + " (" + SectionName(id) + "): game " + Dec(Count(g, id)) + " rows, viewer " + Dec(Count(v, id)) +
                       ": no family names it (add it to rsc_diff.cpp Families)");
  }
  if (!un.notes.empty()) out.push_back(std::move(un));
  return out;
}

const char* ModeText(Mode m) { return m == Mode::Compared ? "compared" : m == Mode::Borrowed ? "borrowed from the game" : "not written yet"; }

// Every finding of the compared families (and the unclassified sections), one string each: "family | row | field" or "family | only-game | key".
std::vector<std::string> Findings(const std::vector<FamilyResult>& res) {
  std::vector<std::string> f;
  for (const FamilyResult& r : res) {
    const std::string name = r.fam ? r.fam->name : "unclassified";
    if (r.fam && r.fam->mode != Mode::Compared) continue;
    for (const RowDiff& d : r.diffs)
      for (const Diff& x : d.diffs) f.push_back(name + " | " + d.key + " | " + x.field);
    for (const std::string& k : r.only_game_keys) f.push_back(name + " | only-game | " + k);
    for (const std::string& k : r.only_viewer_keys) f.push_back(name + " | only-viewer | " + k);
    if (!r.fam)
      for (const std::string& n : r.notes) f.push_back(name + " | " + n);
  }
  return f;
}

void PrintKeys(const char* side, const std::vector<std::string>& keys) {
  if (keys.empty()) return;
  std::string s;
  const size_t show = std::min<size_t>(keys.size(), 8);
  for (size_t i = 0; i < show; ++i) s += (i ? ", " : "") + keys[i];
  if (keys.size() > show) s += ", ... (+" + std::to_string(keys.size() - show) + " more)";
  std::printf("  ONLY %s (%zu): %s\n", side, keys.size(), s.c_str());
}

int Report(const std::string& gp, const std::string& vp, const std::map<std::string, std::string>& alias, size_t max_rows) {
  Rec g, v;
  std::string err;
  if (!LoadRec(gp, g, err) || !LoadRec(vp, v, err)) {
    std::fprintf(stderr, "rsc_diff: FAIL %s\n", err.c_str());
    return 2;
  }
  std::printf("recdiff  game %s  vs  viewer %s\n", gp.c_str(), vp.c_str());
  std::printf("  game: source %u, guest_frame %llu, %zu sections, %s space; viewer: source %u, %zu sections, %s space%s\n", unsigned(g.t.header.source),
              static_cast<unsigned long long>(g.t.header.guest_frame), g.dir.size(), ViewerSpace(g) ? "viewer" : "game", unsigned(v.t.header.source), v.dir.size(),
              ViewerSpace(v) ? "viewer" : "game",
              ViewerSpace(g) != ViewerSpace(v) ? " (the game's worlds are compared through X -> S X S, SCENE_RECORD.md \"One space rule for Live records\")" : "");
  std::printf("  tolerances: world %.0e relative (rsc_diff.cpp kWorldRel: two float computations of one matrix); every other field exact\n", double(kWorldRel));
  for (const auto& a : alias) std::printf("  alias: game %s = viewer %s (one model named two ways: the viewer loaded the game's model key)\n", a.first.c_str(), a.second.c_str());
  const std::vector<FamilyResult> res = DiffAll(g, v, alias);
  uint64_t te = 0, td = 0, tg = 0, tv = 0;
  int borrowed = 0, notyet = 0;
  for (const FamilyResult& r : res) {
    const std::string name = r.fam ? r.fam->name : "unclassified";
    const std::string mode = r.fam ? std::string(ModeText(r.fam->mode)) + (r.fam->mode == Mode::NotYet ? " (" + r.fam->lane + ")" : "") : "no family";
    std::printf("FAMILY %s | %s | game %llu | viewer %llu | equal %llu | differ %llu | only-game %llu | only-viewer %llu\n", name.c_str(), mode.c_str(),
                static_cast<unsigned long long>(r.rows_game), static_cast<unsigned long long>(r.rows_viewer), static_cast<unsigned long long>(r.equal),
                static_cast<unsigned long long>(r.differ), static_cast<unsigned long long>(r.only_game), static_cast<unsigned long long>(r.only_viewer));
    if (r.fam) {
      std::printf("  writers: viewer %s | game %s\n", r.fam->viewer.c_str(), r.fam->game.c_str());
      if (r.fam->mode == Mode::Compared) te += r.equal, td += r.differ, tg += r.only_game, tv += r.only_viewer;
      else if (r.fam->mode == Mode::Borrowed) ++borrowed;
      else ++notyet;
      if (!r.fam->note.empty()) std::printf("  NOTE %s\n", r.fam->note.c_str());
    }
    for (const std::string& n : r.notes) std::printf("  NOTE %s\n", n.c_str());
    size_t shown = 0;
    for (const RowDiff& d : r.diffs) {
      if (shown++ >= max_rows) {
        std::printf("  ... %zu more differing rows (--max)\n", r.diffs.size() - max_rows);
        break;
      }
      size_t k = 0;
      for (const Diff& x : d.diffs) {
        if (k++ >= 12) {
          std::printf("  DIFF %s | %s | ... %zu more fields\n", name.c_str(), d.key.c_str(), d.diffs.size() - 12);
          break;
        }
        std::printf("  DIFF %s | %s | %s | game %s | viewer %s\n", name.c_str(), d.key.c_str(), x.field.c_str(), x.a.c_str(), x.b.c_str());
      }
    }
    PrintKeys("game", r.only_game_keys);
    PrintKeys("viewer", r.only_viewer_keys);
  }
  std::printf("TOTAL compared rows: equal %llu, differ %llu, only-game %llu, only-viewer %llu; borrowed families %d; not yet written %d\n",
              static_cast<unsigned long long>(te), static_cast<unsigned long long>(td), static_cast<unsigned long long>(tg), static_cast<unsigned long long>(tv), borrowed,
              notyet);
  return 0;
}

int Inputs(const std::string& path) {
  Rec r;
  std::string err;
  if (!LoadRec(path, r, err)) {
    std::fprintf(stderr, "rsc_diff: FAIL %s\n", err.c_str());
    return 2;
  }
  const SceneTables& t = r.t;
  int arena = -1;
  for (const AssetRef& a : t.assets) {
    int id = -1;
    if (std::sscanf(S(t, a.pac).c_str(), "pac\\bg\\bg%d.pac", &id) == 1) {
      arena = id;
      break;
    }
  }
  std::printf("{\"record\":\"%s\",\"source\":%u,\"guest_frame\":%llu,\"has_camera\":%s,\"arena\":%d,\"wrestlers\":[", Esc(path).c_str(), unsigned(t.header.source),
              static_cast<unsigned long long>(t.header.guest_frame), t.has_camera ? "true" : "false", arena);
  bool first = true;
  for (const Object& o : t.objects) {
    if (ObjectFamily(t, o) != "wrestlers" || !(o.flags & kObjVisible)) continue;   // (a body the game does not show: the viewer loads none)
    int ch = -1;
    if (std::sscanf(PacOf(t, o).c_str(), "pac\\ch\\ch%d.pac", &ch) != 1) continue;
    const std::string entry = S(t, t.assets[o.asset].entry);
    int key = -1;
    if (std::sscanf(entry.c_str(), "model_key:%d", &key) != 1) key = -1;
    const int attire = entry == "attire" ? int(t.assets[o.asset].variant) : -1;
    std::printf("%s{\"object\":\"%s\",\"id\":%d,\"model_key\":%d,\"attire\":%d,\"asset\":\"%s\"}", first ? "" : ",", Esc(S(t, o.id)).c_str(), ch, key, attire,
                Esc(AssetName(t, o.asset)).c_str());
    first = false;
  }
  std::printf("]}\n");
  return 0;
}

// ---- the selftest: the report on planted twins of a real record ----
struct Plant {
  std::string name;
  std::function<bool(SceneTables&, std::map<std::string, std::string>&)> apply;   // false = the record has nothing to plant on (SKIP)
  std::string family, field;   // the ONE finding expected ("" = none expected)
};

int FirstObject(const SceneTables& t, const char* fam, bool visible) {
  for (size_t i = 0; i < t.objects.size(); ++i)
    if (ObjectFamily(t, t.objects[i]) == fam && (!visible || (t.objects[i].flags & kObjVisible))) return int(i);
  return -1;
}

int Selftest(const std::string& path) {
  Rec g;
  std::string err;
  if (!LoadRec(path, g, err)) {
    std::printf("FAIL  cannot read %s\nselftest: FAIL (the record)\n", err.c_str());
    return 1;
  }
  int checks = 0, fails = 0;
  const auto Check = [&](bool ok, const std::string& what) {
    ++checks;
    if (!ok) ++fails;
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
  };
  {
    const std::vector<std::string> f = Findings(DiffAll(g, g, {}));
    Check(f.empty(), "the record against itself: " + std::to_string(f.size()) + " findings (expected 0)" + (f.empty() ? "" : ": first " + f[0]));
  }
  Rec base;   // the record through the writer once (SerializeRecord): the plants are copies of THIS, so a section the reader drops cannot pose as a finding
  if (!FromBytes(SerializeRecord(g.t), "base", base, err)) {
    std::printf("FAIL  round trip: %s\nselftest: FAIL (the round trip)\n", err.c_str());
    return 1;
  }
  const std::vector<Plant> plants = {
      {"wrestler light_set", [](SceneTables& t, std::map<std::string, std::string>&) {
         const int i = FirstObject(t, "wrestlers", true);
         if (i < 0) return false;
         t.objects[size_t(i)].light_set ^= 1u;
         return true;
       }, "wrestlers", "light_set"},
      {"arena world moved by 1 % + 1", [](SceneTables& t, std::map<std::string, std::string>&) {
         const int i = FirstObject(t, "arena", false);
         if (i < 0) return false;
         float& m = t.objects[size_t(i)].world.m[13];
         m = m + 1.f + 0.01f * std::fabs(m);
         return true;
       }, "arena", "world[13]"},
      {"arena world entry made infinite (never close to a finite one)", [](SceneTables& t, std::map<std::string, std::string>&) {
         const int i = FirstObject(t, "arena", false);
         if (i < 0) return false;
         t.objects[size_t(i)].world.m[13] = INFINITY;
         return true;
       }, "arena", "world[13]"},
      {"arena world moved by 1 ulp (inside the tolerance)", [](SceneTables& t, std::map<std::string, std::string>&) {
         const int i = FirstObject(t, "arena", false);
         if (i < 0) return false;
         float& m = t.objects[size_t(i)].world.m[12];
         m = std::nextafter(m, INFINITY);
         return true;
       }, "", ""},
      {"spring-hair tag node", [](SceneTables& t, std::map<std::string, std::string>&) {
         for (const Object& o : t.objects) {
           if (ObjectFamily(t, o) != "wrestlers") continue;
           for (BoneTag& b : t.bone_tags)
             if (b.bone >= o.bones_first && uint64_t(b.bone) < uint64_t(o.bones_first) + o.bones_count) {
               b.node += 1;
               return true;
             }
         }
         return false;
       }, "wrestlers", "bone_tags["},
      {"spring-hair tag added to a wrestler that has none", [](SceneTables& t, std::map<std::string, std::string>&) {
         for (const Object& o : t.objects) {
           if (ObjectFamily(t, o) != "wrestlers" || !(o.flags & kObjVisible) || !o.bones_count || !TagsOf(t, o).empty()) continue;
           const uint32_t bone = o.bones_first + o.bones_count - 1;   // (inserted in bone order: ParseRecord drops an unsorted section whole)
           const auto at = std::upper_bound(t.bone_tags.begin(), t.bone_tags.end(), bone, [](uint32_t b, const BoneTag& x) { return b < x.bone; });
           t.bone_tags.insert(at, BoneTag{kBoneTagLayout, bone, 1u, 0u, 1u});
           return true;
         }
         return false;
       }, "wrestlers", "bone_tags.count"},
      {"wrestler id renamed (the game's row name, actor:slot:N)", [](SceneTables& t, std::map<std::string, std::string>&) {
         const int i = FirstObject(t, "wrestlers", true);
         if (i < 0) return false;
         t.objects[size_t(i)].id = t.AddString("actor:slot:99");
         return true;
       }, "wrestlers", "id"},
      {"post word S+12", [](SceneTables& t, std::map<std::string, std::string>&) {
         if (t.post_params.empty()) return false;
         t.post_params[0].s[3] ^= 1u;
         return true;
       }, "post", "s[3]"},
      {"header flags bit 8", [](SceneTables& t, std::map<std::string, std::string>&) {
         t.header.flags ^= 256u;
         return true;
       }, "frame", "flags"},
      {"header flags: the game's run-time bits flipped (stage push, scene facts, snapshot)", [](SceneTables& t, std::map<std::string, std::string>&) {
         t.header.flags ^= 1u | 2u | 4u | 32u;   // (kSceneStagePlaying, cam_gate.h kSceneFactMask, rows_snapshot.h kSceneSnapshot)
         return true;
       }, "", ""},
      {"wrestler asset renamed, no alias", [](SceneTables& t, std::map<std::string, std::string>&) {
         const int i = FirstObject(t, "wrestlers", true);
         if (i < 0 || t.objects[size_t(i)].asset >= t.assets.size()) return false;
         AssetRef a = t.assets[t.objects[size_t(i)].asset];
         a.entry = t.AddString("attire"), a.variant = 7;
         t.objects[size_t(i)].asset = uint32_t(t.assets.size());
         t.assets.push_back(a);
         return true;
       }, "wrestlers", "asset"},
      {"wrestler asset renamed, with its alias", [](SceneTables& t, std::map<std::string, std::string>& alias) {
         const int i = FirstObject(t, "wrestlers", true);
         if (i < 0 || t.objects[size_t(i)].asset >= t.assets.size()) return false;
         const std::string before = AssetName(t, t.objects[size_t(i)].asset);
         AssetRef a = t.assets[t.objects[size_t(i)].asset];
         a.entry = t.AddString("attire"), a.variant = 7;
         t.objects[size_t(i)].asset = uint32_t(t.assets.size());
         t.assets.push_back(a);
         alias[before] = AssetName(t, t.objects[size_t(i)].asset);
         return true;
       }, "", ""},
      {"the copy in the viewer's space (source Viewer, every world S X S)", [](SceneTables& t, std::map<std::string, std::string>&) {
         t.header.source = uint8_t(Source::Viewer);
         for (Object& o : t.objects) o.world = FlipY(o.world);
         return true;
       }, "", ""},
  };
  for (const Plant& p : plants) {
    SceneTables t2 = base.t;
    std::map<std::string, std::string> alias;
    if (!p.apply(t2, alias)) {
      std::printf("SKIP  plant \"%s\": the record has nothing to plant it on\n", p.name.c_str());
      continue;
    }
    Rec r2;
    if (!FromBytes(SerializeRecord(t2), "plant", r2, err)) {
      Check(false, "plant \"" + p.name + "\": the planted copy does not read back: " + err);
      continue;
    }
    const std::vector<std::string> f = Findings(DiffAll(base, r2, alias));
    std::string all;
    for (const std::string& x : f) all += "\n        " + x;
    if (p.family.empty()) {
      Check(f.empty(), "plant \"" + p.name + "\": " + std::to_string(f.size()) + " findings (expected none)" + all);
    } else {
      const bool one = f.size() == 1 && Starts(f[0], (p.family + " | ").c_str()) && f[0].find(" | " + p.field) != std::string::npos;
      Check(one, "plant \"" + p.name + "\": the report names " + (f.size() == 1 ? "exactly " + f[0] : std::to_string(f.size()) + " findings") + " (expected one: " +
                     p.family + " | ... | " + p.field + ")" + (one ? "" : all));
    }
  }
  std::printf("selftest: %s (%d checks, %d failed) on %s\n", fails ? "FAIL" : "PASS", checks, fails, path.c_str());
  return fails ? 1 : 0;
}

int Usage() {
  std::fprintf(stderr,
               "usage: rsc_diff GAME.rsc VIEWER.rsc [--alias GAMEASSET=VIEWERASSET ...] [--max N]\n"
               "       rsc_diff --inputs GAME.rsc\n"
               "       rsc_diff --selftest GAME.rsc\n");
  return 1;
}

}  // namespace recdiff

int main(int argc, char** argv) {
  std::vector<std::string> pos;
  std::map<std::string, std::string> alias;
  size_t max_rows = 40;
  std::string mode;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--inputs" || a == "--selftest") mode = a;
    else if (a == "--alias" && i + 1 < argc) {
      const std::string s = argv[++i];
      const size_t eq = s.find('=');
      if (eq == std::string::npos) return recdiff::Usage();
      alias[s.substr(0, eq)] = s.substr(eq + 1);
    } else if (a == "--max" && i + 1 < argc) max_rows = size_t(std::max(1, std::atoi(argv[++i])));
    else pos.push_back(a);
  }
  if (mode == "--inputs" && pos.size() == 1) return recdiff::Inputs(pos[0]);
  if (mode == "--selftest" && pos.size() == 1) return recdiff::Selftest(pos[0]);
  if (mode.empty() && pos.size() == 2) return recdiff::Report(pos[0], pos[1], alias, max_rows);
  return recdiff::Usage();
}
