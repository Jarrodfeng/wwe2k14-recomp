// body-scale: none (the cloth rows are the game's world positions, already scaled by the game; no palette is built here)  [S103 RGF: body_scale_feed_lint.py]
// S112 TASSELS (docs\research\s112\TASSELS.md): offline proof of the cloth rows. 0 game runs, no game files: a fake guest, a fake record, the pure headers (the shipped code).
//   1. the latch read (scene_live\cloth_read.h): a cloth instance (inst +8 = its model) of a model with 3 parts, part 1 without a deformer entry: 2 parts, each vertex's position and normal
//      from the float4 arrays (+8 / +12), big-endian; the record path's instance (the descriptor's model, byte +39 = 0) reads the same; a non-cloth instance reads nothing;
//      an unreadable array drops the piece (no rows, never a guess);
//   2. the record: sections 74 / 75 round trip (renderer_scene\record_io.cpp), and an old record has none;
//   3. the frame: CarryClothRows takes only the rows of the body's engine object;
//   4. the pose (front end): a chunk whose vertices came from file vertices {2, 0} gets the game's vertices 2 and 0; no row / a vertex past the row = false (no usable row);
//   5. the chunk rule (both front-end loops): rows / the cloth-off palette pose / v0.5.0's pose for anything else, never a hole.
// Planted twin (--plant cloth_rigid; exit 0 = the twin was caught): PoseClothFromRows keeps the bind vertices (the old rigid pose): check "pose.rows" must fail.
// Build: tools\scene\build_cloth_rows_unit.ps1   Run: out\tools\cloth_rows_unit.exe [--plant cloth_rigid]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../src/renderer_scene/cloth_rows.h"
#include "../../src/renderer_scene/record_io.h"
#include "../../src/scene_live/cloth_read.h"

static int g_fail = 0;
static std::vector<std::string> g_failed;
static void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++g_fail, g_failed.push_back(what);
}

namespace {

std::map<uint32_t, uint8_t> g_mem;   // the fake guest, byte by byte
uint32_t g_unreadable = 0;           // an address whose read fails (0 = none)

void PutBe32(uint32_t a, uint32_t v) {
  for (int i = 0; i < 4; ++i) g_mem[a + uint32_t(i)] = uint8_t(v >> (24 - 8 * i));
}
void PutBeF(uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  PutBe32(a, v);
}
bool FakeRead(uint32_t a, void* d, size_t n) {
  uint8_t* o = static_cast<uint8_t*>(d);
  for (size_t i = 0; i < n; ++i) {
    if (g_unreadable && a + uint32_t(i) == g_unreadable) return false;
    const auto it = g_mem.find(a + uint32_t(i));
    if (it == g_mem.end()) return false;
    o[i] = it->second;
  }
  return true;
}

struct V { float pos[3] = {0, 0, 0}; float normal[3] = {0, 0, 0}; };

float PosOf(uint32_t part, uint32_t k, int c) { return float(100 * part + 10 * k + c) + 0.5f; }
float NrmOf(uint32_t part, uint32_t k, int c) { return -float(100 * part + 10 * k + c) - 0.25f; }

// A cloth model at 0x40000000: 3 parts, parts 0 and 2 with entries (3 and 2 vertices), part 1 without.
constexpr uint32_t kModel = 0x40000000, kTable = 0x40001000, kInstCloth = 0x40002000, kInstPlain = 0x40002100, kInstRecord = 0x40002200;
void BuildGuest() {
  g_mem.clear();
  PutBe32(kModel + 372, 3);
  PutBe32(kModel + 912, kTable);
  PutBe32(kModel + 612, 0);   // cloth on: the game draws the arrays
  const uint32_t counts[3] = {3, 0, 2};
  for (uint32_t p = 0; p < 3; ++p) {
    if (!counts[p]) { PutBe32(kTable + 4 * p, 0); continue; }
    const uint32_t e = 0x40010000 + 0x1000 * p, desc = e + 0x100, pos = e + 0x200, nrm = e + 0x600;
    PutBe32(kTable + 4 * p, e);
    PutBe32(e + 4, desc), PutBe32(e + 8, pos), PutBe32(e + 12, nrm);
    PutBe32(desc, counts[p]);
    for (uint32_t k = 0; k < counts[p]; ++k) {
      for (int c = 0; c < 3; ++c) PutBeF(pos + 16 * k + 4 * uint32_t(c), PosOf(p, k, c)), PutBeF(nrm + 16 * k + 4 * uint32_t(c), NrmOf(p, k, c));
      PutBeF(pos + 16 * k + 12, 1.f), PutBeF(nrm + 16 * k + 12, 0.f);
    }
  }
  // sub_8259E720: inst +8 = the cloth model on both cloth paths, inst +0 = the same model; +39 = 1 only when the instance built (owns) it (+0x220), 0 when it took the
  // descriptor's prebuilt one (entry +12, the factory sub_8271EF80 +0xA24 on the record path: +0x1B8 / +0x1BC). The game's cloth test is [inst+8] != 0 (sub_8259D6E8 / sub_8259D748).
  PutBe32(kInstCloth + 8, kModel), PutBe32(kInstCloth + 36, 0x00010001u);   // owned: byte +37 = 1 (the spring mode byte), byte +39 = 1
  PutBe32(kInstPlain + 8, 0), PutBe32(kInstPlain + 36, 0x00010000u);        // no cloth model, byte +39 = 0
  PutBe32(kInstRecord + 8, kModel), PutBe32(kInstRecord + 36, 0x00010000u); // the record path: the descriptor's cloth model, byte +39 = 0 (not owned)
}

}  // namespace

int main(int argc, char** argv) {
  std::string plant;
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) plant = argv[++i];
  if (!plant.empty() && plant != "cloth_rigid") { std::printf("usage: cloth_rows_unit [--plant cloth_rigid]\n"); return 2; }
  if (plant == "cloth_rigid") rdr_scene::g_cloth_plant.store(1);
  using namespace rdr_scene;

  // ---- 1. the latch read ----
  BuildGuest();
  std::vector<scene_inputs::ClothPartRead> parts;
  scene_inputs::ReadPieceCloth(&FakeRead, kInstCloth, 10500, parts);
  bool vals = parts.size() == 2 && parts[0].part == 0 && parts[1].part == 2 && parts[0].piece_id == 10500 && parts[0].pv.size() == 18 && parts[1].pv.size() == 12;
  for (size_t i = 0; vals && i < parts.size(); ++i)
    for (uint32_t k = 0; vals && k < parts[i].pv.size() / 6; ++k)
      for (int c = 0; c < 3; ++c) vals = vals && parts[i].pv[6 * k + uint32_t(c)] == PosOf(parts[i].part, k, c) && parts[i].pv[6 * k + 3 + uint32_t(c)] == NrmOf(parts[i].part, k, c);
  Check(vals, "read.parts: a cloth instance gives its deformer parts (part 1 has no entry), each vertex's position and normal from the big-endian float4 arrays");
  std::vector<scene_inputs::ClothPartRead> none;
  scene_inputs::ReadPieceCloth(&FakeRead, kInstPlain, 10000, none);
  Check(none.empty(), "read.not_cloth: an instance with no cloth model (inst +8 = 0) reads no cloth");
  std::vector<scene_inputs::ClothPartRead> plain;
  scene_inputs::ReadPieceCloth(&FakeRead, kInstPlain, 10501, plain);   // slots 6-8: a cloth-table piece on a plain model (+612 = 1 from the model init, never toggled)
  Check(plain.size() == 1 && plain[0].piece_id == 10501 && plain[0].part == kClothOffPart && plain[0].pv.empty(),
        "read.plain_cloth_piece: a 10500 / 10501 piece with no cloth model (a character in slots 6-8) gives the off marker: the game draws it like cloth off");
  std::vector<scene_inputs::ClothPartRead> rec;
  scene_inputs::ReadPieceCloth(&FakeRead, kInstRecord, 10500, rec);
  Check(rec.size() == 2 && rec[0].part == 0 && rec[1].part == 2, "read.record_path: an instance holding the descriptor's prebuilt cloth model (inst +8 set, byte +39 = 0) gives its parts");
  PutBe32(kModel + 612, 1);   // the character's cloth is off (sub_82647980 +0x20): the game draws the part's original stream, not these arrays (sub_82C189F0 0x82C18A84..0x82C18A8C)
  std::vector<scene_inputs::ClothPartRead> off;
  scene_inputs::ReadPieceCloth(&FakeRead, kInstCloth, 10500, off);
  Check(off.size() == 1 && off[0].piece_id == 10500 && off[0].part == kClothOffPart && off[0].pv.empty(),
        "read.cloth_off: a cloth model whose +612 is set (cloth off) gives one off marker for the piece and no vertices, never the stale arrays");
  PutBe32(kModel + 612, 0);
  g_unreadable = 0x40010000 + 0x2000 + 0x600 + 16;   // part 2's normal array, vertex 1
  std::vector<scene_inputs::ClothPartRead> bad;
  scene_inputs::ReadPieceCloth(&FakeRead, kInstCloth, 10500, bad);
  Check(bad.empty(), "read.unreadable: an unreadable array drops the whole piece (no rows: ClothDraw::NoRows, never a guess)");
  g_unreadable = 0;

  // ---- 2. the record ----
  {
    SceneTables t;
    for (const auto& p : parts) AppendClothPart(t.cloth_parts, t.cloth_verts, 0x30000000u, p.piece_id, p.part, p.pv.data(), p.pv.size() / 6);
    const std::vector<uint8_t> bytes = SerializeRecord(t);
    SceneTables u;
    std::string err;
    const bool ok = ParseRecord(bytes.data(), bytes.size(), u, err);
    Check(ok && u.cloth_parts.size() == 2 && u.cloth_verts.size() == 5 && u.cloth_parts[1].part == 2 && u.cloth_parts[1].first == 3 && u.cloth_parts[1].count == 2 &&
              u.cloth_verts[4].pos[2] == PosOf(2, 1, 2) && u.cloth_verts[4].nrm[0] == NrmOf(2, 1, 0), "record.roundtrip: sections 74 / 75 round trip");
    SceneTables v;
    const std::vector<uint8_t> old = SerializeRecord(v);
    SceneTables w;
    Check(ParseRecord(old.data(), old.size(), w, err) && w.cloth_parts.empty() && w.cloth_verts.empty(), "record.old: a record without sections 74 / 75 has no cloth rows");

    // ---- 3. the frame ----
    std::vector<ClothPart> two = u.cloth_parts;
    std::vector<ClothVertex> pool = u.cloth_verts;
    AppendClothPart(two, pool, 0x30000400u, 10500, 0, parts[0].pv.data(), 3);   // another body's part 0
    std::vector<ClothFrameRow> rows;
    std::vector<ClothVertex> fverts;
    const uint32_t n = CarryClothRows(two, pool, 0x30000000u, 7, rows, fverts);
    Check(n == 2 && rows.size() == 2 && fverts.size() == 5 && rows[0].object == 7 && FindClothRow(rows, 7, 10500, 2) == &rows[1] && FindClothRow(rows, 7, 10501, 2) == nullptr,
          "frame.carry: only the body's own rows reach the frame, found by (object, piece, part)");

    // ---- 4. the pose ----
    const ClothFrameRow* r2 = FindClothRow(rows, 7, 10500, 2);
    std::vector<V> posed(2);
    for (V& x : posed) x.pos[0] = x.pos[1] = x.pos[2] = 9999.f;   // the bind vertices
    const std::vector<uint32_t> src = {1, 0};
    const bool got = PoseClothFromRows(r2, fverts, src, 1.f, posed);
    Check(got && posed[0].pos[0] == PosOf(2, 1, 0) && posed[0].pos[1] == PosOf(2, 1, 1) && posed[1].pos[2] == PosOf(2, 0, 2) && posed[1].normal[1] == NrmOf(2, 0, 1),
          "pose.rows: a cloth chunk is drawn from the game's vertices of its file vertex indices (never the bind pose)");
    std::vector<V> posed2(1);
    Check(!PoseClothFromRows(nullptr, fverts, std::vector<uint32_t>{0}, 1.f, posed2), "pose.no_row: no row = no usable row (false)");
    Check(!PoseClothFromRows(r2, fverts, std::vector<uint32_t>{2}, 1.f, posed2), "pose.past_row: a file vertex past the row's count = no usable row (false)");

    // ---- 5. the chunk rule (front end, both loops): rows / the cloth-off draw / v0.5.0's pose ----
    std::vector<ClothPart> offp;
    std::vector<ClothVertex> offv;
    AppendClothPart(offp, offv, 0x30000800u, 10500, kClothOffPart, nullptr, 0);   // the latch's off marker, through the record writer and the carry
    std::vector<ClothFrameRow> orows;
    std::vector<ClothVertex> overts;
    CarryClothRows(offp, offv, 0x30000800u, 9, orows, overts);
    const std::vector<uint32_t> s0 = {0, 1};
    Check(ClothChunkRule(orows, 9, 10500, 0, s0, "yCh_cloth") == ClothDraw::Skinned && ClothChunkRule(orows, 9, 10500, 3, s0, "yCh_cloth_flex") == ClothDraw::Skinned,
          "rule.off_gear: cloth off, a yCh_cloth / yCh_cloth_flex part is drawn skinned by the palette (the game's ych_gear / ych_gear_flex swap at +396)");
    Check(ClothChunkRule(orows, 9, 10500, 0, s0, "yCh_cloth_trans") == ClothDraw::OldPose,
          "rule.off_trans: cloth off, a yCh_cloth_trans part (its own effect in the game: vertex variant [L], MARGIN) draws what v0.5.0 drew, the CPU palette pose, never a hole");
    Check(ClothChunkRule(rows, 7, 10500, 2, std::vector<uint32_t>{1, 0}, "yCh_cloth") == ClothDraw::Rows, "rule.rows: cloth on with a fitting row: the game's vertices");
    Check(ClothChunkRule(rows, 7, 10500, 5, s0, "yCh_cloth") == ClothDraw::NoRows && ClothChunkRule(orows, 8, 10500, 0, s0, "yCh_cloth") == ClothDraw::NoRows,
          "rule.no_rows: cloth on with no fitting row and no off marker for the body (or another body's marker) = v0.5.0's pose, counted apart, never a hole");
  }

  if (!plant.empty()) {
    const bool caught = std::find(g_failed.begin(), g_failed.end(), std::string("pose.rows: a cloth chunk is drawn from the game's vertices of its file vertex indices (never the bind pose)")) != g_failed.end();
    std::printf("cloth_rows_unit: plant %s %s\n", plant.c_str(), caught ? "CAUGHT (pose.rows failed)" : "NOT CAUGHT");
    return caught ? 0 : 1;
  }
  std::printf("cloth_rows_unit: %s\n", g_fail ? "FAILED" : "all checks passed");
  return g_fail ? 1 : 0;
}
