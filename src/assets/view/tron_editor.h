// S115 TEVIEW (Jarrod's feature request, 2026-12-06: the TRON EDITOR mode of the Arena Viewer, first draft: previews only).
// Pure C++ (no ImGui, no renderer): what the TRON EDITOR reads off a loaded arena model (viewer_main.cpp DoLoad hands it every
// plain arena load while the mode is on) and the fixed stage camera built from it.
//
//   Measure  the stage screens = the arena meshes of pac keys 800..814 (the keys the game's SetupTitan sub_824EC3C0 walks, one screen
//            object per present key: docs\systems\video_tron.md A5), per screen SAMPLER (the material's diffuse name as stored:
//            "main&banner", "titantron_movie", "ppv_header&wall", "ss_header&wall", "mini_tron") one Sheet with the UV islands of every
//            mesh that samples it (an island = triangles joined through shared vertices: the same unit `q movie arena NN` prints).
//            The stage bounds = the world bounds of the screens that are not around the ring, grown by the arena's stage pieces that sit inside the screens' footprint
//            (kStageGrow: [L] a geometric rule, the game keeps no "this slot is the stage" flag that was found); each of them is one Part.
//            The titantron = the screen of the game's big-screen key (TitantronKeys), else a mini_tron screen, else the largest stage screen.
//   Frame    S115 TECAM (Jarrod's design): the camera stands AT THE RING at the titantron's bottom edge (its centre when that bottom is the
//            floor), looks toward the titantron, and the field of view (the zoom) fits every stage Part into the picture above the bottom bar.
//   S115 TECAM2: the camera is the ARENA's, not the look's: Measure reads the stage off the arena loaded with its full screen key set
//            (tron_editor_stage.h LoadFullStage: every key 800..814 its files hold, both looks' slots, the ring kept), the UV sheets off the
//            model the shown look loaded. The ring's reach (Stage::ring_reach) is the ring meshes' own.
//   SheetLabel  the bar's text for a sheet (where each name comes from: see the function).
#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <numeric>
#include <string>
#include <tuple>
#include <vector>

#include "../asset_model.h"
#include "../car_sel.h"  // S115 TECAM: a created arena's id range (TitantronKeys)
#include "../ring_low_keys.h"
#include "camera.h"

namespace view {
namespace tron_editor {

struct UvBox {
  float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
};
// One UV sheet (a screen sampler) of the loaded stage.
struct Sheet {
  std::string sampler;     // the material's diffuse sampler name as stored ("main&banner")
  std::vector<int> keys;   // the pac keys (800..814) of the screen meshes that sample it, sorted
  int meshes = 0;
  std::vector<UvBox> boxes;  // one per UV island (duplicates removed), texture space 0..1 (v down, as the sheet is stored)
  // The picture the stage was loaded with on this sampler (the asset model's own RGBA8 texture of that name: stage_media.h AddTexture), for
  // the UV bar while no video plays on it; empty = none.
  int still_w = 0, still_h = 0;
  std::vector<uint8_t> still;
};
// S115 TECAM: one stage piece the zoom shows (a screen that frames the stage, or a stage slot inside its footprint: Measure), world box.
struct Part {
  int key = -1;
  bool screen = false;
  float mn[3] = {0, 0, 0}, mx[3] = {0, 0, 0};
};
enum TronRule { kTronNone = 0, kTronBigScreen = 1, kTronMini = 2, kTronLargest = 3 };  // how Measure found the titantron
struct Stage {
  bool ok = false;  // the arena has at least one screen mesh
  int arena = -1;
  float mn[3] = {0, 0, 0}, mx[3] = {0, 0, 0};          // the stage bounds (viewer space)
  float scr_mn[3] = {0, 0, 0}, scr_mx[3] = {0, 0, 0};  // the screens' own bounds
  int screens = 0, core = 0, pieces = 0;               // screen meshes; those that frame the stage (not around the ring); stage pieces that grew the bounds
  std::vector<Sheet> sheets;                           // in first-key order (800 first)
  // S115 TECAM (Frame reads these)
  float origin[3] = {0, 0, 0};                         // the arena origin (the load offset) = the ring's centre; its y = the arena floor [L]
  float ring_reach = 0;                                // S115 TECAM2: the ring's own reach from its centre (the farthest corner of a ring mesh's x / z box; 0 = no ring loaded)
  int shown_tron_key = -1;                             // S115 TECAM2: the big-screen key the SHOWN look holds (TitantronKeys order: 800 in the match look); the camera's is tron_key
  int tron_key = -1, tron_rule = kTronNone;            // the titantron's screen key and how it was found; -1 = no screen
  float tron_mn[3] = {0, 0, 0}, tron_mx[3] = {0, 0, 0};  // its world box (every loaded mesh / placed copy of that key)
  std::vector<Part> parts;                             // what the zoom fits: the screens that frame the stage + the stage pieces
  bool hung = false;                                   // the titantron hangs OVER the ring (every screen panel does: bg28's 804 cube)
  float eye_xz[2] = {0, 0};                            // where the eye stands: the ring, or (hung) in front of the titantron's face
  std::vector<Part> tron_panels;                       // every panel of the titantron's key (screen = taken into its box): the test hook's reply
};

constexpr int kScreenKeyLo = 800, kScreenKeyHi = 814;  // SetupTitan's key walk (video_tron.md A5)
constexpr float kStageGrow = 0.25f;                    // [L] the footprint a stage piece must sit inside: the screens' x / z box grown by this share of its larger side
constexpr float kMargin = 1.08f;                       // the framing's margin (8 %)
constexpr float kFloorTol = 100.f;                     // [L] a titantron whose bottom is within this of the floor (below the ring canvas, 111) stands ON it: the eye takes its centre height
constexpr float kMaxBar = 0.45f;                       // the largest bar share: BarPx caps the panel's bar at it (Frame's fit holds only for a bar below half the height)
constexpr float kFovMin = 8.f, kFovMax = 110.f;        // the zoom's range (vertical field of view, degrees)
constexpr float kNearShare = 0.05f;                    // a Part corner nearer than this share of the titantron's distance (along the view) is left out of the fit
constexpr float kStageNear = 0.35f;                   // [L] the stage starts this share of the titantron's distance out from the ring: a piece or screen nearer
                                                       // the ring (the ramp's ring end, the floor and barriers round the ring) is not the stage, and the footprint
                                                       // reaches that far toward the ring (bg30: the stage stands halfway to its far titantron)
constexpr float kHungBack = 3.f;                       // a hung titantron is seen from its face's width x this beyond it
constexpr float kSideCos = 0.25f;                     // [L] a stage screen's centre lies within ~75 degrees of the titantron, seen from the ring
constexpr int kAimSteps = 6;                           // the pitch / zoom fit's passes before the exact one
constexpr size_t kMaxBoxes = 4000;                     // per sheet (a wall mesh has ~390 islands: bg04 key 801)

// S115 TECAM review: the UV bar's height in pixels for a picture `height` tall at UI scale `d`: ONE rule for the bar the panel draws
// (ui_tron_editor.cpp TronEditorPanel::Draw) and the share Frame fits the stage above. 34 % of the height, at least 170 d (the tabs and the
// sheet at finger size: on a phone that is 170 / its height in dp, ~41 % at 411 dp) and at most 300 d, never more than kMaxBar of the height.
inline float BarPx(float height, float d) { return std::min(std::clamp(height * 0.34f, 170.f * d, 300.f * d), height * kMaxBar); }

// The big-screen keys, in the order Measure takes them [C tool: q branches sub_824EA8B8, sub_822AA2F8]: the game's big-screen picker
// sub_824EA8B8 shows 804 on a shipped arena and 808 on a created one (803 when the tron's set 0 byte is 0), and key 800 exactly when the big
// screen is off (the frame grab, on the big screen's place [L]); the created table is the one for ids 200..249 (sub_822AA2F8).
inline std::array<int, 3> TitantronKeys(int arena) {
  return assets::car::IsCustomId(arena) ? std::array<int, 3>{808, 803, 800} : std::array<int, 3>{804, 803, 800};
}

namespace detail {
inline void Grow(float mn[3], float mx[3], const float p[3]) {
  for (int i = 0; i < 3; ++i) mn[i] = std::min(mn[i], p[i]), mx[i] = std::max(mx[i], p[i]);
}
// The world bounds of mesh `me` of `m` placed at `at` (every placed copy). False = no vertices.
inline bool MeshBounds(const assets::Model& m, const assets::Mesh& me, const float at[3], float mn[3], float mx[3]) {
  if (me.vertices.empty()) return false;
  for (int i = 0; i < 3; ++i) mn[i] = 1e30f, mx[i] = -1e30f;
  const assets::Placement* pl = me.placement >= 0 && size_t(me.placement) < m.placements.size() ? &m.placements[size_t(me.placement)] : nullptr;
  const size_t copies = pl && !pl->transforms.empty() ? pl->transforms.size() : 1;
  for (size_t c = 0; c < copies; ++c) {
    for (const assets::Vertex& v : me.vertices) {
      float p[3] = {v.pos[0], v.pos[1], v.pos[2]};
      if (pl && !pl->transforms.empty()) {  // row vectors: p' = p * M (asset_model.h Matrix)
        const assets::Matrix& M = pl->transforms[c];
        const float x = p[0] * M[0] + p[1] * M[4] + p[2] * M[8] + M[12], y = p[0] * M[1] + p[1] * M[5] + p[2] * M[9] + M[13],
                    z = p[0] * M[2] + p[1] * M[6] + p[2] * M[10] + M[14];
        p[0] = x, p[1] = y, p[2] = z;
      }
      for (int i = 0; i < 3; ++i) p[i] += at[i];
      Grow(mn, mx, p);
    }
  }
  return true;
}
inline int Find(std::vector<int>& par, int a) {
  while (par[size_t(a)] != a) a = par[size_t(a)] = par[size_t(par[size_t(a)])];
  return a;
}
// The UV islands of one mesh: triangles joined through shared vertex indices, each island's uv0 box.
inline void Islands(const assets::Mesh& me, std::vector<UvBox>& out) {
  const size_t nv = me.vertices.size();
  if (nv == 0 || me.indices.size() < 3) return;
  std::vector<int> par(nv);
  std::iota(par.begin(), par.end(), 0);
  for (size_t t = 0; t + 2 < me.indices.size(); t += 3) {
    const uint32_t a = me.indices[t], b = me.indices[t + 1], c = me.indices[t + 2];
    if (a >= nv || b >= nv || c >= nv) continue;
    const int ra = Find(par, int(a)), rb = Find(par, int(b));
    if (ra != rb) par[size_t(rb)] = ra;
    const int r2 = Find(par, int(a)), rc = Find(par, int(c));
    if (r2 != rc) par[size_t(rc)] = r2;
  }
  std::map<int, UvBox> box;
  for (size_t t = 0; t + 2 < me.indices.size(); t += 3)
    for (int k = 0; k < 3; ++k) {
      const uint32_t i = me.indices[t + size_t(k)];
      if (i >= nv) continue;
      const float u = me.vertices[i].uv0[0], v = me.vertices[i].uv0[1];
      auto it = box.find(Find(par, int(i)));
      if (it == box.end()) box[Find(par, int(i))] = UvBox{u, v, u, v};
      else it->second.u0 = std::min(it->second.u0, u), it->second.v0 = std::min(it->second.v0, v), it->second.u1 = std::max(it->second.u1, u), it->second.v1 = std::max(it->second.v1, v);
    }
  for (const auto& kv : box) out.push_back(kv.second);
}
inline std::string SamplerOf(const assets::Model& m, const assets::Mesh& me) {
  if (me.material < 0 || size_t(me.material) >= m.materials.size()) return std::string();
  const assets::Material& mt = m.materials[size_t(me.material)];
  if (!mt.diffuse_name.empty()) return mt.diffuse_name;
  return mt.diffuse >= 0 && size_t(mt.diffuse) < m.textures.size() ? m.textures[size_t(mt.diffuse)].name : std::string();
}
// S115 TECAM: the PANELS of a screen mesh: per placed copy, the triangles joined through shared vertex indices, each one's world box (bg00's
// key 804 is one mesh of several panels whose union box holds the ring; bg30's 804 has a panel at each end of the bowl).
inline std::vector<std::array<float, 6>> Panels(const assets::Model& m, const assets::Mesh& me, const float at[3]) {
  std::vector<std::array<float, 6>> out;
  const size_t nv = me.vertices.size();
  if (nv == 0 || me.indices.size() < 3) return out;
  std::vector<int> par(nv);
  std::iota(par.begin(), par.end(), 0);
  std::vector<char> used(nv, 0);
  for (size_t t = 0; t + 2 < me.indices.size(); t += 3) {
    const uint32_t a = me.indices[t], b = me.indices[t + 1], c = me.indices[t + 2];
    if (a >= nv || b >= nv || c >= nv) continue;
    used[a] = used[b] = used[c] = 1;
    const int ra = Find(par, int(a)), rb = Find(par, int(b));
    if (ra != rb) par[size_t(rb)] = ra;
    const int r2 = Find(par, int(a)), rc = Find(par, int(c));
    if (r2 != rc) par[size_t(rc)] = r2;
  }
  const assets::Placement* pl = me.placement >= 0 && size_t(me.placement) < m.placements.size() ? &m.placements[size_t(me.placement)] : nullptr;
  const size_t copies = pl && !pl->transforms.empty() ? pl->transforms.size() : 1;
  for (size_t c = 0; c < copies; ++c) {
    std::map<int, std::array<float, 6>> box;
    for (size_t i = 0; i < nv; ++i) {
      if (!used[i]) continue;
      float p[3] = {me.vertices[i].pos[0], me.vertices[i].pos[1], me.vertices[i].pos[2]};
      if (pl && !pl->transforms.empty()) {  // row vectors: p' = p * M (asset_model.h Matrix), as MeshBounds
        const assets::Matrix& M = pl->transforms[c];
        const float x = p[0] * M[0] + p[1] * M[4] + p[2] * M[8] + M[12], y = p[0] * M[1] + p[1] * M[5] + p[2] * M[9] + M[13],
                    z = p[0] * M[2] + p[1] * M[6] + p[2] * M[10] + M[14];
        p[0] = x, p[1] = y, p[2] = z;
      }
      for (int k = 0; k < 3; ++k) p[k] += at[k];
      auto it = box.find(Find(par, int(i)));
      if (it == box.end()) box[Find(par, int(i))] = {p[0], p[1], p[2], p[0], p[1], p[2]};
      else
        for (int k = 0; k < 3; ++k) it->second[size_t(k)] = std::min(it->second[size_t(k)], p[k]), it->second[size_t(k) + 3] = std::max(it->second[size_t(k) + 3], p[k]);
    }
    for (const auto& kv : box) out.push_back(kv.second);
  }
  return out;
}
}  // namespace detail

inline bool IsRingPiece(const assets::Mesh& me);  // (below, with DropRing)

// Reads the stage off an arena model (`at` = the load's offset). S115 TECAM2: `m` is the arena as its files hold it whatever look is shown
// (tron_editor_stage.h LoadFullStage: every screen key 800..814, both looks' slots, the ring), so the titantron, the Parts and the ring's reach
// (so Frame's camera) are the arena's; the UV sheets, `screens` and `shown_tron_key` are read off `shown`, the model the look loaded (null = `m`).
inline Stage Measure(const assets::Model& m, const float at[3], const assets::Model* shown = nullptr) {
  Stage s;
  s.arena = m.arena;
  for (int i = 0; i < 3; ++i) s.scr_mn[i] = 1e30f, s.scr_mx[i] = -1e30f, s.origin[i] = at[i];
  // S115 TECAM2: the ring's own reach (it replaced the [L] constant kRingReach 900): the farthest x / z box corner of a ring mesh (IsRingPiece:
  // posts, ropes, canvas, covers, skirts, the steps) from the ring's centre. A screen panel whose centre lies within it hangs OVER the ring.
  for (const assets::Mesh& me : m.meshes) {
    float mn[3], mx[3];
    if (!IsRingPiece(me) || !detail::MeshBounds(m, me, at, mn, mx)) continue;
    for (int k = 0; k < 4; ++k) {
      const float x = (k & 1 ? mx[0] : mn[0]) - at[0], z = (k & 2 ? mx[2] : mn[2]) - at[2];
      s.ring_reach = std::max(s.ring_reach, std::sqrt(x * x + z * z));
    }
  }
  // S115 TECAM: every screen PANEL (detail::Panels), with its key, whether it samples mini_tron, and whether its MESH goes around the ring
  // (the mesh's box holds the arena origin: bg04's banner ring 807 made TEVIEW's first draft frame the whole bowl).
  struct Scr {
    std::array<float, 6> b;
    int key;
    bool mini, around_mesh;
  };
  std::vector<Scr> scr;
  for (const assets::Mesh& me : m.meshes) {
    if (me.src_kind != 1 || me.src_key < kScreenKeyLo || me.src_key > kScreenKeyHi) continue;
    float mn[3], mx[3];
    if (!detail::MeshBounds(m, me, at, mn, mx)) continue;
    const bool around = mn[0] < at[0] && mx[0] > at[0] && mn[2] < at[2] && mx[2] > at[2];
    const bool mini = detail::SamplerOf(m, me) == "mini_tron";
    for (const auto& b : detail::Panels(m, me, at)) scr.push_back({b, me.src_key, mini, around});
  }
  // The UV sheets: the SHOWN look's screen meshes, per sampler.
  const assets::Model& sm = shown ? *shown : m;
  std::map<std::string, size_t> by_name;
  std::vector<int> shown_keys;
  for (const assets::Mesh& me : sm.meshes) {
    if (me.src_kind != 1 || me.src_key < kScreenKeyLo || me.src_key > kScreenKeyHi || me.vertices.empty()) continue;
    ++s.screens;
    shown_keys.push_back(me.src_key);
    const std::string name = detail::SamplerOf(sm, me);
    if (name.empty()) continue;
    auto it = by_name.find(name);
    if (it == by_name.end()) {
      it = by_name.emplace(name, s.sheets.size()).first, s.sheets.push_back(Sheet{});
      Sheet& ns = s.sheets.back();
      ns.sampler = name;
      for (const assets::Texture& t : sm.textures)
        if (t.name == name && t.format == assets::TexFormat::kR8G8B8A8 && t.width && t.height && t.data.size() >= size_t(t.width) * t.height * 4) {
          ns.still_w = int(t.width), ns.still_h = int(t.height), ns.still.assign(t.data.begin(), t.data.begin() + std::ptrdiff_t(size_t(t.width) * t.height * 4));
          break;
        }
    }
    Sheet& sh = s.sheets[it->second];
    ++sh.meshes;
    if (std::find(sh.keys.begin(), sh.keys.end(), me.src_key) == sh.keys.end()) sh.keys.push_back(me.src_key);
    if (sh.boxes.size() < kMaxBoxes) detail::Islands(me, sh.boxes);
  }
  for (int k : TitantronKeys(sm.arena))
    if (s.shown_tron_key < 0 && std::find(shown_keys.begin(), shown_keys.end(), k) != shown_keys.end()) s.shown_tron_key = k;
  for (Sheet& sh : s.sheets) {  // duplicates out (the same island on placed copies / repeated meshes), then cap
    std::sort(sh.keys.begin(), sh.keys.end());
    auto key = [](const UvBox& b) { return std::make_tuple(std::lround(b.u0 * 1e4f), std::lround(b.v0 * 1e4f), std::lround(b.u1 * 1e4f), std::lround(b.v1 * 1e4f)); };
    std::sort(sh.boxes.begin(), sh.boxes.end(), [&](const UvBox& a, const UvBox& b) { return key(a) < key(b); });
    sh.boxes.erase(std::unique(sh.boxes.begin(), sh.boxes.end(), [&](const UvBox& a, const UvBox& b) { return key(a) == key(b); }), sh.boxes.end());
    if (sh.boxes.size() > kMaxBoxes) sh.boxes.resize(kMaxBoxes);
  }
  std::stable_sort(s.sheets.begin(), s.sheets.end(), [](const Sheet& a, const Sheet& b) { return a.keys.front() < b.keys.front(); });
  if (scr.empty()) return s;
  // S115 TECAM: the titantron FIRST, then the stage on its side of the ring.
  //   The titantron: a panel whose own box does not hold the ring, of the big-screen key (TitantronKeys), else the largest mini_tron panel
  //   (a created venue whose big-screen part is switched off keeps its mini_tron ovals: car::ScreenSwitchedOn), else the largest panel; the
  //   largest by its upright face (width x height), a tie (1 %) to the one farther along +Z (the entrance side: spots.h). Its box: that panel
  //   and the key's other panels within 45 degrees of it seen from the ring.
  auto holds = [&](const std::array<float, 6>& b) { return b[0] < at[0] && b[3] > at[0] && b[2] < at[2] && b[5] > at[2]; };
  auto face = [](const std::array<float, 6>& b) { return std::max(b[3] - b[0], b[5] - b[2]) * (b[4] - b[1]); };
  auto dir = [&](size_t i, float& x, float& z) {  // the panel centre's horizontal direction from the ring (0, 0 at the ring)
    x = (scr[i].b[0] + scr[i].b[3]) * 0.5f - at[0], z = (scr[i].b[2] + scr[i].b[5]) * 0.5f - at[2];
    const float l = std::sqrt(x * x + z * z);
    if (l > 1.f) x /= l, z /= l;
    else x = z = 0.f;
  };
  auto near_ring = [&](size_t i) {  // its own box holds the ring, or its centre hangs over the ring (within the ring's own reach)
    const float x = (scr[i].b[0] + scr[i].b[3]) * 0.5f - at[0], z = (scr[i].b[2] + scr[i].b[5]) * 0.5f - at[2];
    return holds(scr[i].b) || x * x + z * z < s.ring_reach * s.ring_reach;
  };
  const bool any_stage = std::any_of(scr.begin(), scr.end(), [](const Scr& p) { return !p.around_mesh; });
  auto pick = [&](auto ok, bool near_ok) {
    int best = -1;
    float bf = -1.f, bz = -1e30f;
    for (size_t i = 0; i < scr.size(); ++i) {
      if ((near_ok ? holds(scr[i].b) : near_ring(i)) || !ok(scr[i])) continue;
      const float f = face(scr[i].b), cz = scr[i].b[2] + scr[i].b[5];
      if (f > bf * 1.01f || (f >= bf * 0.99f && cz > bz)) best = int(i), bf = std::max(bf, f), bz = cz;
    }
    return best;
  };
  int t = -1;
  for (int k : TitantronKeys(m.arena))
    if (t < 0 && (t = pick([&](const Scr& p) { return p.key == k; }, false)) >= 0) s.tron_rule = kTronBigScreen;
  if (t < 0 && (t = pick([&](const Scr& p) { return p.mini && (!any_stage || !p.around_mesh); }, false)) >= 0) s.tron_rule = kTronMini;
  if (t < 0 && (t = pick([&](const Scr& p) { return !any_stage || !p.around_mesh; }, false)) >= 0) s.tron_rule = kTronLargest;
  if (t < 0 && (t = pick([](const Scr&) { return true; }, false)) >= 0) s.tron_rule = kTronLargest;
  // every panel hangs over the ring (bg28's 804 cube, its only screen): the titantron is the face of the big-screen key (else the
  // largest) and the eye stands in front of that face (Frame), since from the ring it is overhead and faces away
  for (int k : TitantronKeys(m.arena))
    if (t < 0 && (t = pick([&](const Scr& p) { return p.key == k; }, true)) >= 0) s.tron_rule = kTronBigScreen, s.hung = true;
  if (t < 0 && (t = pick([](const Scr&) { return true; }, true)) >= 0) s.tron_rule = kTronLargest, s.hung = true;
  float tx = 0.f, tz = 0.f;
  for (int i = 0; i < 3; ++i) s.tron_mn[i] = 1e30f, s.tron_mx[i] = -1e30f;
  std::vector<char> tron_panel(scr.size(), 0);
  if (t >= 0) {
    s.tron_key = scr[size_t(t)].key;
    dir(size_t(t), tx, tz);
    // a panel next to it (its centre within 1.5 x the chosen panel's larger side): a split screen joins, a far copy (bg44's second 804
    // panel 6 700 behind the first) does not
    const auto& tb = scr[size_t(t)].b;
    const float tw = std::max({tb[3] - tb[0], tb[5] - tb[2], tb[4] - tb[1]});
    auto next_to_t = [&](size_t i) {
      float d2 = 0.f;
      for (int k = 0; k < 3; ++k) {
        const float d = (scr[i].b[size_t(k)] + scr[i].b[size_t(k) + 3] - tb[size_t(k)] - tb[size_t(k) + 3]) * 0.5f;
        d2 += d * d;
      }
      return d2 < 2.25f * tw * tw;
    };
    for (size_t i = 0; i < scr.size(); ++i) {
      float x = 0.f, z = 0.f;
      dir(i, x, z);
      if (int(i) == t || (scr[i].key == s.tron_key && !(s.hung ? holds(scr[i].b) : near_ring(i)) && x * tx + z * tz >= 0.7071f && next_to_t(i)))
        tron_panel[i] = 1, detail::Grow(s.tron_mn, s.tron_mx, &scr[i].b[0]), detail::Grow(s.tron_mn, s.tron_mx, &scr[i].b[3]);
      if (scr[i].key == s.tron_key) {
        Part p;
        p.key = scr[i].key, p.screen = tron_panel[i] != 0;
        for (int k = 0; k < 3; ++k) p.mn[k] = scr[i].b[size_t(k)], p.mx[k] = scr[i].b[size_t(k) + 3];
        s.tron_panels.push_back(p);
      }
    }
  }
  // The titantron's horizontal distance from the ring, and where the eye stands (Frame): the ring, or in front of a hung titantron's face.
  float dh = 1.f;
  if (t >= 0) {
    const float cx = (s.tron_mn[0] + s.tron_mx[0]) * 0.5f - at[0], cz = (s.tron_mn[2] + s.tron_mx[2]) * 0.5f - at[2];
    dh = std::max(1.f, std::sqrt(cx * cx + cz * cz));
  }
  s.eye_xz[0] = at[0], s.eye_xz[1] = at[2];
  if (s.hung) {
    const float w = std::max(s.tron_mx[0] - s.tron_mn[0], s.tron_mx[2] - s.tron_mn[2]), back = dh + kHungBack * std::max(w, 1.f);
    const float ux = tx == 0.f && tz == 0.f ? 0.f : tx, uz = tx == 0.f && tz == 0.f ? 1.f : tz;
    s.eye_xz[0] = at[0] + ux * back, s.eye_xz[1] = at[2] + uz * back;
  }
  auto reach = [&](const float* mn, const float* mx) {  // how far out from the ring a box starts, along the titantron's direction
    const float ux = tx == 0.f && tz == 0.f ? 0.f : tx, uz = tx == 0.f && tz == 0.f ? 1.f : tz;
    return std::min((mn[0] - at[0]) * ux, (mx[0] - at[0]) * ux) +
           std::min((mn[2] - at[2]) * uz, (mx[2] - at[2]) * uz);
  };
  //   The screens that frame the stage: [L] the panels on the titantron's side of the ring (centre within kSideCos of its direction), at
  //   least kStageNear of its distance out, whose own box does not hold the ring and whose mesh does not go around it (if every mesh
  //   does, all count), and the titantron's panels (a hung titantron: those alone).
  auto add_part = [&](int key, bool screen, const float* mn, const float* mx) {
    Part p;
    p.key = key, p.screen = screen;
    for (int i = 0; i < 3; ++i) p.mn[i] = mn[i], p.mx[i] = mx[i];
    s.parts.push_back(p);
  };
  for (size_t i = 0; i < scr.size(); ++i) {
    float x = 0.f, z = 0.f;
    dir(i, x, z);
    const bool side = (tx == 0.f && tz == 0.f) || x * tx + z * tz >= kSideCos;
    if (!tron_panel[i] && (s.hung || near_ring(i) || !side || (any_stage && scr[i].around_mesh) || reach(&scr[i].b[0], &scr[i].b[3]) < kStageNear * dh)) continue;
    detail::Grow(s.scr_mn, s.scr_mx, &scr[i].b[0]), detail::Grow(s.scr_mn, s.scr_mx, &scr[i].b[3]), ++s.core;
    add_part(scr[i].key, true, &scr[i].b[0], &scr[i].b[3]);
  }
  for (int i = 0; i < 3; ++i) s.mn[i] = s.scr_mn[i], s.mx[i] = s.scr_mx[i];
  // The stage pieces: arena slots (keys below the screens) whose world box lies inside the screens' footprint grown by kStageGrow,
  // from the floor (or the screens' bottom, if lower) to half a screen height above the screens' top.
  const float ext = std::max(s.scr_mx[0] - s.scr_mn[0], s.scr_mx[2] - s.scr_mn[2]), g = ext * kStageGrow;
  const float hgt = std::max(1.f, s.scr_mx[1] - s.scr_mn[1]);
  float lo[3] = {s.scr_mn[0] - g, std::min(s.scr_mn[1], at[1]) - 10.f, s.scr_mn[2] - g};
  float hi[3] = {s.scr_mx[0] + g, s.scr_mx[1] + hgt * 0.5f, s.scr_mx[2] + g};
  // S115 TECAM: the footprint also reaches toward the ring to kStageNear of the titantron's distance; a piece nearer the ring is not
  // the stage; a hung titantron has no stage pieces
  const float nx = at[0] + tx * kStageNear * dh, nz = at[2] + tz * kStageNear * dh;
  lo[0] = std::min(lo[0], nx), hi[0] = std::max(hi[0], nx), lo[2] = std::min(lo[2], nz), hi[2] = std::max(hi[2], nz);
  for (const assets::Mesh& me : m.meshes) {
    if (s.hung) break;
    if (me.src_kind != 1 || me.src_key >= kScreenKeyLo) continue;
    float mn[3], mx[3];
    if (!detail::MeshBounds(m, me, at, mn, mx)) continue;
    bool inside = true;
    for (int i = 0; i < 3; ++i) inside = inside && mn[i] >= lo[i] && mx[i] <= hi[i];
    if (!inside || reach(mn, mx) < kStageNear * dh) continue;
    detail::Grow(s.mn, s.mx, mn), detail::Grow(s.mn, s.mx, mx);
    ++s.pieces;
    add_part(me.src_key, false, mn, mx);
  }
  s.ok = s.core > 0;
  return s;
}

// S115 TECAM (Jarrod's design, docs\DECISIONS.md 2026-12-06 21:5x): the fixed camera for a W x H picture whose bottom `bar_px` pixels are
// covered by the bottom bar. The eye stands AT THE RING (the arena origin's x / z) at the height of the titantron's bottom edge, or of its
// centre when that bottom is the floor (within kFloorTol of the origin's y). It looks toward the titantron: the yaw at its centre, the pitch
// turned so the stage Parts' vertical spread sits at the middle of the picture above the bar. The ZOOM is the field of view: the narrowest
// that holds every corner of every Part inside that picture with kMargin; the Part that needs it most is the outermost (Shot::far_part).
// Written as the orbit camera (camera.h Eye: target = the eye + the view direction x the titantron's distance), so the clip planes and
// every camera reader stay as they were. False = no stage (camera kept).
struct Shot {
  float eye[3] = {0, 0, 0}, aim[3] = {0, 0, 0};  // the eye; the titantron's centre
  bool centre = false;                            // the eye height is the titantron's centre (its bottom is the floor)
  int far_part = -1;                              // the Stage::parts index of the Part that sets the zoom
  int left_out = 0;                               // Part corners left out of the fit (nearer than kNearShare: behind / beside the eye)
  bool clamped = false;                           // the zoom hit kFovMax (a corner can lie outside the picture)
};
inline bool Frame(Camera& c, const Stage& s, int W, int H, float bar_px, Shot* out = nullptr) {
  if (!s.ok || s.tron_key < 0 || s.parts.empty() || W <= 0 || H <= 0) return false;
  const float b = std::clamp(bar_px / float(H), 0.f, kMaxBar), aspect = float(W) / float(H);  // the picture above the bar: ndc y in [-1 + 2b, 1]
  Shot sh;
  for (int i = 0; i < 3; ++i) sh.aim[i] = (s.tron_mn[i] + s.tron_mx[i]) * 0.5f;
  sh.centre = s.tron_mn[1] - s.origin[1] <= kFloorTol;
  sh.eye[0] = s.eye_xz[0], sh.eye[1] = sh.centre ? sh.aim[1] : s.tron_mn[1], sh.eye[2] = s.eye_xz[1];
  const V3 E = {sh.eye[0], sh.eye[1], sh.eye[2]};
  float hx = sh.aim[0] - E.x, hz = sh.aim[2] - E.z, hl = std::sqrt(hx * hx + hz * hz);
  if (hl < 1.f) hx = 0, hz = 1, hl = 1;  // (a titantron straight above the ring: look along +Z, the stage side: spots.h)
  const float yaw = std::atan2(hx, hz) / kDeg, rise = sh.aim[1] - E.y;
  float pitch = std::atan2(rise, hl) / kDeg;
  const float reach = std::max(1.f, std::sqrt(hl * hl + rise * rise));  // the eye -> titantron distance
  float tv = std::tan(kFovMin * kDeg * 0.5f);
  V3 f = FreeForward(yaw, pitch);
  for (int step = 0; step <= kAimSteps; ++step) {
    f = FreeForward(yaw, pitch);
    const V3 r = FreeRight(yaw, pitch), u = Cross(f, r);
    const bool last = step == kAimSteps;
    float lo = 1e30f, hi = -1e30f, xm = 0.f, need = std::tan(kFovMin * kDeg * 0.5f);
    sh.left_out = 0, sh.far_part = -1;
    for (size_t pi = 0; pi < s.parts.size(); ++pi) {
      const Part& p = s.parts[pi];
      for (int k = 0; k < 8; ++k) {
        const V3 d = {(k & 1 ? p.mx[0] : p.mn[0]) - E.x, (k & 2 ? p.mx[1] : p.mn[1]) - E.y, (k & 4 ? p.mx[2] : p.mn[2]) - E.z};
        const float zf = Dot(d, f);
        if (zf < kNearShare * reach) { ++sh.left_out; continue; }
        const float tx = Dot(d, r) / zf, ty = Dot(d, u) / zf;
        lo = std::min(lo, ty), hi = std::max(hi, ty), xm = std::max(xm, std::fabs(tx));
        // the exact need at this pitch: ndc x = tx / (tv aspect) in [-1, 1], ndc y = ty / tv in [-1 + 2b, 1]
        const float n = kMargin * std::max({std::fabs(tx) / aspect, ty, -ty / (1.f - 2.f * b)});
        if (n > need) need = n, sh.far_part = int(pi);
      }
    }
    if (hi < lo) return false;  // no Part in front of the eye
    if (last) {
      tv = need;
      break;
    }
    tv = kMargin * std::max(xm / aspect, (hi - lo) * 0.5f / (1.f - b));
    pitch += (std::atan((lo + hi) * 0.5f) - std::atan(b * tv)) / kDeg;  // the spread's middle onto the free picture's middle (ndc y = b)
    pitch = std::clamp(pitch, -80.f, 80.f);
  }
  const float fov = 2.f * std::atan(tv) / kDeg;
  sh.clamped = fov > kFovMax;
  c.use_vp = false, c.free = false, c.fov = std::clamp(fov, kFovMin, kFovMax), c.dist = reach;
  c.yaw = std::fmod(yaw + 540.f, 360.f), c.pitch = -pitch;  // camera.h Eye: target + (cos p sin yaw, sin p, cos p cos yaw) x dist = the eye
  c.target[0] = E.x + f.x * reach, c.target[1] = E.y + f.y * reach, c.target[2] = E.z + f.z * reach;
  if (out) *out = sh;
  return true;
}

// The bar's text for a sheet (the tab and the big label). Where each word comes from:
//   the sampler names are the arena files' own (q movie arena NN: `main&banner`, `titantron_movie`, `ppv_header&wall`, `ss_header&wall`,
//   `mini_tron`); the game reads none of them (it picks a screen's movie by its key: video_tron.md A5), so the words are ours:
//   TITANTRON   part_names.h's category "Titantron" ("Titantron Screen" = titantron_movie, "Main Screen and Banner" = main&banner);
//   BANNERS     main&banner = the whole 320x320 tron sheet, the big screen rows 0-223, the banner strips below (tron_video.h header, the
//               export's layout): islands that start below row 224 (v >= 0.7) feed the BANNERS, the rest the TITANTRON;
//   WALL        the sampler's own word ("header&wall"), part_names.h "Stage Header and Wall", tron_video.h's layer "wall";
//   MINITRON    part_names.h "Mini-Tron" (video_tron.md A6 calls channel 2's selector the entrant's MINI-TRON word).
inline std::string SheetLabel(const Sheet& s) {
  if (s.sampler == "main&banner") {
    bool big = false, ban = false;
    for (const UvBox& b : s.boxes) (b.v0 < 0.695f ? big : ban) = true;
    return big && ban ? "TITANTRON + BANNERS" : ban ? "BANNERS" : "TITANTRON";
  }
  if (s.sampler == "titantron_movie") return "TITANTRON";
  if (s.sampler == "ppv_header&wall" || s.sampler == "ss_header&wall") return "WALL";
  if (s.sampler == "mini_tron") return "MINITRON";
  std::string u = s.sampler;
  for (char& ch : u) ch = char(std::toupper(static_cast<unsigned char>(ch)));
  return u;
}

// The tab texts, one per sheet: SheetLabel, with the sampler name added where two sheets would read the same ("WALL (ppv_header&wall)").
inline std::vector<std::string> TabLabels(const Stage& s) {
  std::vector<std::string> t;
  for (const Sheet& sh : s.sheets) t.push_back(SheetLabel(sh));
  std::vector<std::string> out = t;
  for (size_t i = 0; i < t.size(); ++i)
    if (std::count(t.begin(), t.end(), t[i]) > 1) out[i] += " (" + s.sheets[i].sampler + ")";
  return out;
}

// The tron picker's stock list (main session, S115 2026-12-06: "lists only real titantrons"): the numbers of the tron export folder `dir`
// that have a titantron sheet or video, NNN.png / NNN.mp4 / NNN.alpha.mp4 (tron_video.h Resolve, stage_media.h Apply read those). A number
// with only evtmov\MVSW / MVSB / MOV / MVAB movies is no titantron and stays off (those movies still play on the wall / mini screens).
inline std::vector<int> TitantronNumbers(const std::filesystem::path& dir) {
  namespace fs = std::filesystem;
  std::vector<int> v;
  std::error_code ec;
  if (dir.empty() || !fs::is_directory(dir, ec)) return v;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    if (!e.is_regular_file(ec)) continue;
    const std::string ext = e.path().extension().string();
    std::string stem = e.path().stem().string();
    if (ext == ".mp4" && stem.size() > 6 && stem.compare(stem.size() - 6, 6, ".alpha") == 0) stem.resize(stem.size() - 6);
    if (ext != ".png" && ext != ".mp4") continue;
    if (stem.empty() || stem.size() >= 6 || !std::all_of(stem.begin(), stem.end(), [](char c) { return c >= '0' && c <= '9'; })) continue;
    v.push_back(std::atoi(stem.c_str()));
  }
  std::sort(v.begin(), v.end());
  v.erase(std::unique(v.begin(), v.end()), v.end());
  return v;
}

// S115 TEFIX (Jarrod 2026-12-06: "fix the texture"): the UV bar's picture upload. The next picture of the SAME size is written into the
// texture the bar holds (kUpdate: ui::Backend::UpdateTexture); a first picture or another size makes a new one (kRemake); no picture frees it.
enum class PicStep { kUpdate, kRemake, kFree };
inline PicStep PlanPicture(bool have_tex, int tex_w, int tex_h, int w, int h) {
  if (w <= 0 || h <= 0) return PicStep::kFree;
  return have_tex && tex_w == w && tex_h == h ? PicStep::kUpdate : PicStep::kRemake;
}

// S115 TEFIX (Jarrod 2026-12-06: "should also just hide the ring in this mode"): the TRON EDITOR draws no ring. A ring piece = an arena
// slot of the ring set: the normal keys 951-982 (posts, turnbuckles, canvas, ropes, covers, skirts and their low-detail twins:
// ring_game_space.h kEntries, ring_low_keys.h kRingLowKeys; the same range renderer_scene's rf_c_core.cpp calls Part::Ring) and a created
// arena's alt ring 1017-1083 (ring_low_keys.h IsAltRingKey; docs\formats\create_an_arena.md), or the ring steps prop (asset_load_impl.h
// LoadArena: AddProp's label "ring steps"). Not 983-999: a created arena's CAEN holds collision at 995-999 (create_an_arena.md layout).
// The announce desk and every other slot / prop stay.
inline bool IsRingPiece(const assets::Mesh& me) {
  if (me.src_kind == 1) return (me.src_key >= 951 && me.src_key <= 982) || assets::IsAltRingKey(me.src_key);
  return me.src_kind == 4 && me.part.rfind("ring steps ", 0) == 0;
}
// Drops the ring pieces of an arena model before it is uploaded (viewer_main.cpp DoLoad, in the mode only). Materials, textures and
// placements stay (meshes index them, never the reverse). Measure reads the ring's reach off them (S115 TECAM2: its model is the full-key
// load, which keeps the ring; the shown model it gets the sheets from is the dropped one). Returns how many meshes went.
inline size_t DropRing(assets::Model& m) {
  const size_t before = m.meshes.size();
  m.meshes.erase(std::remove_if(m.meshes.begin(), m.meshes.end(), [](const assets::Mesh& me) { return IsRingPiece(me); }), m.meshes.end());
  return before - m.meshes.size();
}

}  // namespace tron_editor
}  // namespace view
