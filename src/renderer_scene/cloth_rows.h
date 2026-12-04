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
// to the frame by the body's engine object, and the front end draws a yCh_cloth* chunk of a LIVE frame from them (ClothChunkRule). A live cloth chunk is never a hole where v0.5.0
// drew something (the main session, S112): with no usable rows it gets v0.5.0's CPU palette pose (the report's rigid fan, so each such case is counted apart on the census line).
#pragma once
#include <atomic>
#include <cstdint>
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
inline std::string ClothCensusText() {
  const auto u = [](const std::atomic<uint64_t>& a) { return std::to_string((unsigned long long)a.load(std::memory_order_relaxed)); };
  return "[scene][cloth] parts read " + u(g_cloth_census.parts_read) + " (unreadable " + u(g_cloth_census.parts_unreadable) + ", pieces with cloth off " + u(g_cloth_census.cloth_off) + "), rows written " + u(g_cloth_census.rows_written) +
         ", meshes drawn from rows " + u(g_cloth_census.drawn) + ", drawn skinned with cloth off " + u(g_cloth_census.drawn_off) + ", cloth_trans drawn as v0.5.0 " + u(g_cloth_census.trans_old) +
         ", cloth on without rows drawn as v0.5.0 " + u(g_cloth_census.no_rows);
}

// TEST ONLY (tools\scene\cloth_rows_unit.cpp --plant cloth_rigid): PoseClothFromRows leaves the bind vertices as they are and reports success (the old rigid pose). The game never sets it.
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

inline ClothDraw ClothChunkRule(const std::vector<ClothFrameRow>& rows, uint32_t object, uint32_t piece_id, uint32_t part, const std::vector<uint32_t>& src, const std::string& effect) {
  if (ClothRowFits(FindClothRow(rows, object, piece_id, part), src)) return ClothDraw::Rows;
  if (FindClothRow(rows, object, piece_id, kClothOffPart)) return ClothOffDrawsSkinned(effect) ? ClothDraw::Skinned : ClothDraw::OldPose;
  return ClothDraw::NoRows;
}

// The front end's pose of a cloth chunk: vertex i = the game's vertex src[i] (position and normal), y times `mir` (the viewer-space mirror; 1 for a live frame).
// false = no usable row: `posed` is left as it is (the front end calls it only for ClothDraw::Rows; every other outcome takes the palette pose).
template <class V>
inline bool PoseClothFromRows(const ClothFrameRow* row, const std::vector<ClothVertex>& pool, const std::vector<uint32_t>& src, float mir, std::vector<V>& posed) {
  if (!ClothRowFits(row, src) || posed.size() != src.size() || uint64_t(row->first) + row->count > pool.size()) return false;
  if (g_cloth_plant.load(std::memory_order_relaxed) == 1) return true;   // the planted twin: the bind vertices stay (the old rigid picture)
  for (size_t i = 0; i < posed.size(); ++i) {
    const ClothVertex& g = pool[size_t(row->first) + src[i]];
    posed[i].pos[0] = g.pos[0], posed[i].pos[1] = mir * g.pos[1], posed[i].pos[2] = g.pos[2];
    posed[i].normal[0] = g.nrm[0], posed[i].normal[1] = mir * g.nrm[1], posed[i].normal[2] = g.nrm[2];
  }
  return true;
}

}  // namespace rdr_scene
