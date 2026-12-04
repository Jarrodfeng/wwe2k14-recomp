// S112 TASSELS (docs\research\s112\TASSELS.md): the game's Havok Cloth output, carried in the scene record (sections 74 / 75) and drawn by the front end.
// Pure: no renderer, no game, no SDK (tools\scene\cloth_rows_unit.cpp runs THIS code).
//
// The game [C, listings]: a wrestler's "shirt" piece (pac entry 10500 / 10501, the table at 0x8201E5E8) of a character in a slot below 6 is a cloth model of class 0x820218F8
// (sub_8259E720 +0x1C8..+0x228, the SUBM instance byte +39 = 1). Its per-part deformer entries ([model+912] + 4 * part, part < [model+372], built by sub_82C18758 / sub_82C18008) hold
// the part's posed vertices as two float4 arrays: +8 positions (w = 1), +12 normals, [desc+0] vertices each (desc = [entry+4], the part's mesh record). The cloth job's post-step
// (vtable 0x82031CA0 slot 1 = sub_826428C0) writes them every frame from the Havok "Skin" buffer, in world space; the model's draw hands exactly these two arrays to the render
// command thread (sub_82C189F0 -> op 18 sub_82C26B88), which packs them into the part's vertex buffer. The job is dispatched before task group 30 (sub_824F5C38 +0x14C) and waited
// in the sequence manager's slot 2 (sub_824F6498 -> sub_824F6350 +0x13C, sub_8251D3F0) after every group, before the walk and the park: the latch reads finished arrays.
// Ours: the latch reads them (scene_live\cloth_read.h), the wrestlers contributor writes one ClothPart + its ClothVertex run per (body, piece, part), rf_wrestlers carries them
// to the frame by the body's engine object, and the front end draws a yCh_cloth* chunk of a frame from them (ClothChunkKey, ClothChunkRule). A cloth chunk is never a hole where v0.5.0
// drew something (the main session, S112): with no usable rows it gets v0.5.0's CPU palette pose (the report's rigid fan, so each such case is counted apart on the census line).
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace rdr_scene {

inline constexpr uint32_t kScClothParts = 74;   // ClothPart[]: one row per (body, piece, part) the latch read. Optional (73 = kScGuestModelTexNames)
inline constexpr uint32_t kScClothVerts = 75;   // ClothVertex[]: the pool the ClothPart rows index
inline constexpr uint32_t kClothPartLayout = 1;
struct ClothPart {
  uint32_t layout = kClothPartLayout;
  uint32_t object = 0;     // the body's engine object (its skeleton, [char+48]: kScEngineObjects' key)
  uint32_t piece_id = 0;   // the SUBM piece's pac entry id (10500 / 10501)
  uint32_t part = 0;       // the part index = the mesh record's index in the piece's JBOY (assets::Mesh::src_record)
  uint32_t first = 0;      // into the ClothVertex pool
  uint32_t count = 0;      // the part's vertex count ([desc+0]); vertex k = the file's vertex k (the packer packs them in file order)
};
static_assert(sizeof(ClothPart) == 24, "ClothPart is a flat POD table");
struct ClothVertex { float pos[3]; float nrm[3]; };   // the game's world space (positions w = 1 dropped)
static_assert(sizeof(ClothVertex) == 24, "ClothVertex is a flat POD table");

// The piece ids the game builds a cloth model for: the u16 table at 0x8201E5E8 holds 10500 and 10501 (sub_8259E720 compares the instance id with it). The census of the player's pacs
// puts every yCh_cloth / yCh_cloth_trans mesh in these entries (ch197, ch103, ch346 kind-4 attires). A cloth mesh of another key keeps the front end's CPU pose (no rule of the game read for it).
inline bool ClothPieceKey(int key) { return key == 10500 || key == 10501; }

// The frame's copy (SceneFrame::cloth_rows): the body's index in SceneFrame::objects instead of its engine object.
struct ClothFrameRow { uint32_t object = 0, piece_id = 0, part = 0, first = 0, count = 0; };

// The piece's cloth is OFF (the cloth model's +612 set: sub_82647980 stores (char+3884 == 0) every frame; char+3884 = 1 is written only by the entrance scene setup sub_82320998 +0x210, for
// the role-10 character with an entrance bank id sub_82314888 accepts; sub_825A3168 / sub_823CC4B8 clear it; a 10500 / 10501 piece of a character in slots 6-8 is a plain model whose +612
// stays 1 from the model init sub_82BD5978): one row of this part number and no vertices. The game then draws each part's
// ORIGINAL stream (sub_82C189F0 0x82C18A74..0x82C18A8C) with the part's +396 shader pair (sub_82C04DF0 0x82C059B8..0x82C059D4), which the model build set to ych_gear for a ych_cloth part
// and ych_gear_flex for a ych_cloth_flex part (sub_82BDB460 0x82BDC474..0x82BDC538, model +608 = 1), and left equal to +384 for every other part (+0x1004): the file vertices skinned by
// the palette, i.e. the front end's CPU pose. A ych_cloth_trans part keeps its cloth effect, whose skinned vertex stage takes the position as it comes (fx_gear.glsl); the game's vertex
// variant for it is not read [L] (possibly its file vertices unposed at the origin: a game-bug call for Jarrod, TASSELS MARGIN). Ours draws what v0.5.0 drew there, the CPU palette pose,
// counted as "cloth_trans drawn as v0.5.0" (the main session, S112: no new holes where v0.5.0 drew something).
inline constexpr uint32_t kClothOffPart = 0xFFFFFFFFu;
inline bool ClothEffectIs(const std::string& effect, const char* name) {   // case-insensitive (the game holds its names lower case)
  size_t i = 0;
  for (; name[i]; ++i)
    if (i >= effect.size() || (effect[i] | 0x20) != (name[i] | 0x20)) return false;
  return i == effect.size();
}
inline bool ClothOffDrawsSkinned(const std::string& effect) { return ClothEffectIs(effect, "ych_cloth") || ClothEffectIs(effect, "ych_cloth_flex"); }

// The front end's rule for one live cloth chunk (both the item loop and the pose use it): the game's vertices when a row feeds every vertex; with the piece's cloth off, the palette pose
// (Skinned: a part the game swaps to ych_gear*; OldPose: any other cloth part, v0.5.0's picture); otherwise (cloth on, no fitting row: an unreadable read, a count that does not match,
// a record without sections 74 / 75) NoRows: v0.5.0's pose too, counted as its own number ("cloth on without rows drawn as v0.5.0"). Every outcome but Rows draws the palette pose.
enum class ClothDraw { Rows, Skinned, OldPose, NoRows };

struct ClothCensus {
  std::atomic<uint64_t> parts_read{0}, parts_unreadable{0}, cloth_off{0}, rows_written{0}, drawn{0}, drawn_off{0}, trans_old{0}, no_rows{0};
};
inline ClothCensus g_cloth_census;

// S112 CLOTHMISS (docs\research\s112\CLOTHMISS.md): the front end's cloth classification, counted whole. Every chunk of a cloth effect the item loop walks is counted ("cloth chunks
// walked"); each takes one of ClothChunkRule's four outcomes (a chunk of a cloth piece) or "of a plain piece, drawn skinned" (a cloth effect on a piece with no cloth model: its +612
// stays 1 from the model init, so the game draws it skinned by the palette). A walked chunk with neither is a miss: "cloth meshes no rule N" (a report SHORTFALL, src\launcher\
// report_facts.inc phrase "no rule"), the first kClothMissNamed distinct ones named (engine object, frame object, pac, key, the cloth piece id of the object's rows or 0). v0.5.1's
// fault was such a miss: a test before the rule ("live = not viewer space") that no game frame passed, so the jacket drew the palette pose with all four outcomes at 0.
// The cloth effects: the model build tests ych_cloth and ych_cloth_flex (sub_82BDB460, the ych_gear / ych_gear_flex swap at +396); ych_cloth_trans keeps its own pair. The shader
// registry has these three yCh_cloth* effects and no other.
inline bool ClothEffectAny(const std::string& effect) { return ClothEffectIs(effect, "ych_cloth") || ClothEffectIs(effect, "ych_cloth_flex") || ClothEffectIs(effect, "ych_cloth_trans"); }
inline constexpr uint32_t kClothMissNamed = 4;
struct ClothMissName { uint32_t engine = 0, object = 0, piece = 0; int key = 0; std::string pac; };
struct ClothMissCensus {
  std::atomic<uint64_t> walked{0}, plain{0}, meshes{0};
  std::atomic<uint32_t> named{0};   // entries of `first` filled (a full list never takes the lock again)
  std::mutex mu;                    // guards `first`
  ClothMissName first[kClothMissNamed];
};
inline ClothMissCensus g_cloth_miss;
inline void NoteClothMiss(uint32_t engine, uint32_t object, const std::string& pac, int key, uint32_t piece) {
  g_cloth_miss.meshes.fetch_add(1, std::memory_order_relaxed);
  if (g_cloth_miss.named.load(std::memory_order_acquire) >= kClothMissNamed) return;
  std::lock_guard<std::mutex> lock(g_cloth_miss.mu);
  const uint32_t n = g_cloth_miss.named.load(std::memory_order_relaxed);
  for (uint32_t i = 0; i < n; ++i) {
    const ClothMissName& f = g_cloth_miss.first[i];
    if (f.engine == engine && (engine != 0 || f.object == object) && f.key == key && f.pac == pac) return;   // the same mesh source again (the engine object is stable across frames)
  }
  if (n >= kClothMissNamed) return;
  ClothMissName& f = g_cloth_miss.first[n];
  f.engine = engine, f.object = object, f.piece = piece, f.key = key, f.pac = pac;
  g_cloth_miss.named.store(n + 1, std::memory_order_release);
}
inline std::string ClothMissText() {
  const auto u = [](const std::atomic<uint64_t>& a) { return std::to_string((unsigned long long)a.load(std::memory_order_relaxed)); };
  std::lock_guard<std::mutex> lock(g_cloth_miss.mu);
  std::string s = ", cloth chunks walked " + u(g_cloth_miss.walked) + " (of a plain piece, drawn skinned " + u(g_cloth_miss.plain) + "), cloth meshes no rule " + u(g_cloth_miss.meshes);
  const uint32_t n = g_cloth_miss.named.load(std::memory_order_relaxed);
  for (uint32_t i = 0; i < n && i < kClothMissNamed; ++i) {
    const ClothMissName& f = g_cloth_miss.first[i];
    char b[64];
    std::snprintf(b, sizeof b, "%sengine 0x%08X obj %u pac ", i ? "; " : " (first: ", unsigned(f.engine), unsigned(f.object));
    s += b;
    s += f.pac.empty() ? std::string("-") : f.pac;
    std::snprintf(b, sizeof b, " key %d piece %u", f.key, unsigned(f.piece));
    s += b;
  }
  if (n) s += ")";
  return s;
}
inline std::string ClothCensusText() {
  const auto u = [](const std::atomic<uint64_t>& a) { return std::to_string((unsigned long long)a.load(std::memory_order_relaxed)); };
  return "[scene][cloth] parts read " + u(g_cloth_census.parts_read) + " (unreadable " + u(g_cloth_census.parts_unreadable) + ", pieces with cloth off " + u(g_cloth_census.cloth_off) + "), rows written " + u(g_cloth_census.rows_written) +
         ", meshes drawn from rows " + u(g_cloth_census.drawn) + ", drawn skinned with cloth off " + u(g_cloth_census.drawn_off) + ", cloth_trans drawn as v0.5.0 " + u(g_cloth_census.trans_old) +
         ", cloth on without rows drawn as v0.5.0 " + u(g_cloth_census.no_rows) + ClothMissText();   // S112 CLOTHMISS: + walked / plain piece / no rule (first: ...)
}

// TEST ONLY (tools\scene\cloth_rows_unit.cpp): 1 (--plant cloth_rigid) = PoseClothFromRows leaves the bind vertices as they are and reports success (the old rigid pose); 2 (--plant
// rows_mirrored) = the rows take the viewer mirror (y negated: the v0.5.2-pre rule that put the jacket below the floor, run 7452); 3 (--plant cloth_gate, S112 CLOTHMISS) = ClothItemStep
// closes a gate before the rule, as v0.5.1's "live = not viewer space" test did in every game frame (PickClothChunk: every pass); 4 (tools\scene\piece_cast_unit.cpp --plant cloth_cast_identity,
// S112 CLOTHSHADOW review) = live_maps.h LiveMapsHook::ClothCastSlot is the identity (the casters' rows then draw the cast cloth y-mirrored); 5 (tools\scene\piece_cast_unit.cpp --plant
// cloth_push_each, S112 CLOTHPUSH) = front_end_cloth.h FrontEnd::ClothPosedRange ignores the Record's poses (every ask poses and pushes again: two copies a frame). The game never sets it.
inline std::atomic<int> g_cloth_plant{0};

// The writer: one part's vertices (6 floats each: position xyz, normal xyz) appended under one row.
inline void AppendClothPart(std::vector<ClothPart>& parts, std::vector<ClothVertex>& verts, uint32_t object, uint32_t piece_id, uint32_t part, const float* pv, size_t count) {
  ClothPart r;
  r.object = object, r.piece_id = piece_id, r.part = part, r.first = uint32_t(verts.size()), r.count = uint32_t(count);
  for (size_t k = 0; k < count; ++k) {
    ClothVertex v;
    for (int c = 0; c < 3; ++c) v.pos[c] = pv[6 * k + c], v.nrm[c] = pv[6 * k + 3 + c];
    verts.push_back(v);
  }
  parts.push_back(r);
}

// A parsed section pair is usable when every row's layout is known and its run lies inside the pool.
inline bool ClothRowsValid(const std::vector<ClothPart>& parts, size_t pool) {
  for (const ClothPart& p : parts)
    if (p.layout != kClothPartLayout || p.object == 0 || uint64_t(p.first) + p.count > pool) return false;
  return true;
}

// rf_wrestlers: the rows of the body with engine object `engine` -> the frame (frame object index `object`), with their own copy of the vertices.
inline uint32_t CarryClothRows(const std::vector<ClothPart>& parts, const std::vector<ClothVertex>& pool, uint32_t engine, uint32_t object, std::vector<ClothFrameRow>& rows, std::vector<ClothVertex>& verts) {
  uint32_t n = 0;
  for (const ClothPart& p : parts) {
    if (p.object != engine || p.layout != kClothPartLayout || uint64_t(p.first) + p.count > pool.size()) continue;   // a row of an unknown layout or past the pool: not carried (ClothDraw::NoRows)
    ClothFrameRow r;
    r.object = object, r.piece_id = p.piece_id, r.part = p.part, r.first = uint32_t(verts.size()), r.count = p.count;
    verts.insert(verts.end(), pool.begin() + p.first, pool.begin() + p.first + p.count);
    rows.push_back(r);
    ++n;
  }
  return n;
}

inline const ClothFrameRow* FindClothRow(const std::vector<ClothFrameRow>& rows, uint32_t object, uint32_t piece_id, uint32_t part) {
  for (const ClothFrameRow& r : rows)
    if (r.object == object && r.piece_id == piece_id && r.part == part) return &r;
  return nullptr;
}

// Does the row feed every vertex of a chunk whose vertices came from the file's vertices `src`?
inline bool ClothRowFits(const ClothFrameRow* row, const std::vector<uint32_t>& src) {
  if (!row || src.empty()) return false;
  for (uint32_t s : src)
    if (s >= row->count) return false;
  return true;
}

// S112 TASSELS2 (docs\research\s112\TASSELS2.md, review): the front end's key of one chunk (both loops): its piece id when it is a cloth chunk of a cloth piece, else 0 (the palette pose).
// No frame-space input: every frame the game builds is in the viewer's space (record_frame.cpp BuildFrame converts a Live record), so the v0.5.1 test "live = not viewer space" never
// passed in the game and no cloth chunk ever reached the rows. A frame without rows (a viewer record) gets ClothDraw::NoRows, i.e. the CPU pose it always had.
inline uint32_t ClothChunkKey(bool cloth, int src_key) { return cloth && ClothPieceKey(src_key) ? uint32_t(src_key) : 0u; }

inline ClothDraw ClothChunkRule(const std::vector<ClothFrameRow>& rows, uint32_t object, uint32_t piece_id, uint32_t part, const std::vector<uint32_t>& src, const std::string& effect) {
  if (ClothRowFits(FindClothRow(rows, object, piece_id, part), src)) return ClothDraw::Rows;
  if (FindClothRow(rows, object, piece_id, kClothOffPart)) return ClothOffDrawsSkinned(effect) ? ClothDraw::Skinned : ClothDraw::OldPose;
  return ClothDraw::NoRows;
}

// S112 CLOTHSHADOW (docs\research\s112\CLOTHSHADOW.md): THE pick every pass makes for a cloth chunk, so the colour pass (front_end.cpp, both loops) and the caster passes (live_maps.h
// LiveMapsHook::CasterClothRow: RecordShadow, MeasureCasters, RecordRim, MeasureRimDepth, RecordPlane) draw one pose per frame: the chunk's key (ClothChunkKey), its rule (ClothChunkRule) and, for
// ClothDraw::Rows, its row. key 0 = not a cloth chunk of a cloth piece (the caller's own pose). The game draws one pose in its passes too: the cloth part draw sub_82C189F0 repoints the part's stream
// slot at the posed copy while the cloth is on, and the cloth model's class (vtable 0x820218F8) has the shadow (+188) and rim (+196) draws of any model.
struct ClothChunkPick {
  uint32_t key = 0;                     // the piece id the rows name it by (0 = not a cloth chunk of a cloth piece)
  ClothDraw draw = ClothDraw::NoRows;   // the rule's outcome (meaningful when key != 0)
  const ClothFrameRow* row = nullptr;   // the row the chunk is drawn from: set exactly when draw == Rows
};
inline ClothChunkPick PickClothChunk(const std::vector<ClothFrameRow>& rows, uint32_t object, bool cloth, int src_key, uint32_t part, const std::vector<uint32_t>& src, const std::string& effect) {
  ClothChunkPick p;
  p.key = g_cloth_plant.load(std::memory_order_relaxed) == 3 ? 0u : ClothChunkKey(cloth, src_key);   // (plant 3, TEST ONLY: v0.5.1's gate before the rule, in every pass)
  if (!p.key) return p;
  p.draw = ClothChunkRule(rows, object, p.key, part, src, effect);
  if (p.draw == ClothDraw::Rows) p.row = FindClothRow(rows, object, p.key, part);
  return p;
}

// S112 CLOTHMISS: the cloth piece id of an object's own rows (0 = none), the piece a miss is named with.
inline uint32_t ClothRowsPiece(const std::vector<ClothFrameRow>& rows, uint32_t object) {
  for (const ClothFrameRow& r : rows)
    if (r.object == object && ClothPieceKey(int(r.piece_id))) return r.piece_id;
  return 0;
}

// S112 CLOTHMISS: the front end's item-loop step for one mesh (FrontEnd::Record): the walk count, the chunk's pick (PickClothChunk: key + rule, the same one the pose loop and the caster
// passes take) and its outcome count (counted here only, once per chunk a frame), the plain-piece count. true = a miss (a walked cloth-effect chunk that took none of the five outcomes):
// the caller names it (NoteClothMiss, with the engine object only it can join). `chunk` / `cloth` = the mesh's ModelData flags, `effect` = its material effect (null = no material),
// `part` / `src` = its draw part and file vertices.
inline bool ClothItemStep(bool chunk, bool cloth, const std::string* effect, int src_key, const std::vector<ClothFrameRow>& rows, uint32_t object, uint32_t part, const std::vector<uint32_t>& src) {
  const bool walked = cloth || (chunk && effect && ClothEffectAny(*effect));   // `cloth` (set only on a chunk, by the prefix test IsClothEffect) is walked whatever its name: every chunk the rule sees is in the walk
  if (walked) g_cloth_miss.walked.fetch_add(1, std::memory_order_relaxed);
  const ClothChunkPick pick = PickClothChunk(rows, object, cloth, src_key, part, src, effect ? *effect : std::string());   // S112 CLOTHSHADOW: the one rule
  if (pick.key) {
    const ClothDraw cd = pick.draw;
    (cd == ClothDraw::Rows ? g_cloth_census.drawn : cd == ClothDraw::Skinned ? g_cloth_census.drawn_off : cd == ClothDraw::OldPose ? g_cloth_census.trans_old : g_cloth_census.no_rows)
        .fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  if (!walked) return false;
  if (!ClothPieceKey(src_key)) { g_cloth_miss.plain.fetch_add(1, std::memory_order_relaxed); return false; }   // no cloth model for this piece: the game's palette pose, classified
  return true;
}

// S112 TASSELS2 round 2 (check 7452: the robe invisible): THE SPACE A POSED CLOTH CHUNK ENTERS THE DRAW IN is the game's file space (-Y up), the space every character effect takes
// (char_effects.cpp ResolveChar "Space": the bone rows and the view-projection mirror Y once by CharCtx::mirror; a CPU-posed cloth chunk's position goes in as it is). Both poses end there:
//  - the palette pose (PoseClothFromPalette) skins the bind vertices (the loader's viewer space) by the frame's palette (BuildFrame's S X S: viewer space) and then negates y (`mir` -1 in
//    every frame the game builds): file space;
//  - the game's rows are its own world positions, already in file space: they go in AS THEY ARE (no mirror). The y-negated rows of the TASSELS2 review put the jacket mirrored below the floor.
// PoseClothFromRows: vertex i = the game's vertex src[i] (position and normal). false = no usable row: `posed` is left as it is (the caller then takes the palette pose).
template <class V>
inline bool PoseClothFromRows(const ClothFrameRow* row, const std::vector<ClothVertex>& pool, const std::vector<uint32_t>& src, std::vector<V>& posed) {
  if (!ClothRowFits(row, src) || posed.size() != src.size() || uint64_t(row->first) + row->count > pool.size()) return false;
  const int plant = g_cloth_plant.load(std::memory_order_relaxed);
  if (plant == 1) return true;   // the planted twin: the bind vertices stay (the old rigid picture)
  const float y = plant == 2 ? -1.f : 1.f;   // plant 2: the review's mirrored rows
  for (size_t i = 0; i < posed.size(); ++i) {
    const ClothVertex& g = pool[size_t(row->first) + src[i]];
    posed[i].pos[0] = g.pos[0], posed[i].pos[1] = y * g.pos[1], posed[i].pos[2] = g.pos[2];
    posed[i].normal[0] = g.nrm[0], posed[i].normal[1] = y * g.nrm[1], posed[i].normal[2] = g.nrm[2];
  }
  return true;
}

// The palette pose of a cloth chunk (moved from front_end.cpp FrontEnd::Record unchanged, so the unit compares the two poses): each vertex skinned by its weights over `slots` (the chunk's
// palette slots, world included, row vectors; a node outside `nodes` takes slot 0), then y times `mir` (-1 in a viewer-space frame: into the file space the draw takes).
template <class V, class Nodes, class Mat>
inline void PoseClothFromPalette(std::vector<V>& posed, const Nodes& nodes, const std::vector<Mat>& slots, float mir) {
  if (slots.empty()) return;
  for (V& v : posed) {
    float p[3] = {0, 0, 0}, n[3] = {0, 0, 0}, wsum = 0;
    for (int k = 0; k < 4; ++k) {
      const float w = v.weights[k];
      if (!(w > 0.f)) continue;
      size_t sl = 0;
      while (sl < size_t(nodes.size()) && nodes[sl] != v.bones[k]) ++sl;
      if (sl >= slots.size()) sl = 0;
      const Mat& M = slots[sl];
      for (int c = 0; c < 3; ++c) {
        p[c] += w * (v.pos[0] * M[size_t(c)] + v.pos[1] * M[size_t(4 + c)] + v.pos[2] * M[size_t(8 + c)] + M[size_t(12 + c)]);
        n[c] += w * (v.normal[0] * M[size_t(c)] + v.normal[1] * M[size_t(4 + c)] + v.normal[2] * M[size_t(8 + c)]);
      }
      wsum += w;
    }
    if (!(wsum > 0.f)) continue;
    v.pos[0] = p[0], v.pos[1] = mir * p[1], v.pos[2] = p[2];
    v.normal[0] = n[0], v.normal[1] = mir * n[1], v.normal[2] = n[2];
  }
}

}  // namespace rdr_scene
