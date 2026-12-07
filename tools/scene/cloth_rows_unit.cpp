// body-scale: none (the cloth rows are the game's world positions, already scaled by the game; no palette is built here)  [S103 RGF: body_scale_feed_lint.py]
// S112 TASSELS (docs\research\s112\TASSELS.md): offline proof of the cloth rows. 0 game runs, no game files: a fake guest, a fake record, the pure headers (the shipped code).
//   1. the latch read (scene_live\cloth_read.h): a cloth instance (inst +8 = its model) of a model with 3 parts, part 1 without a deformer entry: 2 parts, each vertex's position and normal
//      from the float4 arrays (+8 / +12), big-endian; the record path's instance (the descriptor's model, byte +39 = 0) reads the same; a non-cloth instance reads nothing;
//      an unreadable array drops the piece (no rows, never a guess);
//   2. the record: sections 74 / 75 round trip (renderer_scene\record_io.cpp), and an old record has none;
//   3. the frame: CarryClothRows takes only the rows of the body's engine object;
//   4. the pose (front end): a chunk whose vertices came from file vertices {2, 0} gets the game's vertices 2 and 0; no row / a vertex past the row = false (no usable row);
//   5. the chunk rule (both front-end loops): rows / the cloth-off palette pose / v0.5.0's pose for anything else, never a hole.
//   6. S112 TASSELS2 (review): the front end's chunk key (cloth_rows.h ClothChunkKey) has no frame-space input: every frame the game builds is in the viewer's space (record_frame.cpp
//      BuildFrame sets viewer_space = true for a Live record too), so a "live = not viewer space" test kept every cloth chunk of the game off the rows (v0.5.1: all four draw counters 0).
//      Checked on the shipped text of both files (the clrb_unit way: BuildFrame pulls the model cache, it is not linked here).
//   7. S112 TASSELS2 round 2 (check 7452, the robe invisible): the space. A chunk drawn from the rows lands where its palette pose lands (the file space the draw takes): the game's palette G
//      and bind vertices give the reference (bind x G), the frame's palette is BuildFrame's S G S and the loader's bind S b, the palette pose negates y (`mir` -1), the rows go in as they are.
//   8. S112 CLOTHMISS: the front end's item step (cloth_rows.h ClothItemStep): every walked cloth-effect chunk takes one named outcome; one that takes none is counted and named.
// Planted twins (exit 0 = the twin was caught): --plant cloth_rigid: PoseClothFromRows keeps the bind vertices (the old rigid pose), check "pose.rows" must fail; --plant rows_mirrored: the rows
// take y negated (the TASSELS2 review's rule, main before round 2), check "pose.space" must fail; --plant cloth_gate: v0.5.1's fault, a gate before the rule, check "miss.gate" must fail AND
// the census line must show "cloth meshes no rule" non-zero.
// Build: tools\scene\build_cloth_rows_unit.ps1   Run: out\tools\cloth_rows_unit.exe [--plant cloth_rigid|rows_mirrored|cloth_gate]
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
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

struct V { float pos[3] = {0, 0, 0}; float normal[3] = {0, 0, 0}; uint16_t bones[4] = {0, 0, 0, 0}; float weights[4] = {0, 0, 0, 0}; };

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
  if (!plant.empty() && plant != "cloth_rigid" && plant != "rows_mirrored" && plant != "cloth_gate") { std::printf("usage: cloth_rows_unit [--plant cloth_rigid|rows_mirrored|cloth_gate]\n"); return 2; }
  if (plant == "cloth_rigid") rdr_scene::g_cloth_plant.store(1);
  if (plant == "rows_mirrored") rdr_scene::g_cloth_plant.store(2);
  if (plant == "cloth_gate") rdr_scene::g_cloth_plant.store(3);   // S112 CLOTHMISS: v0.5.1's gate before the rule
  const std::string miss_gate = "miss.gate: Savage's 10500 jacket chunk with fitting rows is walked and drawn from the rows: one outcome, no miss";
  bool gate_noted = false;   // (the cloth_gate verdict) the jacket chunk's step reported a miss and the front end's NoteClothMiss counted exactly it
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
    const bool got = PoseClothFromRows(r2, fverts, src, posed);
    Check(got && posed[0].pos[0] == PosOf(2, 1, 0) && posed[0].pos[1] == PosOf(2, 1, 1) && posed[1].pos[2] == PosOf(2, 0, 2) && posed[1].normal[1] == NrmOf(2, 0, 1),
          "pose.rows: a cloth chunk is drawn from the game's vertices of its file vertex indices (never the bind pose)");
    std::vector<V> posed2(1);
    Check(!PoseClothFromRows(nullptr, fverts, std::vector<uint32_t>{0}, posed2), "pose.no_row: no row = no usable row (false)");
    Check(!PoseClothFromRows(r2, fverts, std::vector<uint32_t>{2}, posed2), "pose.past_row: a file vertex past the row's count = no usable row (false)");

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
    // ---- 6. S112 TASSELS2 (review): the chunk key, the frame's space, the mirror ----
    Check(ClothChunkKey(true, 10500) == 10500u && ClothChunkKey(true, 10501) == 10501u && ClothChunkKey(true, 10000) == 0u && ClothChunkKey(false, 10500) == 0u,
          "key.piece: a cloth chunk of piece 10500 / 10501 is keyed by its piece id; a cloth mesh of another piece (Savage's 19714 hair, entry 10000) or a non-cloth mesh is no rows chunk");
    // ---- 9. S112 CLOTHSHADOW: the one pick every pass makes (front end both loops, every caster pass) ----
    const ClothChunkPick pr = PickClothChunk(rows, 7, true, 10500, 2, std::vector<uint32_t>{1, 0}, "yCh_cloth");
    Check(pr.key == 10500u && pr.draw == ClothDraw::Rows && pr.row == FindClothRow(rows, 7, 10500, 2), "pick.rows: a fitting row is picked with its key and rule (the row every pass draws)");
    const ClothChunkPick po = PickClothChunk(orows, 9, true, 10500, 0, s0, "yCh_cloth");
    Check(po.key == 10500u && po.draw == ClothDraw::Skinned && po.row == nullptr, "pick.off: cloth off = the palette pose (no row)");
    const ClothChunkPick pn = PickClothChunk(rows, 7, false, 10500, 2, std::vector<uint32_t>{1, 0}, "yCh_cloth");
    Check(pn.key == 0u && pn.row == nullptr, "pick.none: a mesh that is not a cloth chunk picks nothing (its own pose)");
    {   // ---- 7. round 2: the space a posed chunk enters the draw in ----
      const float c = 0.8660254f, s = 0.5f;   // the game's palette G (row vectors): 30 degrees about z, then a place at (10, -150, 30) (the game's up is -y)
      const std::array<float, 16> G = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 10, -150, 30, 1};
      const float sg[4] = {1, -1, 1, 1};
      std::array<float, 16> VS{};   // BuildFrame's palette row: S G S (rf_wrestlers MirrorY)
      for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) VS[size_t(i * 4 + j)] = sg[i] * sg[j] * G[size_t(i * 4 + j)];
      const float bind[2][3] = {{1, 2, 3}, {-4, -5, 6}}, nb[2][3] = {{0, 0, 1}, {1, 0, 0}};   // the bind vertices in the game's file space
      float ref[2][6];   // the reference: bind x G (the game's own world vertex), normal x G's rotation
      for (int v = 0; v < 2; ++v)
        for (int k = 0; k < 3; ++k) {
          ref[v][k] = bind[v][0] * G[size_t(k)] + bind[v][1] * G[size_t(4 + k)] + bind[v][2] * G[size_t(8 + k)] + G[size_t(12 + k)];
          ref[v][3 + k] = nb[v][0] * G[size_t(k)] + nb[v][1] * G[size_t(4 + k)] + nb[v][2] * G[size_t(8 + k)];
        }
      std::vector<V> pal(2);   // the loader's chunk: viewer space (FinishModel mirrors y), one node
      for (int v = 0; v < 2; ++v) {
        pal[size_t(v)].pos[0] = bind[v][0], pal[size_t(v)].pos[1] = -bind[v][1], pal[size_t(v)].pos[2] = bind[v][2];
        pal[size_t(v)].normal[0] = nb[v][0], pal[size_t(v)].normal[1] = -nb[v][1], pal[size_t(v)].normal[2] = nb[v][2];
        pal[size_t(v)].bones[0] = 5, pal[size_t(v)].weights[0] = 1.f;
      }
      std::vector<V> fromrows = pal;
      PoseClothFromPalette(pal, std::vector<uint16_t>{5}, std::vector<std::array<float, 16>>{VS}, -1.f);   // the front end's palette pose in a game frame (viewer space: mir -1)
      std::vector<ClothPart> gp;
      std::vector<ClothVertex> gv;
      AppendClothPart(gp, gv, 0x30000900u, 10500, 0, &ref[0][0], 2);   // the game's cloth arrays at that pose: its world vertices
      std::vector<ClothFrameRow> grows;
      std::vector<ClothVertex> gverts;
      CarryClothRows(gp, gv, 0x30000900u, 3, grows, gverts);
      const bool posed_ok = PoseClothFromRows(FindClothRow(grows, 3, 10500, 0), gverts, std::vector<uint32_t>{0, 1}, fromrows);
      const auto near = [](const V& a, const float* r) {
        for (int k = 0; k < 3; ++k)
          if (std::fabs(a.pos[k] - r[k]) > 1e-3f || std::fabs(a.normal[k] - r[3 + k]) > 1e-3f) return false;
        return true;
      };
      Check(near(pal[0], ref[0]) && near(pal[1], ref[1]), "pose.palette_space: the palette pose of a game frame ends in the game's file space (bind x G), the space the draw takes");
      Check(posed_ok && near(fromrows[0], ref[0]) && near(fromrows[1], ref[1]),
            "pose.space: a chunk drawn from the rows lands where its palette pose lands (the game's world vertices go in as they are; y-negated rows drew the robe below the floor, run 7452)");
    }
    {
      // __FILE__ = tools\scene\cloth_rows_unit.cpp, RELATIVE to the tree root: unit_cc compiles from the root with relative paths (S115 TREEOBJS,
      // tools\compile\obj_store.py), so the root is "" and the files are read from the current folder (check_units and prove.py run units from the root).
      std::string root = __FILE__;
      for (int up = 0; up < 3; ++up) root = root.substr(0, root.find_last_of("/\\") == std::string::npos ? 0 : root.find_last_of("/\\"));
      const auto text = [&root](const char* rel) { std::ifstream f(root.empty() ? std::string(rel) : root + "/" + rel); std::stringstream s; s << f.rdbuf(); return s.str(); };
      const std::string rf = text("src/renderer_scene/record_frame.cpp"), fe = text("src/renderer_scene/front_end.cpp") + "\n" + text("src/renderer_scene/front_end_cloth.h");   // S112 CLOTHPUSH: the Rows pose's pick is the owner's (front_end_cloth.h, #included by front_end.cpp)
      int both = 0, keyed = 0;
      std::istringstream lines(fe);
      for (std::string ln; std::getline(lines, ln);) {
        const bool k = ln.find("PickClothChunk(") != std::string::npos || ln.find("ClothItemStep(") != std::string::npos;   // S112 CLOTHSHADOW: the pose loop's pick; S112 CLOTHMISS: the item loop's step (it takes the same pick)
        keyed += k ? 1 : 0;
        both += (k || ln.find("ClothChunkKey(") != std::string::npos || ln.find("ClothChunkRule(") != std::string::npos) && ln.find("viewer_space") != std::string::npos ? 1 : 0;
      }
      Check(!rf.empty() && rf.find("out.viewer_space = true;") != std::string::npos, "frame.space: BuildFrame makes every frame (a Live record's too) a viewer-space frame");
      Check(!fe.empty() && keyed == 2 && both == 0,
            "frame.rule: both front-end cloth sites pick a chunk (the pose owner's PickClothChunk, front_end_cloth.h; the item loop's ClothItemStep) and neither reads viewer_space (a live-frame test on it never passes in the game: the v0.5.1 stiff fringe)");
      // S112 CLOTHSHADOW: ONE rule: ClothItemStep (the item loop's census) takes PickClothChunk and never keys or rules a chunk itself
      const std::string cr = text("src/renderer_scene/cloth_rows.h");
      const size_t step_at = cr.find("inline bool ClothItemStep("), step_end = step_at == std::string::npos ? std::string::npos : cr.find("\n}\n", step_at);
      const std::string step = step_end == std::string::npos ? std::string() : cr.substr(step_at, step_end - step_at);
      Check(!step.empty() && step.find("PickClothChunk(") != std::string::npos && step.find("ClothChunkKey(") == std::string::npos && step.find("ClothChunkRule(") == std::string::npos,
            "rule.one: the item loop's step (ClothItemStep) counts the outcome of the one pick (PickClothChunk) the pose loop and the casters take, never a copy of the key or the rule");
      // S112 CLOTHSHADOW: the caster passes take the same pick, never a copy of the rule: live_map_shadow.cpp's CasterClothRow is the one PickClothChunk call (definition + MeasureCasters + RecordShadow = 3
      // CasterClothRow), and RecordRim, RecordPlane and MeasureRimDepth each ask CasterClothRow once; no caster file calls ClothChunkKey / ClothChunkRule itself.
      const auto count = [](const std::string& s, const char* w) { int n = 0; for (size_t at = s.find(w); at != std::string::npos; at = s.find(w, at + 1)) ++n; return n; };
      const std::string sh = text("src/renderer_scene/live_map_shadow.cpp"), rim = text("src/renderer_scene/live_map_rim.cpp"), pl = text("src/renderer_scene/live_map_plane.cpp"), ch = text("src/renderer_scene/live_map_chain.cpp");
      const std::string casters = sh + rim + pl + ch;
      Check(count(sh, "PickClothChunk(") == 1 && count(sh, "CasterClothRow(") == 3 && count(rim, "CasterClothRow(") == 1 && count(pl, "CasterClothRow(") == 1 && count(ch, "CasterClothRow(") == 1 &&
                count(casters, "ClothChunkKey(") == 0 && count(casters, "ClothChunkRule(") == 0,
            "caster.pick: every caster pass (shadow, its fit, rim, its depth fit, plane) draws a cloth chunk by the colour pass's pick (CasterClothRow -> PickClothChunk), never a copy of the rule");
      // S112 CLOTHPUSH: no caster pass poses and pushes a cloth chunk itself: the shadow, rim and plane passes ask the pose owner (CasterClothCast -> StageCtx::cloth, FrontEnd::ClothPosed: the Record's
      // one copy, the colour pass's too: the pose loop and ClothPosed both reach ClothPosedRange); the shadow and rim files push no geometry at all (the plane file's one push is its blur quad)
      Check(count(sh, "CasterClothCast(") == 2 && count(rim, "CasterClothCast(") == 1 && count(pl, "CasterClothCast(") == 1 && count(sh, "ClothPosed(") == 1 && count(sh, "PushGeometry(") == 0 &&
                count(rim, "PushGeometry(") == 0 && count(pl, "PushGeometry(") == 1 && count(fe, "ClothPosedRange(") == 3 && count(fe, "ClothPosedRange(fb, frame, objs[it.object].frame_object, m,") == 1,
            "push.owner: every caster pass draws a Rows cloth chunk from its owner's one pose of the Record (FrontEnd::ClothPosed), never a push of its own; the colour pass asks by the FRAME object (the casters' key)");
    }

    // ---- 8. S112 CLOTHMISS: the item step counts every cloth-effect chunk it walks; each takes one named outcome, a chunk that takes none is a miss (counted, named) ----
    {
      const std::string fx = "yCh_cloth", fx_low = "ych_cloth", fx_gear = "yCh_gear";
      const std::vector<uint32_t> s10 = {1, 0};
      const uint64_t w0 = g_cloth_miss.walked.load(), d0 = g_cloth_census.drawn.load(), m0 = g_cloth_miss.meshes.load();
      const bool gate_miss = ClothItemStep(true, true, &fx, 10500, rows, 7, 2, s10);   // the jacket: body 7's 10500 part 2, a fitting row
      if (gate_miss) NoteClothMiss(0x30000000u, 7, "ch197", 10500, ClothRowsPiece(rows, 7));   // what the front end does with a miss
      gate_noted = gate_miss && g_cloth_miss.meshes.load() == m0 + 1;
      Check(!gate_miss && g_cloth_miss.walked.load() == w0 + 1 && g_cloth_census.drawn.load() == d0 + 1 && g_cloth_miss.meshes.load() == m0, miss_gate.c_str());
      const uint64_t w1 = g_cloth_miss.walked.load(), p1 = g_cloth_miss.plain.load(), m1 = g_cloth_miss.meshes.load();
      Check(!ClothItemStep(true, true, &fx, 10000, rows, 7, 0, s0) && g_cloth_miss.walked.load() == w1 + 1 && g_cloth_miss.plain.load() == p1 + 1 && g_cloth_miss.meshes.load() == m1,
            "miss.plain_piece: a cloth-effect chunk of a plain piece (Savage's 19714 hair, entry 10000: no cloth model, the game draws it skinned) is walked and classified, not a miss");
      Check(!ClothItemStep(false, false, &fx, 10500, rows, 7, 0, s0) && !ClothItemStep(true, false, &fx_gear, 10500, rows, 7, 0, s0) && !ClothItemStep(true, false, nullptr, 10500, rows, 7, 0, s0) &&
                g_cloth_miss.walked.load() == w1 + 1,
            "miss.not_walked: a cloth mesh that is not a chunk, a chunk of another effect and a chunk with no material are not walked and count nothing");
      Check(ClothItemStep(true, false, &fx_low, 10500, rows, 7, 2, s10) && g_cloth_miss.walked.load() == w1 + 2,
            "miss.unclassified: a cloth-piece chunk of a cloth effect the front end did not mark as cloth (the name in another case) takes no outcome: a miss");
      const std::string fx_other = "yCh_cloth_other";   // marked cloth by the front end's prefix test (char_effects.cpp IsClothEffect) but not one of the three names
      const uint64_t w3 = g_cloth_miss.walked.load(), o3 = g_cloth_census.drawn.load() + g_cloth_census.drawn_off.load() + g_cloth_census.trans_old.load() + g_cloth_census.no_rows.load();
      Check(!ClothItemStep(true, true, &fx_other, 10500, rows, 7, 2, s10) && g_cloth_miss.walked.load() == w3 + 1 &&
                g_cloth_census.drawn.load() + g_cloth_census.drawn_off.load() + g_cloth_census.trans_old.load() + g_cloth_census.no_rows.load() == o3 + 1,
            "miss.keyed_walked: every chunk that reaches the rule is walked (the outcomes never outnumber the walk), whatever its effect name");
      const uint64_t m2 = g_cloth_miss.meshes.load();
      NoteClothMiss(0x30000000u, 7, "ch197", 10500, ClothRowsPiece(rows, 7));
      for (int i = 0; i < 5; ++i) NoteClothMiss(0x30000000u, 7, "ch197", 10500, 10500);   // the same chunk, frame after frame
      for (uint32_t o = 20; o < 26; ++o) NoteClothMiss(0, o, "ch197", 10500, 0);             // six objects with no engine join (engine 0)
      const ClothMissName& f0 = g_cloth_miss.first[0];
      const std::string want = ", cloth meshes no rule " + std::to_string((unsigned long long)g_cloth_miss.meshes.load()) + " (first: engine 0x30000000 obj 7 pac ch197 key 10500 piece 10500; engine 0x00000000 obj 20 pac ch197 key 10500 piece 0";
      Check(g_cloth_miss.meshes.load() == m2 + 12 && g_cloth_miss.named.load() == kClothMissNamed && f0.engine == 0x30000000u && f0.object == 7u && f0.pac == "ch197" && f0.key == 10500 &&
                f0.piece == 10500u && g_cloth_miss.first[1].object == 20u && g_cloth_miss.first[3].object == 22u && (plant == "cloth_gate" || ClothCensusText().find(want) != std::string::npos),
            "miss.named: every miss is counted; a source already named is not named again; the names stop at kClothMissNamed and print on the [scene][cloth] line");
    }
  }

  if (!plant.empty()) {
    const std::string want = plant == "rows_mirrored" ? "pose.space" : plant == "cloth_gate" ? "miss.gate" : "pose.rows";
    const std::string line = ClothCensusText();
    const bool counted = plant != "cloth_gate" || (gate_noted && line.find(", cloth meshes no rule 0") == std::string::npos);   // the gate's OWN miss must be reported and counted (the other sections' misses do not count)
    const bool caught = std::find_if(g_failed.begin(), g_failed.end(), [&want](const std::string& f) { return f.rfind(want + ":", 0) == 0; }) != g_failed.end() && counted;
    if (plant == "cloth_gate") std::printf("%s\n", line.c_str());
    std::printf("cloth_rows_unit: plant %s %s\n", plant.c_str(), caught ? ("CAUGHT (" + want + " failed" + (plant == "cloth_gate" ? "; cloth meshes no rule non-zero, named)" : ")")).c_str() : "NOT CAUGHT");
    return caught ? 0 : 1;
  }
  std::printf("cloth_rows_unit: %s\n", g_fail ? "FAILED" : "all checks passed");
  return g_fail ? 1 : 0;
}
