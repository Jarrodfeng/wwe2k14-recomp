// S115 TEVIEW review: the TRON EDITOR's pure part (src\assets\view\tron_editor.h), built and run by tools\tests\tron_editor_test.ps1.
// Measure on a synthetic stage (screens 800..814 by sampler, the ring-surrounding screen left out, the stage pieces inside the footprint,
// the titantron by its big-screen key and the fallbacks), Frame (S115 TECAM: the eye at the ring at the titantron's bottom / centre height,
// every corner of every stage Part inside the picture ABOVE the bottom bar, projected with camera.h's own ViewProj; the planted twin: the
// deleted orbit rule puts the eye under the floor), the labels (SheetLabel; TabLabels keeps tabs apart when two sheets share a label). 0 game runs.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "assets/view/tron_editor.h"

using namespace view;
namespace te = view::tron_editor;

static int fails = 0;
#define CHECK(c)                                                         \
  do {                                                                   \
    if (!(c)) {                                                          \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);           \
      ++fails;                                                           \
    }                                                                    \
  } while (0)

// One axis-aligned quad (two triangles sharing an edge: one UV island) from (x0, y0, z0) to (x1, y1, z1) (flat in z when z0 == z1,
// else flat in y), uv box (u0, v0)-(u1, v1).
static void AddQuad(assets::Mesh& me, float x0, float y0, float z0, float x1, float y1, float z1, float u0, float v0, float u1, float v1) {
  const uint32_t b = uint32_t(me.vertices.size());
  const float p[4][3] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y1, z1}, {x0, y1, z1}};
  const float uv[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
  for (int i = 0; i < 4; ++i) {
    assets::Vertex v{};
    v.pos[0] = p[i][0], v.pos[1] = p[i][1], v.pos[2] = p[i][2];
    v.uv0[0] = uv[i][0], v.uv0[1] = uv[i][1];
    v.color = 0xFFFFFFFFu;
    me.vertices.push_back(v);
  }
  for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) me.indices.push_back(b + k);
}
static int Mat(assets::Model& m, const std::string& sampler) {
  assets::Material mt{};
  mt.diffuse = -1;
  mt.diffuse_name = sampler;
  m.materials.push_back(mt);
  return int(m.materials.size()) - 1;
}
static assets::Mesh Mesh(int key, int material) {
  assets::Mesh me;
  me.src_kind = 1, me.src_key = key, me.material = material;
  return me;
}
// S115 TECAM2: a ring (canvas 953 at +-320, y 111): Measure reads the ring's reach (320 x sqrt 2) off it.
static void AddRing(assets::Model& m, int material) {
  assets::Mesh me = Mesh(953, material);
  AddQuad(me, -320, 111, -320, 320, 111, 320, 0, 0, 1, 1);
  m.meshes.push_back(me);
}

// Every corner of [mn, mx] seen through `c` on a W x H picture: inside x in [-1, 1], y in [-1 + 2b, 1] (b = the bar's share), in front.
static bool CornersInside(const Camera& c, const float mn[3], const float mx[3], int W, int H, float b, std::string& why) {
  float diag = 0;
  for (int i = 0; i < 3; ++i) diag += (mx[i] - mn[i]) * (mx[i] - mn[i]);
  const Mat4 vp = ViewProj(c, float(W) / float(H), std::sqrt(diag));
  for (int k = 0; k < 8; ++k) {
    const float p[4] = {k & 1 ? mx[0] : mn[0], k & 2 ? mx[1] : mn[1], k & 4 ? mx[2] : mn[2], 1.f};
    float clip[4] = {0, 0, 0, 0};
    for (int j = 0; j < 4; ++j)
      for (int i = 0; i < 4; ++i) clip[j] += p[i] * vp.m[i * 4 + j];  // row vectors: clip = (pos, 1) * vp
    if (clip[3] <= 0) return why = "corner " + std::to_string(k) + " behind the eye", false;
    const float x = clip[0] / clip[3], y = clip[1] / clip[3];
    if (x < -1.f || x > 1.f || y < -1.f + 2 * b - 1e-4f || y > 1.f + 1e-4f) {
      char t[160];
      std::snprintf(t, sizeof t, "corner %d at ndc (%.3f, %.3f), free part y [%.3f, 1]", k, x, y, -1.f + 2 * b);
      return why = t, false;
    }
  }
  return true;
}

// Every corner of every Part of `s` inside the picture above the bar (CornersInside), and the titantron's box too.
static bool PartsInside(const Camera& c, const te::Stage& s, int W, int H, float b, std::string& why) {
  for (const te::Part& p : s.parts)
    if (!CornersInside(c, p.mn, p.mx, W, H, b, why)) return why = "part " + std::to_string(p.key) + ": " + why, false;
  return CornersInside(c, s.tron_mn, s.tron_mx, W, H, b, why) || (why = "titantron: " + why, false);
}
// A stage of Parts; the titantron = the Part of key `tron`, the floor at y 0.
static te::Stage MakeStage(const std::vector<te::Part>& parts, int tron) {
  te::Stage st;
  st.ok = true, st.parts = parts, st.tron_key = tron, st.tron_rule = te::kTronBigScreen;
  for (int i = 0; i < 3; ++i) st.mn[i] = st.tron_mn[i] = 1e30f, st.mx[i] = st.tron_mx[i] = -1e30f;
  for (const te::Part& p : parts)
    for (int i = 0; i < 3; ++i) {
      st.mn[i] = std::min(st.mn[i], p.mn[i]), st.mx[i] = std::max(st.mx[i], p.mx[i]);
      if (p.key == tron) st.tron_mn[i] = std::min(st.tron_mn[i], p.mn[i]), st.tron_mx[i] = std::max(st.tron_mx[i], p.mx[i]);
    }
  return st;
}
static te::Part P(int key, float x0, float y0, float z0, float x1, float y1, float z1) {
  te::Part p;
  p.key = key, p.screen = key >= 800;
  p.mn[0] = x0, p.mn[1] = y0, p.mn[2] = z0, p.mx[0] = x1, p.mx[1] = y1, p.mx[2] = z1;
  return p;
}
// The planted twin: the deleted S115 TEVIEW rule, as it stood (orbit camera, yaw from the stage centre to the ring, pitch 6, fov 40, the
// distance that fits the stage box, the target moved down for the bar).
static void OldFrame(Camera& c, const te::Stage& s, int W, int H, float bar_px) {
  const float b = std::clamp(bar_px / float(H), 0.f, 0.6f);
  float ctr[3];
  for (int i = 0; i < 3; ++i) ctr[i] = (s.mn[i] + s.mx[i]) * 0.5f;
  float dx = -ctr[0], dz = -ctr[2];
  if (std::sqrt(dx * dx + dz * dz) < 1.f) dx = 0, dz = 1;
  c.use_vp = false, c.free = false, c.fov = 40.f, c.pitch = 6.f;
  c.yaw = std::atan2(dx, dz) / kDeg;
  const float p = c.pitch * kDeg, y = c.yaw * kDeg;
  const V3 o = FromUpFrame(std::sin(p), std::cos(p) * std::sin(y), std::cos(p) * std::cos(y));
  const V3 z = {-o.x, -o.y, -o.z}, rt = Norm(Cross(UpVector(), z)), up = Cross(z, rt);
  const float tanv = std::tan(c.fov * kDeg * 0.5f), tanh = tanv * float(W) / float(H);
  float dist = 100.f;
  for (int k = 0; k < 8; ++k) {
    const V3 q = {(k & 1 ? s.mx[0] : s.mn[0]) - ctr[0], (k & 2 ? s.mx[1] : s.mn[1]) - ctr[1], (k & 4 ? s.mx[2] : s.mn[2]) - ctr[2]};
    const float xr = Dot(q, rt), yu = Dot(q, up), zf = Dot(q, z);
    dist = std::max(dist, 1.08f * std::fabs(xr) / tanh - zf);
    dist = std::max(dist, 1.08f * std::fabs(yu) / ((1.f - b) * tanv) - zf);
  }
  c.dist = dist;
  const float sh = b * dist * tanv;
  c.target[0] = ctr[0] - up.x * sh, c.target[1] = ctr[1] - up.y * sh, c.target[2] = ctr[2] - up.z * sh;
}

int main() {
  // ---- Measure: a stage on the -z side of the ring (the ring at the origin)
  assets::Model m;
  m.arena = 4;
  const int mb = Mat(m, "main&banner"), ss = Mat(m, "ss_header&wall"), mini = Mat(m, "mini_tron"), plain = Mat(m, "");
  {
    assets::Mesh me = Mesh(804, mb);  // the big screen: rows 0-223 of the sheet
    AddQuad(me, -600, 300, -2000, 600, 1000, -2000, 0.0005f, 0.0005f, 0.9999f, 0.6996f);
    m.meshes.push_back(me);
  }
  {
    assets::Mesh me = Mesh(807, mb);  // the banner ring AROUND the arena (its box holds the origin): two strips, two islands
    AddQuad(me, -3000, 400, -3000, 3000, 420, -3000, 0.0f, 0.7015f, 0.2f, 0.7741f);
    AddQuad(me, -3000, 400, 3000, 3000, 420, 3000, 0.3f, 0.9269f, 0.6f, 0.9989f);
    m.meshes.push_back(me);
  }
  {
    assets::Mesh me = Mesh(802, ss);  // a side panel of the stage
    AddQuad(me, -900, 0, -1900, -700, 600, -1900, 0.58f, 0.0049f, 0.68f, 0.8396f);
    m.meshes.push_back(me);
  }
  {
    assets::Mesh me = Mesh(805, mini);
    AddQuad(me, -400, 50, -1950, 400, 250, -1950, 0.03f, 0.009f, 0.39f, 0.998f);
    m.meshes.push_back(me);
  }
  {
    assets::Mesh me = Mesh(10, plain);  // a stage deck inside the screens' footprint: grows the bounds
    AddQuad(me, -800, 0, -2100, 800, 0, -1600, 0, 0, 1, 1);
    m.meshes.push_back(me);
  }
  {
    assets::Mesh me = Mesh(20, plain);  // a stand far to the side: not the stage
    AddQuad(me, 4000, 0, -2000, 4500, 2000, -2000, 0, 0, 1, 1);
    m.meshes.push_back(me);
  }
  const float at[3] = {0, 0, 0};
  const te::Stage s = te::Measure(m, at);
  CHECK(s.ok);
  CHECK(s.screens == 4);
  CHECK(s.core == 3);    // 807 surrounds the ring: not the stage
  CHECK(s.pieces == 1);  // the deck, not the far stand
  CHECK(s.mx[0] < 1000.f && s.mn[0] > -1000.f);  // the banner ring did not widen the stage
  CHECK(s.mn[2] <= -2100.f + 1e-3f);             // the deck did grow it
  CHECK(s.sheets.size() == 3);
  if (s.sheets.size() == 3) {
    CHECK(s.sheets[0].sampler == "ss_header&wall" && s.sheets[1].sampler == "main&banner" && s.sheets[2].sampler == "mini_tron");  // first-key order
    CHECK(s.sheets[1].keys == std::vector<int>({804, 807}));
    CHECK(s.sheets[1].boxes.size() == 3);  // 804's island + 807's two
    CHECK(te::SheetLabel(s.sheets[0]) == "WALL");
    CHECK(te::SheetLabel(s.sheets[1]) == "TITANTRON + BANNERS");
    CHECK(te::SheetLabel(s.sheets[2]) == "MINITRON");
    bool box_ok = false;  // the UV box is the mesh's own uv0 box (not a guess)
    for (const te::UvBox& b : s.sheets[0].boxes) box_ok |= std::fabs(b.u0 - 0.58f) < 1e-6f && std::fabs(b.v1 - 0.8396f) < 1e-6f;
    CHECK(box_ok);
  }

  // ---- S115 TECAM: the titantron = the big-screen key (804 on a shipped arena); the Parts = the 3 stage screens + the deck
  CHECK(s.tron_key == 804 && s.tron_rule == te::kTronBigScreen);
  CHECK(s.tron_mn[1] == 300.f && s.tron_mx[1] == 1000.f && s.tron_mn[2] == -2000.f);
  CHECK(s.parts.size() == 4);
  {  // a created arena (id 200: the created table): 808 is its big screen (804 is a panel there); without 808, its mini_tron oval; without that, the largest stage screen
    assets::Model c = m;
    c.arena = 200;
    assets::Mesh big = Mesh(808, mb);
    AddQuad(big, -500, 400, -2050, 500, 900, -2050, 0.0005f, 0.0005f, 0.9995f, 0.697f);
    c.meshes.push_back(big);
    CHECK(te::Measure(c, at).tron_key == 808);
    auto drop = [&](int key) { c.meshes.erase(std::remove_if(c.meshes.begin(), c.meshes.end(), [&](const assets::Mesh& me) { return me.src_key == key; }), c.meshes.end()); };
    drop(808), drop(804);
    const te::Stage cm = te::Measure(c, at);
    CHECK(cm.tron_key == 805 && cm.tron_rule == te::kTronMini);
    drop(805);
    const te::Stage cl = te::Measure(c, at);
    CHECK(cl.tron_key == 802 && cl.tron_rule == te::kTronLargest);  // (807 surrounds the ring: not a stage screen)
  }
  {  // a titantron at each end of the bowl (ONE mesh, two panels: its box holds the ring, as bg30's 804): the +z panel (the tie), and only
     // that end's screens frame the stage (TEVIEW's mesh-box rule took the whole mesh as a screen around the ring)
    assets::Model e;
    e.arena = 30;
    const int emb = Mat(e, "main&banner"), ew = Mat(e, "ppv_header&wall");
    assets::Mesh tm = Mesh(804, emb);
    AddQuad(tm, -700, 1300, -10000, 700, 2000, -10000, 0.0005f, 0.0005f, 0.9995f, 0.69f);
    AddQuad(tm, -700, 1300, 9000, 700, 2000, 9000, 0.0005f, 0.0005f, 0.9995f, 0.69f);
    AddQuad(tm, -200, 1200, 300, 200, 1400, 300, 0.0005f, 0.0005f, 0.9995f, 0.69f);  // a cube hung over the ring (bg00 / bg30): neither the titantron nor the stage
    AddQuad(tm, -200, 1200, -300, 200, 1400, -300, 0.0005f, 0.0005f, 0.9995f, 0.69f);
    e.meshes.push_back(tm);
    AddRing(e, ew);  // (TECAM2: the cube's panels hang within the ring's own reach)
    assets::Mesh w1 = Mesh(801, ew);
    AddQuad(w1, -2000, 0, 9500, 2000, 1500, 9500, 0, 0, 1, 1);
    e.meshes.push_back(w1);
    assets::Mesh w2 = Mesh(806, ew);
    AddQuad(w2, -2000, 0, -10500, 2000, 1500, -10500, 0, 0, 1, 1);
    e.meshes.push_back(w2);
    const te::Stage es = te::Measure(e, at);
    CHECK(es.ok && es.tron_key == 804 && es.tron_rule == te::kTronBigScreen && es.tron_mn[2] == 9000.f && es.tron_mx[2] == 9000.f);
    CHECK(es.core == 2 && es.mn[2] >= 9000.f);  // the +z titantron panel and the +z wall; nothing of the -z end
    Camera ec;
    std::string why;
    CHECK(te::Frame(ec, es, 1280, 720, 245) && PartsInside(ec, es, 1280, 720, 245.f / 720.f, why));
    if (!why.empty()) std::printf("  both ends: %s\n", why.c_str());
  }
  {  // a titantron hung OVER the ring, the arena's only screen (bg28's 804 cube): its +z face, the eye in front of it (not under it)
    assets::Model h;
    h.arena = 28;
    const int hm = Mat(h, "main&banner");
    assets::Mesh cube = Mesh(804, hm);
    AddQuad(cube, -200, 1200, 300, 200, 1500, 300, 0.0005f, 0.0005f, 0.9995f, 0.69f);
    AddQuad(cube, -200, 1200, -300, 200, 1500, -300, 0.0005f, 0.0005f, 0.9995f, 0.69f);
    h.meshes.push_back(cube);
    AddRing(h, hm);
    const te::Stage hs = te::Measure(h, at);
    CHECK(hs.ok && hs.hung && hs.tron_key == 804 && hs.tron_mn[2] == 300.f && hs.core == 1 && hs.eye_xz[1] > 1000.f);
    Camera hc;
    std::string why;
    CHECK(te::Frame(hc, hs, 1280, 720, 245) && PartsInside(hc, hs, 1280, 720, 245.f / 720.f, why));
    if (!why.empty()) std::printf("  hung: %s\n", why.c_str());
  }
  {  // the stage starts kStageNear of the titantron's distance out: a ramp piece reaching the ring is not the stage
    assets::Model r = m;
    assets::Mesh ramp = Mesh(11, plain);
    AddQuad(ramp, -150, 0, -1900, 150, 20, -300, 0, 0, 1, 1);
    r.meshes.push_back(ramp);
    CHECK(te::Measure(r, at).pieces == s.pieces);
  }

  // ---- Frame: the eye at the ring (the origin's x / z) at the titantron's bottom height (its centre when it stands on the floor), every
  // corner of every Part inside the picture above the bar, for the measured stage and synthetic ones
  struct Case { const char* name; te::Stage st; int W, H; float bar; float eye_y; };
  const Case cases[] = {
      {"measured", s, 1280, 720, 245, 300},
      {"deep, square window", MakeStage({P(804, -400, 300, -3000, 400, 800, -3000), P(10, -400, 0, -3000, 400, 40, -1000)}, 804), 1000, 1000, 340, 300},
      {"titantron on the floor", MakeStage({P(800, -600, 0, -2500, 600, 700, -2500), P(801, -1500, 0, -2600, 1500, 900, -2600)}, 800), 1280, 720, 245, 350},
      {"wide wings", MakeStage({P(804, -500, 400, -2400, 500, 900, -2400), P(801, -4000, 0, -3000, -3000, 600, -2000), P(802, 3000, 0, -3000, 4000, 600, -2000)}, 804), 1920, 1080, 360, 400},
      {"tall bar, phone", MakeStage({P(804, -600, 500, -2000, 600, 1100, -2000), P(20, -900, 0, -2300, 900, 180, -1500)}, 804), 1080, 2340, 300, 500},
  };
  for (const Case& c : cases) {
    Camera cam;
    te::Shot shot;
    CHECK(te::Frame(cam, c.st, c.W, c.H, c.bar, &shot));
    const V3 e = Eye(cam);
    const bool at_ring = std::fabs(e.x) < 0.5f && std::fabs(e.z) < 0.5f && std::fabs(e.y - c.eye_y) < 0.5f;
    if (!at_ring) std::printf("  %s: eye (%.2f, %.2f, %.2f), want (0, %.0f, 0)\n", c.name, e.x, e.y, e.z, c.eye_y);
    CHECK(at_ring);
    CHECK(shot.centre == (c.eye_y != c.st.tron_mn[1]));
    CHECK(!shot.clamped && shot.left_out == 0 && shot.far_part >= 0);
    std::string why;
    const bool in = PartsInside(cam, c.st, c.W, c.H, std::clamp(c.bar / float(c.H), 0.f, te::kMaxBar), why);
    if (!in) std::printf("  %s: %s\n", c.name, why.c_str());
    CHECK(in);
  }
  // The planted twin (Jarrod: "some are inside the floor"): a wide stage far from the ring, the panel's bar share. The deleted rule's eye
  // drops below the floor (its height per unit of distance is sin 6 - cos 6 x b x tan 20 < 0 for b = 0.34); the new eye stands at the
  // titantron's bottom with every Part in the picture.
  {
    const te::Stage st = MakeStage({P(804, -600, 300, -15000, 600, 900, -15000), P(30, -16000, 0, -16000, 16000, 300, -15000)}, 804);
    Camera old_cam, cam;
    OldFrame(old_cam, st, 1280, 720, 245);
    CHECK(Eye(old_cam).y < 0.f);  // the twin fails the floor check
    CHECK(te::Frame(cam, st, 1280, 720, 245));
    std::string why;
    CHECK(std::fabs(Eye(cam).y - 300.f) < 0.5f && PartsInside(cam, st, 1280, 720, 245.f / 720.f, why));
  }

  // ---- TabLabels: unique tab texts (two WALL sheets keep their sampler)
  {
    te::Stage st;
    st.sheets.resize(3);
    st.sheets[0].sampler = "ppv_header&wall", st.sheets[1].sampler = "ss_header&wall", st.sheets[2].sampler = "mini_tron";
    const std::vector<std::string> t = te::TabLabels(st);
    CHECK(t.size() == 3);
    if (t.size() == 3) {
      CHECK(t[0] == "WALL (ppv_header&wall)");
      CHECK(t[1] == "WALL (ss_header&wall)");
      CHECK(t[2] == "MINITRON");
    }
    const std::vector<std::string> u = te::TabLabels(s);
    CHECK(u.size() == 3 && u[0] == "WALL" && u[1] == "TITANTRON + BANNERS" && u[2] == "MINITRON");
  }

  // ---- TitantronNumbers: only numbers with a titantron sheet / video; wall / mini movie numbers stay off the picker
  {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path d = fs::temp_directory_path(ec) / "tron_editor_test_export";
    fs::remove_all(d, ec);
    fs::create_directories(d / "evtmov", ec);
    for (const char* f : {"100.png", "100.mp4", "101.mp4", "102.alpha.mp4", "abc.png", "1234567.png", "evtmov/MVSW_M161.png",
                          "evtmov/MVSB_M162.png", "evtmov/MOV_M004.mp4", "evtmov/MVAB_M004.png"})
      std::ofstream(d / f) << "x";
    const std::vector<int> t = te::TitantronNumbers(d);
    CHECK(t == std::vector<int>({100, 101, 102}));
    CHECK(te::TitantronNumbers(d / "missing").empty());
    fs::remove_all(d, ec);
  }

  // ---- S115 TEFIX: the UV bar's upload plan. The next picture of the same size is written in place (ui::Backend::UpdateTexture); a first
  // picture or a new size re-makes; none frees. Planted twin: the old rule (free + make on every new picture) fails the in-place case.
  {
    auto bad = [](te::PicStep (*plan)(bool, int, int, int, int)) {
      int n = 0;
      n += plan(true, 320, 320, 320, 320) != te::PicStep::kUpdate;  // the next video picture
      n += plan(true, 320, 320, 640, 360) != te::PicStep::kRemake;  // another sheet size
      n += plan(false, 0, 0, 320, 320) != te::PicStep::kRemake;     // the first picture
      n += plan(true, 320, 320, 0, 0) != te::PicStep::kFree;        // no picture any more
      n += plan(false, 0, 0, 0, 0) != te::PicStep::kFree;
      return n;
    };
    CHECK(bad(te::PlanPicture) == 0);
    te::PicStep (*old_rule)(bool, int, int, int, int) = [](bool, int, int, int w, int h) { return w > 0 && h > 0 ? te::PicStep::kRemake : te::PicStep::kFree; };
    CHECK(bad(old_rule) == 1);  // the planted twin: only the in-place case tells them apart, and it does
  }

  // ---- S115 TEFIX: no ring in the mode. The stage above + a ring (stock 951-999, a created arena's 1017-1083, the steps prop): DropRing
  // takes exactly the ring; the desk, slot 950 / 1000 and the stage stay; the measured stage (so the framing) is the same with or without.
  // Planted twin: the load without DropRing keeps all 7 ring meshes.
  {
    assets::Model rm = m;
    auto ring = [&](int kind, int key, const std::string& part) {
      assets::Mesh me = Mesh(key, plain);
      me.src_kind = kind, me.part = part;
      AddQuad(me, -300, 0, -300, 300, 0, 300, 0, 0, 1, 1);
      rm.meshes.push_back(me);
    };
    for (int k : {951, 953, 960, 982, 1017, 1083}) ring(1, k, "slot " + std::to_string(k));  // post, canvas, rope, the low cover, the alt canvas, an alt logo
    ring(4, 32, "ring steps 32");
    ring(4, 6, "announce desk 6");
    ring(1, 950, "slot 950");
    ring(1, 1000, "slot 1000");
    ring(1, 995, "slot 995");  // review: a created arena's CAEN collision key (docs\formats\create_an_arena.md layout), not a ring piece
    auto rings = [](const assets::Model& x) {
      size_t k = 0;
      for (const assets::Mesh& me : x.meshes) k += te::IsRingPiece(me) ? 1 : 0;
      return k;
    };
    assets::Model old = rm;  // the planted twin: nothing dropped (non-const: {&rm, &old} is one pointer type)
    const size_t n = rm.meshes.size();
    CHECK(te::DropRing(rm) == 7);
    CHECK(rings(rm) == 0 && rm.meshes.size() == n - 7);
    CHECK(rings(old) == 7);  // (the check above fails on the twin)
    bool desk = false, s950 = false, s1000 = false, s995 = false;
    for (const assets::Mesh& me : rm.meshes)
      desk |= me.part == "announce desk 6", s950 |= me.src_key == 950 && me.src_kind == 1, s1000 |= me.src_key == 1000, s995 |= me.src_key == 995;
    CHECK(desk && s950 && s1000 && s995);  // (review twin: the old 951-999 rule dropped 995)
    for (const assets::Model* x : {&rm, &old}) {
      const te::Stage st = te::Measure(*x, at);
      CHECK(st.ok && st.screens == s.screens && st.core == s.core && st.pieces == s.pieces && st.sheets.size() == s.sheets.size());
      for (int i = 0; i < 3; ++i) CHECK(st.mn[i] == s.mn[i] && st.mx[i] == s.mx[i]);
    }
  }

  // ---- S115 TECAM2: the camera is the ARENA's, the same in every look. Measure(full, at, &shown): the titantron, Parts and ring reach off
  // the full-key model, the sheets off the shown look's. bg28's case: its only screen, the 804 cube, is in the stage look's key set but not
  // the match look's. Planted twin: measuring the shown look's own model (TECAM) gives the match look no stage, so the camera jumps.
  {
    assets::Model full;
    full.arena = 28;
    const int fm = Mat(full, "main&banner");
    assets::Mesh cube = Mesh(804, fm);
    AddQuad(cube, -200, 1200, 300, 200, 1500, 300, 0.0005f, 0.0005f, 0.9995f, 0.69f);
    AddQuad(cube, -200, 1200, -300, 200, 1500, -300, 0.0005f, 0.0005f, 0.9995f, 0.69f);
    full.meshes.push_back(cube);
    AddRing(full, fm);
    assets::Model stage_look = full, match_look = full;  // the looks' own loads (DropRing'd: no ring)
    te::DropRing(stage_look), te::DropRing(match_look);
    match_look.meshes.erase(std::remove_if(match_look.meshes.begin(), match_look.meshes.end(), [](const assets::Mesh& me) { return me.src_key == 804; }), match_look.meshes.end());
    const te::Stage a = te::Measure(full, at, &stage_look), b = te::Measure(full, at, &match_look);
    CHECK(std::fabs(a.ring_reach - 320.f * std::sqrt(2.f)) < 0.01f);
    CHECK(a.ok && b.ok && a.hung && b.hung && a.tron_key == 804 && b.tron_key == 804);
    CHECK(a.shown_tron_key == 804 && b.shown_tron_key == -1);           // what each look shows
    CHECK(a.sheets.size() == 1 && b.sheets.empty() && a.screens == 1 && b.screens == 0);  // the UV bar: the shown look's
    Camera ca, cb;
    CHECK(te::Frame(ca, a, 1280, 720, 245) && te::Frame(cb, b, 1280, 720, 245));
    const V3 ea = Eye(ca), eb = Eye(cb);
    CHECK(ea.x == eb.x && ea.y == eb.y && ea.z == eb.z && ca.fov == cb.fov && ca.yaw == cb.yaw && ca.pitch == cb.pitch);  // the same camera
    Camera twin;
    CHECK(te::Frame(twin, te::Measure(stage_look, at), 1280, 720, 245));
    CHECK(!te::Frame(twin, te::Measure(match_look, at), 1280, 720, 245));  // the twin: no stage in the match look (the plain ring view)
    // The ring's reach decides "over the ring", not a constant: without the ring loaded no panel hangs over it (the cube's +z face is a
    // plain titantron then), which the full-key model (the ring kept) never is.
    const te::Stage nr = te::Measure(stage_look, at);
    CHECK(nr.ring_reach == 0.f && !nr.hung);
    // A shipped arena's match look shows 800 (the game's pick, r4 = 0) where the stage look shows 804; the camera's titantron stays 804.
    assets::Model shown = m;
    for (assets::Mesh& me : shown.meshes)
      if (me.src_key == 804) me.src_key = 800;
    const te::Stage sm = te::Measure(m, at, &shown);
    CHECK(sm.tron_key == 804 && sm.shown_tron_key == 800 && sm.parts.size() == s.parts.size());
  }
  // ---- S115 TECAM review: the UV bar the panel draws and the share Frame fits above are ONE rule (BarPx). The panel's bar is 34 % of the
  // height but at least 170 d (a phone: 170 / its height in dp, ~0.41 at 411 dp, 0.47 at 360 dp) while Frame's fit holds only below half
  // and assumed at most kMaxBar: the planted twin (the panel's old rule) covers more than Frame framed above on a 360 dp phone.
  {
    auto old_bar = [](float h, float d) { return std::clamp(h * 0.34f, 170.f * d, 300.f * d); };
    CHECK(old_bar(1080.f, 3.f) / 1080.f > te::kMaxBar);  // (the twin: the stage's bottom under the bar)
    for (float d : {1.f, 2.625f, 3.f, 3.5f})
      for (float h : {300.f, 720.f, 1080.f, 1440.f}) CHECK(te::BarPx(h, d) > 0.f && te::BarPx(h, d) / h <= te::kMaxBar + 1e-6f);
    CHECK(std::fabs(te::BarPx(720.f, 1.f) - 244.8f) < 0.01f && std::fabs(te::BarPx(1080.f, 2.625f) - 446.25f) < 0.01f);  // PC 34 %; a 411 dp phone 170 d
    // Frame on a 360 dp landscape phone with the bar the panel now draws: every Part inside the picture above THAT bar (no clamp in between)
    const te::Stage st = MakeStage({P(804, -600, 500, -2000, 600, 1100, -2000), P(20, -900, 0, -2300, 900, 180, -1500)}, 804);
    const float bar = te::BarPx(1080.f, 3.f);
    Camera cam;
    std::string why;
    CHECK(te::Frame(cam, st, 2340, 1080, bar) && PartsInside(cam, st, 2340, 1080, bar / 1080.f, why));
    if (!why.empty()) std::printf("  360 dp phone: %s\n", why.c_str());
  }

  if (fails) {
    std::printf("tron_editor_test: %d FAILED\n", fails);
    return 1;
  }
  std::printf("tron_editor_test: all passed\n");
  return 0;
}
