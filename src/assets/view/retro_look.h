// S115 V3LIGHTPOST (docs\research\s115\V3LIGHTPOST.md; VIEWRDR lane V3): the arena's post settings and the retro "VTGE" screen overlay as the GAME builds them, from the player's
// own files, for the Arena Viewer's scene-record writer (writer_post.cpp). Pure: bytes in, words / rows out (tools\assets\retro_look_unit.cpp runs THIS; no file, no renderer).
//  * The post preset: sub_827F19C0 (post_preset_load_by_arena) fills the post settings object S from the arena table T = [0x83924768]: lists T+24 / +28 / +32 / +36 / +40 =
//    pac\misc02_ingame.pac leaves p0/102/0..4 (docs\formats\misc02_ingame_arena_post.md), index = the arena id; a created arena (200-249) is remapped first to the real bg id its venue
//    borrows (sub_822A7ED8, assets::arena_lm::RemapId; 99 when unknown).
//  * The overlay: the stage component VTGE (load sub_82594E30, draw sub_82594808 after the post combine) takes the arena record's bytes +41 / +42 / +43 (pac\misc01_Start.pac p0/2:
//    docs\formats\misc01_start_stg_vintage.md) of its LOOK KEY. A shipped arena's key is its id; a created arena with an era (card +202) is reloaded by the created-arena loader
//    sub_8342AA30 with 28 / 33 / 40 for era 1 / 2 / 3 (above 3: 28) (docs\research\s115\TECAAERA.md). One rule for both: LookKey.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "../arena_lm.h"
#include "../../vintage_grain_rate_core.h"   // review: GrainPeriod (the grain picture's hold, the game build's rule)
#include "../../renderer_scene/rows_inputs.h"
#include "../../renderer_scene/rows_quad2d.h"

namespace view::retro {

// TEST ONLY (tools\assets\retro_look_unit.cpp --plant NAME; the viewer never sets it): 1 = LookKey ignores the era (the state before this lane: a created arena drew no overlay).
inline std::atomic<int> g_plant{0};

// The VTGE load key of arena `arena` with a created arena's era byte `era` (0 = none). A shipped arena: its own id (its record's bytes decide: 28-45 hold an overlay, every other
// record 0 / 0 / 0). A created arena (200-249) with an era: 28 / 33 / 40 for era 1 / 2 / 3, 28 above 3 (sub_8342AA30 +0x600..+0x6B0, the call at 0x8342B0E0). A created arena without an era:
// its own id, whose record key is 200 (sub_822C3440: 200-249 -> 200; bytes 0 / 0 / 0: no overlay).
inline int LookKey(int arena, int era) {
  if (arena >= 200 && arena <= 249 && era > 0 && g_plant.load(std::memory_order_relaxed) != 1) return era == 2 ? 33 : era == 3 ? 40 : 28;
  return arena;
}

// The bytes +41 (darkening alpha), +42 (grain alpha), +43 (vignette alpha) of the record of `key` in misc01_Start p0/2 (12-byte head, LE u32 count at +4, 108-byte rows from +12; the row's key =
// its byte +4, a created arena's 200-249 -> 200). false = the leaf is not the table (no overlay); a key with no row reads 0 / 0 / 0, as the game's finder does.
inline bool StgBytes(const std::vector<uint8_t>& stg, int key, int out[3]) {
  out[0] = out[1] = out[2] = 0;
  if (stg.size() < 12) return false;
  uint32_t n = 0;
  std::memcpy(&n, stg.data() + 4, 4);
  const int k = key >= 200 && key <= 249 ? 200 : key;
  for (uint32_t i = 0; i < n; ++i) {
    const size_t r = 12 + 108 * size_t(i);
    if (r + 108 > stg.size()) return false;
    if (int(stg[r + 4]) == k) {
      out[0] = stg[r + 41], out[1] = stg[r + 42], out[2] = stg[r + 43];
      return true;
    }
  }
  return true;
}

inline uint32_t Be(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline float Fw(const uint8_t* r, int w) {   // the record's word w read as the game's lfs does (a big-endian f32)
  const uint32_t v = Be(r + 4 * w);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
inline int32_t Iw(const uint8_t* r, int w) { return int32_t(Be(r + 4 * w)); }
inline void PutF(uint32_t* s, uint32_t off, float v) { std::memcpy(&s[off / 4], &v, 4); }
inline void PutU(uint32_t* s, uint32_t off, uint32_t v) { s[off / 4] = v; }

// Record `id` of a p0/102/N leaf (EDAT: count = BE u32 at +20, the pointer array at 8 + BE u32 at +32, record = leaf + 8 + pointer: arena_lm.h ParseLeaf's layout) when it holds `words`
// words inside the leaf; null = none (the game's `id < count` guard, and ours on the untrusted bytes).
inline const uint8_t* Row(const std::vector<uint8_t>& leaf, int id, size_t words) {
  if (id < 0 || leaf.size() < 40 || std::memcmp(leaf.data() + 8, "EDAT", 4) != 0) return nullptr;
  const uint32_t count = Be(leaf.data() + 20);
  const size_t arr = size_t(8) + Be(leaf.data() + 32);
  if (uint32_t(id) >= count || arr + 4 * (size_t(id) + 1) > leaf.size()) return nullptr;
  const size_t r = size_t(8) + Be(leaf.data() + arr + 4 * size_t(id));
  if (r + 4 * words > leaf.size()) return nullptr;
  return leaf.data() + r;
}

// sub_827F19C0's stores into S for list index `id` (the arena id, a created arena's already remapped), from `leaves`[0..4] = p0/102/0..4 = T+24, T+28, T+32, T+36, T+40; `s` = S's first
// kPostSettingsWords words (rdr_scene::PostParamsRow::s). Every number as the game makes it: lfs words times the f32 constants (0.0001 0x82004F64, 0.01 0x82003C8C, 1e-5 0x82010F50), the
// flags `word == 1`, the fog list's ints converted (fcfid). [C tool: q branches sub_827F19C0 +0xA0..+0x3F0; the row words: q decomp sub_827F19C0 +0x64..+0x2F0]
// Not ported: sub_82BCB030 (S+224..+276 defaults, read only while S+224 is set; T+36 sets it in no arena of the player's file) and the plane module's words (T+48: [0x83924758], not S).
inline void ApplyPreset(const std::vector<uint8_t> leaves[5], int id, uint32_t* s) {
  if (id < 0 || id >= 100) return;   // +0x38: the whole store block is skipped for id >= 100 (a signed compare)
  constexpr float k4 = 0.0001f, k2 = 0.01f, k5 = 1e-05f;
  if (const uint8_t* r = Row(leaves[1], id, 28)) {   // T+28: the depth-of-field flag, cap and floor and the two match presets
    PutU(s, 4, Be(r));
    PutF(s, 20, Fw(r, 1) * k4);
    PutU(s, 36, 0), PutU(s, 40, 0);
    PutF(s, 44, 0.f);
    PutF(s, 32, Fw(r, 2) * k4);
    PutF(s, 48, Fw(r, 3)), PutF(s, 52, Fw(r, 4));
    PutF(s, 24, 0.f), PutF(s, 28, 0.f);
    PutF(s, 8, 0.9956f), PutF(s, 12, 0.72f), PutF(s, 16, 0.9971f);   // 0x82033F54 / 0x82006884 / 0x82033F50
    PutF(s, 104, Fw(r, 5)), PutF(s, 108, Fw(r, 6) * k4), PutF(s, 112, Fw(r, 7)), PutF(s, 116, Fw(r, 8)), PutF(s, 120, Fw(r, 9)), PutF(s, 124, Fw(r, 10));
    PutF(s, 128, Fw(r, 11) * k5);
    PutF(s, 132, Fw(r, 12)), PutF(s, 136, Fw(r, 13) * k4), PutF(s, 140, Fw(r, 14)), PutF(s, 144, Fw(r, 15)), PutF(s, 148, Fw(r, 16)), PutF(s, 152, Fw(r, 17));
    PutF(s, 156, Fw(r, 18) * k5);
    PutF(s, 60, Fw(r, 23)), PutF(s, 64, Fw(r, 24)), PutF(s, 72, Fw(r, 26)), PutF(s, 76, Fw(r, 27));
  }
  if (const uint8_t* r = Row(leaves[0], id, 6)) {   // T+24: the HDR flags (bloom, tonemap, night) and the bloom / star strengths and the bright threshold
    PutU(s, 176, Be(r) == 1u), PutU(s, 180, Be(r + 4) == 1u), PutU(s, 184, Be(r + 8) == 1u);
    PutF(s, 188, Fw(r, 3) * k2), PutF(s, 192, Fw(r, 4) * k2), PutF(s, 196, Fw(r, 5) * k2);
  }
  if (const uint8_t* r = Row(leaves[2], id, 4)) {   // T+32: the monotone (the retro arenas' sepia) and its colour
    PutU(s, 208, Be(r) == 1u);
    PutF(s, 212, Fw(r, 1) * k2), PutF(s, 216, Fw(r, 2) * k2), PutF(s, 220, Fw(r, 3) * k2);
  }
  if (const uint8_t* r = Row(leaves[3], id, 2)) {   // T+36: the afterimage switch and its alpha
    PutU(s, 224, Be(r) == 1u);
    PutF(s, 228, Fw(r, 1) * k2);
  }
  if (const uint8_t* r = Row(leaves[4], id, 10)) {   // T+40: the fog word and the haze (ints)
    PutU(s, 656, Be(r)), PutU(s, 660, Be(r + 4));
    PutF(s, 676, float(Iw(r, 2)) * k2), PutF(s, 680, float(Iw(r, 3)) * k2), PutF(s, 684, float(Iw(r, 4)) * k2);
    PutF(s, 664, float(Iw(r, 5)) * k2), PutF(s, 668, float(Iw(r, 6)) * k2), PutF(s, 672, float(Iw(r, 7)) * k2);
    PutF(s, 688, float(Iw(r, 8)) * k2);
    PutF(s, 692, float(Iw(r, 9)) * k5);
  }
}

// The viewer's own picture keys of the overlay's rows (Quad2D::tex_key[0]; final_own.cpp FinalSteps resolves them to the bgEtc textures STGE/VTGN frame 0..2 and STGE/VTGL).
inline constexpr uint32_t kGrainKey = 0x56544E00u, kCornerKey = 0x56544C00u;
// The grain frame shown at viewer frame `frame`, as the game's code steps it [C: the draw sub_82594808 adds the tick step [0x8392DC74] (60 / fps) to its timer (component +1964) each draw
// and, when the timer reaches the period word (+1968, written 3 by the ctor sub_825942E8), resets it to 0 and steps the picture (+1) mod 3]. The game's own retro scene runs at 30 (step 2):
// a picture lasts 2 updates = 66.7 ms (the capture a30_match's "every 2 frames", docs\research\s103\VTG.md section 2.2). The game build at 60 holds it as long through the lever's
// compensation (src\vintage_grain_rate_core.h GrainPeriod: 4 updates of step 1); the viewer takes the same rule for its frames [L: a viewer frame is one 60 Hz frame].
inline constexpr uint32_t kGrainPeriodWord = 3;
inline uint32_t GrainFrame(uint64_t frame) {
  static const uint32_t hold = wwe2k14::vintage::GrainPeriod(kGrainPeriodWord, 2, 30, 1.0f);   // HoldFactor 2 (60 over the scene's own 30), step 1: 4 frames
  return uint32_t((frame / hold) % 3);
}

// The VTGE overlay of record bytes `a` (+41 / +42 / +43) at viewer frame `frame`, appended to `out` as the game's 2D layer rows: every row on the final frame (1280 x 720 root), alpha blended,
// in the draw's order (sub_82594808): the darkening rect (when +41 > 0), the grain sprite (+42 > 0), the vignette corner four times (+43 > 0). Sizes and colours as the per-frame setup
// sub_825944A8 makes them [C, VTG.md "VTG2"]: the rect (0, 0)-(1280, 720) colour (0, 0, 0, a41 / 255); the grain (0, 0)-(1280, 1280), uv 0..15 (tiled: sampler address 0 = wrap
// [L: the sprite's address word is not read; 15 tiles need it]), colour (1, 1, 1, a42 / 255); the corner 426.67 x 240 at the four screen corners, colour (1, 1, 1, a43 / 255), its uv mirrored
// so the texture's dark corner (the TOP-LEFT of STGE/VTGL: alpha 188 there, ~0 at the other three corners [C: the player's bgEtc.pac PACH 67]) sits in each screen corner.
inline void VtgeRows(const int a[3], uint64_t frame, std::vector<rdr_scene::Quad2D>& out) {
  using namespace rdr_scene;
  uint32_t seq = out.empty() ? 1u : out.back().seq + 1u;
  const auto base = [&](uint8_t kind) {
    Quad2D q;
    q.frame = uint32_t(frame);
    q.seq = seq++;
    q.site = kind == kQkRect ? 0x82BC3EE8u : 0x82BC5688u;   // the T_Rect / T_Sprite leaves' call sites (rows_quad2d.h)
    q.kind = kind;
    q.pass = kQpFinal;
    q.blend = kQbAlpha;
    q.prim = 13;   // a quad list (the sprite leaf's word; the drawer takes the four vertices in perimeter order)
    q.nverts = 4;
    q.stride_bytes = kind == kQkRect ? 12 : 20;
    q.have = kQhVerts | kQhPosScale | kQhColour | kQhProj | kQhBlend | kQhScissor | kQhTarget;
    q.pos_scale[0] = 2.f / 1280.f, q.pos_scale[1] = 2.f / 720.f;
    q.target_size[0] = 1280, q.target_size[1] = 720;
    q.viewport[2] = 1280, q.viewport[3] = 720;
    return q;
  };
  // corners in perimeter order: top-left, top-right, bottom-right, bottom-left; uv (u0, v0) at the top-left corner of the quad, (u1, v1) at the bottom-right
  const auto place = [](Quad2D& q, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) {
    const float xs[4] = {x0, x1, x1, x0}, ys[4] = {y0, y0, y1, y1}, us[4] = {u0, u1, u1, u0}, vs[4] = {v0, v0, v1, v1};
    for (int i = 0; i < 4; ++i) q.verts[i][0] = xs[i], q.verts[i][1] = ys[i], q.verts[i][2] = 0.f, q.verts[i][3] = us[i], q.verts[i][4] = vs[i];
  };
  if (a[0] > 0) {
    Quad2D q = base(kQkRect);
    place(q, 0.f, 0.f, 1280.f, 720.f, 0.f, 0.f, 0.f, 0.f);
    q.color[0] = q.color[1] = q.color[2] = 0.f, q.color[3] = float(a[0]) / 255.f;
    out.push_back(q);
  }
  if (a[1] > 0) {
    Quad2D q = base(kQkSprite);
    place(q, 0.f, 0.f, 1280.f, 1280.f, 0.f, 0.f, 15.f, 15.f);
    q.color[0] = q.color[1] = q.color[2] = 1.f, q.color[3] = float(a[1]) / 255.f;
    q.have |= kQhPlanes | kQhAddress;
    q.address = 0;   // wrap
    q.tex_key[0] = kGrainKey + GrainFrame(frame);
    out.push_back(q);
  }
  if (a[2] > 0) {
    const float w = 1280.f / 3.f, h = 720.f / 3.f;
    const float x[2] = {0.f, 1280.f - w}, y[2] = {0.f, 720.f - h};
    for (int cy = 0; cy < 2; ++cy)
      for (int cx = 0; cx < 2; ++cx) {
        Quad2D q = base(kQkSprite);
        place(q, x[cx], y[cy], x[cx] + w, y[cy] + h, float(cx), float(cy), float(1 - cx), float(1 - cy));
        q.color[0] = q.color[1] = q.color[2] = 1.f, q.color[3] = float(a[2]) / 255.f;
        q.have |= kQhPlanes | kQhAddress;
        q.address = 2;   // clamp to edge
        q.tex_key[0] = kCornerKey;
        out.push_back(q);
      }
  }
}

}  // namespace view::retro
