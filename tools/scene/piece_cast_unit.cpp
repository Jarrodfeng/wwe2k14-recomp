// body-scale: none (a caster-rule unit, no wrestler is drawn)  [S103 RGF: body_scale_feed_lint.py]
// S111 SOCKSHADOW (docs\research\s111\SOCKSHADOW.md): a piece the game does not draw through its owner (its SUBM shown word 0: kObjPieceHidden; or detached: kObjDetachedPiece) casts
// nothing from the owner's merged mesh; a piece faded to model alpha 0 (an EYF row) still casts (the caster passes read no model alpha). Real rf::OwnerPieceRows (ApplyWrestlers's pre-pass) and rf::AttachOwnerPieceRows (its attach)
// and LiveMapsHook (CasterOf + MeasureCasters, which asks CasterMeshCasts as RecordShadow / RecordRim / MeasureRimDepth / RecordPlane do), a synthetic record and model; 0 game files,
// 0 game runs (Renderer::Create only, as cs1b_unit.cpp).
//   1. the pre-pass: a hidden piece and a detached piece give their owner an undrawn alpha-0 row; a drawn-by-owner piece with no model-alpha row gives an alpha-0 row that is NOT undrawn.
//   2. the rule (piece_row_rule.h PieceRowCasts): undrawn rows do not cast, the EYF row and a mesh with no row do.
//   3. MeasureCasters over one owner with 4 meshes (body, sock 28, pad 10000, lid 20002): 4 casters with no rows, 2 with the pre-pass's rows.
// Planted twins (--plant NAME; exit 0 = the twin was caught, as cs1b_unit): ignore_game_hide = rf::Plants().ignore_game_hide (the sock has no row: checks 1 / 3 fail);
// ignore_detached = rf::Plants().ignore_detached_flag (the pad has no row); caster_rows = MapsFaults::caster_piece_rows_ignored (the old casters: check 3 fails);
// cloth_cast_identity = g_cloth_plant 4 (LiveMapsHook::ClothCastSlot is the identity: check 4 fails); cloth_push_each = g_cloth_plant 5 (FrontEnd::ClothPosedRange ignores the Record's poses: check 5 fails).
//   5. S112 CLOTHPUSH: the pose owner (FrontEnd::ClothPosed, which the casters reach through StageCtx::cloth and the colour pass's pose loop takes too) pushes ONE copy of a Rows chunk's pose a
//      frame: two asks of one frame give one push and one range, a new frame pushes again; with the ring off both asks get the same buffer and nothing is pushed. Through FrontEnd::Record (review):
//      two caster asks at Stage::Maps (StageCtx::cloth) of a wearer that is frame object 1 behind an undrawn object 0 make ONE push a Record, and each Record its own. (The colour pass's half is
//      not reached offline: with no effect table the yCh_cloth draw is a counted hole; cloth_rows_unit push.owner checks it asks by the frame object.)
//   4. S112 CLOTHSHADOW review: a cloth chunk drawn from the game's cloth rows (ClothDraw::Rows) is measured where the colour pass draws it, in a viewer-space frame (every game frame): the colour
//      pass's vertex is PoseClothFromRows (FrontEnd::Record's pose loop: the game's file-space vertex as it is), which the cloth effect takes as its position (fx_gear.glsl FX_CLOTH);
//      MeasureCasters' sample (SamplePoint through ClothCastSlot, then the fit's own y mirror, the same slot the draws take) must be that point, not its y mirror.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/renderer/renderer.h"
#include "../../src/renderer_scene/front_end.h"
#include "../../src/renderer_scene/live_maps.h"
#include "../../src/renderer_scene/piece_row_rule.h"
#include "../../src/renderer_scene/record_frame.h"
#include "../../src/renderer_scene/record_io.h"   // IdentityMat4 (S112 CLOTHPUSH review: check 5's Record)
#include "../../src/renderer_scene/rf_wrestlers.h"

namespace rdr_scene {
struct LiveMapsTestAccess {
  static bool Measure(LiveMapsHook& h, const SceneFrame& f, uint32_t& n) { float c[3]; float r; return h.MeasureCasters(f, c, r, n); }
  static bool MeasureAt(LiveMapsHook& h, const SceneFrame& f, float c[3], float& r, uint32_t& n) { return h.MeasureCasters(f, c, r, n); }
};
}  // namespace rdr_scene

using namespace rdr_scene;

namespace {

constexpr int kKeys[4] = {0, 28, 10000, 20002};   // the body, the sock (hidden), the People's Elbow pad (detached), the lid layer (an EYF fade)

// S112 CLOTHPUSH review: a caster pass's ask of the pose owner as LiveMapsHook::CasterClothCast makes it (Stage::Maps, through StageCtx::cloth, before the colour pass), for check 5's Record.
struct ClothAskHook : StageHook {
  uint32_t obj = 0, asset = 0, asks = 0;
  bool ok = false;
  rdr::BufferRange at{};
  const char* Name() const override { return "cloth_ask"; }
  void Record(Stage stage, const StageCtx& ctx, rdr::FrameBuilder& fb) override {   // the shadow pass's ask, then the rim pass's (live_maps.cpp LiveMapsHook::Record's order): one range
    if (stage != Stage::Maps || !ctx.cloth || !ctx.frame) return;
    rdr::BufferRange first{}, second{};
    ok = ctx.cloth->ClothPosed(fb, *ctx.frame, obj, asset, 10500, 3u, 0u, first) && ctx.cloth->ClothPosed(fb, *ctx.frame, obj, asset, 10500, 3u, 0u, second) &&
         first.buffer == second.buffer && first.offset == second.offset;
    asks += 2, at = first;
  }
};

// One owner model: 4 skinned yCh_skin meshes of a wrestler entry (src_kind 2), one per key, 3 vertices each (MeasureCasters samples every 8th vertex: 1 sample a mesh).
assets::Model OwnerModel() {
  assets::Model m;
  m.label = "owner with pieces";
  assets::Material mat;
  mat.shader = "yCh_skin";
  mat.char_part = true;   // a character's part (asset_model.h): wrestler_caster::Casts
  m.materials.push_back(mat);
  for (int k = 0; k < 4; ++k) {
    assets::Mesh me;
    me.part = "part" + std::to_string(k);
    me.material = 0;
    me.skinned = true;
    me.src_kind = 2;
    me.src_key = kKeys[k];
    me.vertices.resize(3);
    for (int i = 0; i < 3; ++i) {
      assets::Vertex& v = me.vertices[size_t(i)];
      std::memset(&v, 0, sizeof v);
      v.pos[0] = float(i + 10 * k), v.pos[1] = float(i * 2), v.pos[2] = 0.5f * float(i);
      v.normal[1] = 1.f;
      v.color = 0xFFFFFFFFu;
      v.weights[0] = 1.f;
    }
    me.indices = {0, 1, 2};
    m.meshes.push_back(me);
  }
  return m;
}

Object PieceObject(SceneTables& t, const char* id, uint32_t flags, uint16_t piece) {
  Object o;
  o.id = t.AddString(id);
  o.flags = flags;
  o.pad = piece;
  o.layer = 1;   // owner slot 0 + 1
  return o;
}

// The record: the owner body "actor:slot:0" and its three piece objects as the wrestler contributor writes them (wrestler_contrib.cpp EmitItems).
SceneTables Record() {
  SceneTables t;
  Object body;
  body.id = t.AddString("actor:slot:0");
  body.flags = kObjVisible | kObjSkinned;
  body.bones_count = 1;
  t.objects.push_back(body);
  t.objects.push_back(PieceObject(t, "skel:70001000", kObjPieceHidden, 28));      // SOCKPIECE: invisible, no bones
  t.objects.push_back(PieceObject(t, "skel:70002000", kObjDetachedPiece, 10000));  // DTP
  Object lid = PieceObject(t, "skel:70003000", kObjDrawnByOwner | kObjSkinned, 20002);   // EYF: no model-runtime row in this record = alpha 0, fail closed
  lid.bones_count = 1;
  t.objects.push_back(lid);
  return t;
}

SceneFrame FrameOf(const std::vector<rf::OwnerPieceRow>& rows, bool with_rows) {
  SceneFrame f;
  f.viewer_space = false;
  f.bones.resize(1);
  std::memset(&f.bones[0], 0, sizeof(Mat4));
  f.bones[0].m[0] = f.bones[0].m[5] = f.bones[0].m[10] = f.bones[0].m[15] = 1.f;
  Object o;
  o.asset = 0;
  o.flags = kObjVisible | kObjSkinned;
  std::memset(&o.world, 0, sizeof o.world);
  o.world.m[0] = o.world.m[5] = o.world.m[10] = o.world.m[15] = 1.f;
  o.bones_first = 0, o.bones_count = 1;
  f.objects.push_back(o);
  if (with_rows) rf::AttachOwnerPieceRows(rows, 0u, 0u, f);   // ApplyWrestlers's own attach (rf_wrestlers.h): owner slot 0 onto object 0 (SOCKSHADOW review: no copy of it here, so a row that loses `undrawn` fails check 3)
  return f;
}

const rf::OwnerPieceRow* RowOf(const std::vector<rf::OwnerPieceRow>& rows, unsigned piece) {
  for (const rf::OwnerPieceRow& r : rows)
    if (r.piece == piece) return &r;
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string plant = (argc > 2 && !std::strcmp(argv[1], "--plant")) ? argv[2] : "";
  if (!plant.empty() && plant != "ignore_game_hide" && plant != "ignore_detached" && plant != "caster_rows" && plant != "cloth_cast_identity" && plant != "cloth_push_each") { std::printf("usage: piece_cast_unit [--plant ignore_game_hide|ignore_detached|caster_rows|cloth_cast_identity|cloth_push_each]\n"); return 2; }
  if (plant == "cloth_cast_identity") g_cloth_plant.store(4);   // S112 CLOTHSHADOW review (cloth_rows.h plant registry: 4): the cast cloth's slot is the identity, check 4 fails
  if (plant == "cloth_push_each") g_cloth_plant.store(5);       // S112 CLOTHPUSH (plant registry: 5): every ask poses and pushes again, check 5 fails
  rf::Plants().ignore_game_hide = plant == "ignore_game_hide";
  rf::Plants().ignore_detached_flag = plant == "ignore_detached";
  int bad = 0;
  auto check = [&](bool ok, const char* what) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) ++bad; };

  // 1. the pre-pass
  const SceneTables t = Record();
  std::vector<rf::OwnerPieceRow> rows;
  rf::WrestlerStats st;
  rf::OwnerPieceRows(t, rows, st);
  const rf::OwnerPieceRow* sock = RowOf(rows, 28);
  const rf::OwnerPieceRow* pad = RowOf(rows, 10000);
  const rf::OwnerPieceRow* lid = RowOf(rows, 20002);
  check(sock && sock->slot == 0 && sock->alpha == 0.f && sock->undrawn && st.pieces_game_hidden == 1, "pre-pass: the hidden sock (kObjPieceHidden, 28) gives owner slot 0 an undrawn alpha-0 row (twin ignore_game_hide: no row)");
  check(pad && pad->slot == 0 && pad->alpha == 0.f && pad->undrawn && st.pieces_detached == 1, "pre-pass: the detached pad (kObjDetachedPiece, 10000) gives owner slot 0 an undrawn alpha-0 row (twin ignore_detached: no row)");
  check(lid && lid->slot == 0 && lid->alpha == 0.f && !lid->undrawn && st.pieces_alpha_missing == 1, "pre-pass: a drawn-by-owner lid with no model-alpha row gives an alpha-0 row that is NOT undrawn (an EYF fade)");
  check(rows.size() == 3, "pre-pass: three rows, none for the owner body itself");

  // 2. the rule
  std::vector<SceneFrame::PieceAlpha> pr = {{0u, 28u, 0.f, true}, {0u, 20002u, 0.f, false}};
  check(!PieceRowCasts(pr, 0u, 28) && PieceRowCasts(pr, 0u, 20002) && PieceRowCasts(pr, 0u, 0) && PieceRowCasts(pr, 1u, 28) && PieceRowCasts(pr, 0u, -1),
        "PieceRowCasts: an undrawn row casts nothing; an EYF alpha-0 row, the body (key 0), another object's mesh and a mesh of no key cast");
  check(FindPieceRow(pr, 0u, 28) == &pr[0] && FindPieceRow(pr, 0u, -1) == nullptr && PieceRowKey(true, 28) == 28 && PieceRowKey(false, 28) == -1, "FindPieceRow / PieceRowKey: the first row of (object, key); no key = no row");

  // 3. the casters
  std::string err;
  rdr::RendererOptions ro;
  auto renderer = rdr::Renderer::Create(ro, err);
  if (!renderer) { std::printf("FAIL renderer: %s\n", err.c_str()); return 1; }
  {
    const assets::Model model = OwnerModel();
    LiveMapsHook hook(*renderer, [&](uint32_t a) -> const assets::Model* { return a == 0 ? &model : nullptr; });
    MapsFaults faults;
    faults.caster_piece_rows_ignored = plant == "caster_rows";
    hook.SetFaults(faults);
    uint32_t n_none = 0, n_rows = 0;
    const bool ok_none = LiveMapsTestAccess::Measure(hook, FrameOf(rows, false), n_none);
    const bool ok_rows = LiveMapsTestAccess::Measure(hook, FrameOf(rows, true), n_rows);
    std::printf("      casters' samples: %u with no rows, %u with the pre-pass's rows\n", n_none, n_rows);
    check(ok_none && n_none == 4, "MeasureCasters with no rows: all 4 meshes cast (body, sock, pad, lid)");
    check(ok_rows && n_rows == 2, "MeasureCasters with the rows: the body and the faded lid cast, the hidden sock and the detached pad do not (twin caster_rows: 4)");
    renderer->WaitIdle();
  }
  {   // 4. S112 CLOTHSHADOW review: the cast cloth is where the colour pass draws it
    assets::Model cloth;
    cloth.label = "cloth wearer";
    assets::Material mat;
    mat.shader = "yCh_cloth";
    mat.char_part = true;
    cloth.materials.push_back(mat);
    assets::Mesh me;
    me.part = "fringe";
    me.material = 0;
    me.skinned = true;
    me.src_kind = 2;
    me.src_key = 10500;   // a cloth piece (cloth_rows.h ClothPieceKey)
    me.src_record = 3;
    me.vertices.resize(3);
    for (int i = 0; i < 3; ++i) {
      assets::Vertex& v = me.vertices[size_t(i)];
      std::memset(&v, 0, sizeof v);
      v.pos[0] = float(i), v.pos[1] = 1.f, v.pos[2] = 0.f;   // the bind pose: far from the game's vertices below
      v.normal[1] = 1.f;
      v.color = 0xFFFFFFFFu;
      v.weights[0] = 1.f;
    }
    me.indices = {0, 1, 2};
    cloth.meshes.push_back(me);
    SceneFrame f = FrameOf(rows, false);
    f.viewer_space = true;   // record_frame.cpp BuildFrame: every game frame
    f.cloth_rows.push_back(ClothFrameRow{0u, 10500u, 3u, 0u, 3u});
    f.cloth_verts.resize(3);
    for (int i = 0; i < 3; ++i) f.cloth_verts[size_t(i)] = ClothVertex{{5.f + float(i), 7.f, 9.f}, {0.f, 1.f, 0.f}};
    std::vector<assets::Vertex> want(1, assets::Vertex{});
    const bool posed = PoseClothFromRows(&f.cloth_rows[0], f.cloth_verts, std::vector<uint32_t>{0u}, want);   // the colour pass's vertex 0 (the chunk's vertex 0 is the file's vertex 0)
    LiveMapsHook hook(*renderer, [&](uint32_t a) -> const assets::Model* { return a == 0 ? &cloth : nullptr; });
    uint32_t n = 0;
    float c[3] = {0, 0, 0}, r = 0;
    const bool ok = LiveMapsTestAccess::MeasureAt(hook, f, c, r, n);
    std::printf("      cloth fit: %u sample(s), centre (%.2f, %.2f, %.2f); the colour pass's vertex (%.2f, %.2f, %.2f)\n", n, c[0], c[1], c[2], want[0].pos[0], want[0].pos[1], want[0].pos[2]);
    check(posed && ok && n == 1 && c[0] == want[0].pos[0] && c[1] == want[0].pos[1] && c[2] == want[0].pos[2] && c[1] == 7.f,
          "cloth.fit: a Rows cloth chunk is measured at the colour pass's file-space vertex (PoseClothFromRows: the game's vertex as it is), not at its y mirror (the cast's slot cancels the rows' mirror)");
    {   // 5. S112 CLOTHPUSH: one copy of the pose a frame, made by its owner (the shadow pass's ask, then the rim / plane / colour pass's ask of the same chunk)
      FrontEnd fe(*renderer);
      std::vector<std::string> warnings;
      const int id = fe.AddModel(cloth, warnings);
      const bool ring_was = g_posed_ring.load();
      g_posed_ring.store(true);
      rdr::FrameBuilder fb;
      fb.Begin(1);
      rdr::BufferRange a, b, c2;
      const uint32_t g0 = fb.GeometryBytes();
      const bool ok_a = id >= 0 && fe.ClothPosed(fb, f, 0u, uint32_t(id), 10500, 3u, 0u, a);
      const uint32_t g1 = fb.GeometryBytes();
      const bool ok_b = id >= 0 && fe.ClothPosed(fb, f, 0u, uint32_t(id), 10500, 3u, 0u, b);
      const uint32_t g2 = fb.GeometryBytes();
      fb.Begin(2);
      const uint32_t h0 = fb.GeometryBytes();
      const bool ok_c = id >= 0 && fe.ClothPosed(fb, f, 0u, uint32_t(id), 10500, 3u, 0u, c2);
      const uint32_t h1 = fb.GeometryBytes();
      const uint32_t one = uint32_t(3 * sizeof(assets::Vertex));
      std::printf("      cloth push: frame 1 asks %d %d, ring bytes %u then %u (offsets %u %u); frame 2 ask %d, ring bytes %u\n", int(ok_a), int(ok_b), g1 - g0, g2 - g1, a.offset, b.offset, int(ok_c), h1 - h0);
      check(ok_a && ok_b && a.buffer == rdr::kFrameGeometry && b.buffer == a.buffer && b.offset == a.offset && g1 - g0 >= one && g2 == g1 && ok_c && c2.buffer == rdr::kFrameGeometry && h1 - h0 >= one,
            "cloth.push_once: two asks of one frame for a Rows chunk give ONE push of its pose and the same range (the casters and the colour pass share it); a new frame pushes its own (twin cloth_push_each: two pushes)");
      g_posed_ring.store(false);
      fb.Begin(3);
      rdr::BufferRange d1, d2, e;
      const uint32_t k0 = fb.GeometryBytes();
      const bool ok_d = id >= 0 && fe.ClothPosed(fb, f, 0u, uint32_t(id), 10500, 3u, 0u, d1) && fe.ClothPosed(fb, f, 0u, uint32_t(id), 10500, 3u, 0u, d2);
      check(ok_d && d1.buffer != rdr::kFrameGeometry && d1.buffer != rdr::kNoBuffer && d2.buffer == d1.buffer && fb.GeometryBytes() == k0,
            "cloth.push_fallback: with no ring room (ring off) every pass of the frame takes the chunk's one cloth buffer, nothing is pushed");
      check(id >= 0 && !fe.ClothPosed(fb, f, 0u, uint32_t(id), 10500, 3u, 1u, e) && !fe.ClothPosed(fb, f, 0u, uint32_t(id), 10501, 3u, 0u, e),
            "cloth.push_key: a chunk the model does not have (chunk 1 of a one-chunk mesh, another piece id) is not posed (the caller draws its palette pose)");
      {   // S112 CLOTHPUSH review: the production entry, FrontEnd::Record (the asks above call the owner directly). Offline the colour pass drops this draw (no effect table: char_hole_no_table), so
          // what runs is the casters' half: Record hands StageCtx::cloth to Stage::Maps, the shadow and rim asks (two) share ONE push, and the next Record pushes its own (no offset of the last).
        g_posed_ring.store(true);
        SceneFrame g = f;
        g.width = g.height = 64;
        g.camera.view = IdentityMat4(), g.camera.proj = IdentityMat4();
        Object undrawn = g.objects[0];
        undrawn.flags = 0;   // not visible: the wearer is frame object 1 (the index both sides key by)
        g.objects.insert(g.objects.begin(), undrawn);
        for (Object& o : g.objects) o.asset = uint32_t(id);
        g.cloth_rows[0].object = 1u;
        ClothAskHook ask;
        ask.obj = 1u, ask.asset = uint32_t(id);
        g.stage_hooks.push_back(&ask);
        std::string rerr;
        uint64_t pushes[2] = {0, 0};
        bool rec = id >= 0, asked = true, ringed = true;
        for (int r = 0; r < 2 && rec; ++r) {
          ask.asks = 0, ask.ok = false;
          const uint64_t p0 = g_posed_ring_pushes.load();
          rec = fe.RecordAndDiscard(g, false, rerr);
          pushes[r] = g_posed_ring_pushes.load() - p0;
          asked = asked && ask.ok && ask.asks == 2, ringed = ringed && ask.at.buffer == rdr::kFrameGeometry;
        }
        std::printf("      cloth push in a Record (two caster asks at Stage::Maps): %llu then %llu push(es)%s%s\n", (unsigned long long)pushes[0], (unsigned long long)pushes[1], rerr.empty() ? "" : "; error: ", rerr.c_str());
        check(rec && asked && ringed && pushes[0] == 1 && pushes[1] == 1,
              "cloth.push_record: FrontEnd::Record hands the owner to Stage::Maps (StageCtx::cloth); two caster asks of a Record share ONE push, the next Record pushes its own (twin cloth_push_each: two)");
      }
      g_posed_ring.store(ring_was);
    }
    renderer->WaitIdle();
  }
  std::printf("%s (%d failed)\n", bad ? "FAIL" : "PASS", bad);
  if (!plant.empty()) return bad ? 0 : 1;   // a planted twin must be caught: exit 0 only when a check failed
  return bad ? 1 : 0;
}
