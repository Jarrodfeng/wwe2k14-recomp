// S115 TECAAPAINT (docs\research\s115\TECAAPAINT.md): a created arena's PAINT and LOGOS (Create an Arena: the player's patterns, colours and
// placed logos) composed offline from the save's work blob and the game's own catalogue files, the way the game's live paint road does it in a
// match load, then put into a loaded model's textures BY NAME (the game repaints the stage's own texture objects, found by name).
// The game's chain (read from the listings; the note carries the addresses and marks):
//   * the paint manager paints categories 0..27 in order (sub_822A3738 / sub_822A5380): category 3 (the ropes) paints no picture (its twelve
//     colours go to the rope draw: renderer_scene\car_rope_colours.h); 16..19 and 22 are skipped when the arena's CAEN part has no mini-tron /
//     wall / header / stage front (bytes 0..3 / 45 of the part's 48-byte row in /CART/PRTS entry 0; sub_822A6F78, sub_822A6D88, sub_822A6EF0).
//   * per category: the catalogue kind (sub_822AAC30), the pattern number = u16 +16 of its 20-byte colour entry (work +156, entry sub_822AAD90;
//     0 for a single-colour category, sub_822AA1D0), the sub-index (sub_822A3B70). Its pictures are pac\car\carKK.pac PACH <pattern>, entries in
//     order (sub_822B0AF8 / sub_822B1CC0 / sub_822AFDC0): A = entry <sub-index>, B = entry sub-index + 1 (16..19), the third picture entry 4 / 1 /
//     sub-index + 1 (sub_822B7218's categories).
//   * a picture is a colour-mapped TGA: its palette turned B,G,R,A -> A,R,G,B and its rows flipped (sub_822B6030, sub_822A9E20, sub_822A9EB8),
//     recoloured by the /CART/TEXP record of (kind, pattern) (sub_822B5370: four palette index RANGES, each multiplied by its slot colour,
//     sub_8332D328; the gradient variant sub_822B48C0), then expanded to an 8888 picture (sub_822B4848).
//   * logos: the work blob's 45 records (+616), in record order, up to 15 per category (sub_822B1620, sub_822B7AD8): each design rasterised at the
//     target texture's size (sub_822B6378: rotated, scaled, centred on its position; its palette tinted by the record's four colours) and laid in
//     (sub_822B4E40) on the B picture of a logo-layer category (8, 9, 11, 16..22; B starts transparent) or on the A picture of any other.
//   * each picture is written level by level into its texture (sub_822B5808): level 0 = the first W x H texels of the 8888 buffer (the texture's
//     own size), each smaller level the 2x2 byte average of the one before (sub_822D9ED8); a DXT1 target keeps no alpha (threshold 0.0).
// Ours: Apply() = that chain on bytes (a unit feeds it planted bytes); ApplyFromSave() reads the .car work blob and opens the pacs through the
// caller's opener (the viewer: pac::Open on its GameFiles). The painted textures become RGBA8 (every level); nothing else of the model changes
// but the alpha share of a material whose diffuse was painted (the loader's own rule, as scene_live\car_paint.h Apply does on the live road).
// What the files cannot give is a named hole in the report, never a guess. Header only; needs stb_image.h before it (pac.h). Never writes a file.
#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "alpha_share.h"
#include "asset_model.h"
#include "created_arenas.h"
#include "pac.h"

namespace assets {
namespace car {
namespace paint {

inline constexpr int kCategories = 28;
inline constexpr size_t kColoursAt = 156, kColourStride = 20, kSinglesAt = 536;   // the work blob's colour entries and single colours (sub_822AE3D8)
inline constexpr size_t kRecordsAt = 616, kRecordSize = 32, kRecords = 45;         // the logo records (sub_822AE3D8 +0x23C..+0x308)
inline constexpr int kSlotsPerCategory = 15;                                       // sub_822B1620: a category view takes at most 15 records
inline constexpr size_t kLogoSizeAt = 487439, kLogoPaletteAt = 487500, kLogoPlaneAt = 495692;   // the arena's own logo store (sub_822AFAF8)
inline constexpr uint8_t kPlayerLogoKind = 26;
inline constexpr uint32_t kTexpKeyBase = 1000;     // /CART/TEXP: key 1000 + kind = u16 count (LE), 2 bytes, then count x 28-byte records (sub_822B2CD0)
inline constexpr size_t kTexpRecord = 28, kPrtsRow = 48;
inline constexpr float kGradientFloor = 0.85f;     // sub_822B48C0 [0x835DDF8C]

// Test plants (tools\tests\created_arena_paint_test.cpp): each breaks one game rule so a NAMED check fails. 0 = none.
inline int g_paint_plant = 0;

// sub_822B2E98: the texture names a category paints (A = its picture, B = its logo layer, third = the picture sub_822B7218 writes). Lowercase:
// the game's lookup lowercases both sides (sub_82BA99B8).
inline constexpr const char* kNameA[kCategories] = {"rin_ep01", "rin_ep02", "rin_mat00", "ar_rop01", "rin_tb03", "rin_tb02", "rin_tb01",
                                                    "rin_tb04", "rin_pos01", "rin_pos02", "ar_dm", "ar_fence", "rin_fen01", "ji_top",
                                                    "ji_bl", "banner01", "caa_m_torona", "caa_walla_l", "caa_walla_r", "caa_headdera", "caa_floor",
                                                    "caa_slope", "caa_s_flont", "caa_glow00", "caa_glow01", "caa_glow02", "caa_b_g_010", "caa_b_g_011"};
inline const char* NameB(int k) {
  switch (k) {
    case 8: return "design_01";
    case 9: return "design_02";
    case 11: return "design";
    case 16: return "caa_m_toronb";
    case 17: return "caa_wallb_l";
    case 18: return "caa_wallb_r";
    case 19: return "caa_headderb";
    case 20: return "design_03";
    case 21: return "design_05";
    case 22: return "design_04";
    default: return nullptr;
  }
}
inline const char* NameThird(int k) {
  if (k >= 4 && k <= 7) return "rin_tb00_n";
  switch (k) {
    case 10: return "ar_dm_n";
    case 11: return "ar_fence_n";
    case 15: return "banner02";
    case 20: return "caa_floor_n";
    case 21: return "caa_slope_n";
    default: return nullptr;
  }
}
// sub_822AAC30: the category's catalogue kind (= the carKK.pac it loads its pattern from).
inline int KindOf(int k) {
  static constexpr uint8_t t[kCategories] = {0, 0, 1, 2, 3, 3, 3, 3, 4, 4, 5, 6, 6, 7, 7, 8, 9, 10, 10, 11, 12, 13, 14, 15, 15, 15, 16, 16};
  return k >= 0 && k < kCategories ? t[k] : -1;
}
// sub_822A3B70: the category's sub-index within its kind (the A picture's entry).
inline int SubIndexOf(int k) {
  if (k == 0 || k == 1) return k;
  if (k >= 4 && k <= 7) return k - 4;
  if (k == 8 || k == 9) return k - 8;
  if (k == 14) return 1;
  if (k == 17 || k == 18) return (k - 17) * 2;
  if (k >= 23 && k <= 25) return k - 23;
  if (k == 26 || k == 27) return k - 26;
  return 0;
}
// sub_822AA1D0: one colour (work +536 + 4 * entry) instead of a 20-byte entry with a pattern.
inline bool SingleColour(int k) { return k == 3 || k == 10 || k == 12 || k == 14 || (k >= 23 && k <= 27); }
// sub_822AAD90: the category's colour entry (a 20-byte entry, or a single colour's index).
inline int EntryOf(int k) {
  static constexpr uint8_t t[kCategories] = {0, 1, 2, 0, 3, 4, 5, 6, 7, 8, 12, 9, 13, 10, 14, 11, 12, 13, 14, 15, 16, 17, 18, 15, 16, 17, 18, 19};
  return k >= 0 && k < kCategories ? t[k] : 0;
}
// sub_822AA490: a category with a logo layer (its logos go into B).
inline bool LogoLayer(int k) { return k == 8 || k == 9 || k == 11 || (k >= 16 && k <= 22); }
// sub_822AA878: the category slot a (kind, pattern, sub-index) load fills. A category paints only what was loaded into its own slot.
inline int TableIndex(int kind, int pattern, int sub) {
  switch (kind) {
    case 0: return sub & 255;
    case 1: return (sub + 2) & 255;
    case 2: return (sub + 3) & 255;
    case 3: return (sub + 4) & 255;
    case 4: return (sub + 8) & 255;
    case 5: return (sub + 10) & 255;
    case 6: return pattern >= 1 ? 11 : 12;
    case 7: return (sub + 13) & 255;
    case 8: return (sub + 15) & 255;
    case 9: return (sub + 16) & 255;
    case 10: return (((sub >> 1) & 127) + 17) & 255;
    case 11: return (sub + 19) & 255;
    case 12: return (sub + 20) & 255;
    case 13: return (sub + 21) & 255;
    case 14: return (sub + 22) & 255;
    case 15: return (sub + 23) & 255;
    case 16: return (sub + 26) & 255;
    default: return -1;
  }
}
// sub_822B0AF8: how many entries the pattern loader takes from a kind's PACH.
inline int PictureCount(int kind) {
  static constexpr uint8_t t[17] = {2, 3, 13, 5, 2, 2, 5, 9, 2, 2, 4, 2, 2, 2, 1, 3, 4};
  return kind >= 0 && kind <= 16 ? t[kind] : 0;
}
// sub_822AFDC0: the entry of the third picture ([cat+36]) and of the B pattern ([cat+40]); -1 = none.
inline int ThirdEntry(int k, int sub) {
  if ((k >= 4 && k <= 7) || k == 11) return 4;
  if (k == 10 || k == 15) return 1;
  if (k == 20 || k == 21) return sub + 1;
  return -1;
}
inline int BEntry(int k, int sub) { return k >= 16 && k <= 19 ? sub + 1 : -1; }

inline uint16_t Le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
inline uint16_t Be16(const uint8_t* p) { return uint16_t((p[0] << 8) | p[1]); }
inline std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// A 256-colour picture as the paint holds it: the palette as 256 x {A, R, G, B} (the game's word order) and the index plane, rows top-down.
struct Indexed {
  uint32_t w = 0, h = 0;
  std::array<uint8_t, 1024> pal{};
  std::vector<uint8_t> idx;
};

// A catalogue picture (carKK.pac entry): an 8-bit colour-mapped TGA with a 256-entry palette, as the game's loader and paint read it: the
// palette pointer is the 18-byte header's end and the picture follows the palette (sub_822DB408; nothing converted: +108 is 0); the paint copies
// 1024 palette bytes from that pointer whatever the palette's depth (sub_822B6030 +0xD8), reverses each 4 bytes B,G,R,A -> A,R,G,B
// (sub_822A9E20 r5 = 1) and flips the rows (sub_822A9EB8), whatever the header's origin bit says. A 24-bit palette (11 of car08's 48 banner
// patterns' second entry) is therefore read as the game reads it: 1024 bytes from the palette, past its 768 into the picture.
inline bool FromCatalogueTga(const Bytes& b, Indexed& out, std::string& why) {
  out = Indexed();
  if (b.size() < 18) return why = "a picture shorter than a TGA header (" + std::to_string(b.size()) + " bytes)", false;
  const uint8_t* h = b.data();
  if (h[0] != 0 || h[1] != 1 || h[2] != 1 || Le16(h + 3) != 0 || Le16(h + 5) != 256 || (h[7] != 32 && h[7] != 24) || h[16] != 8)
    return why = "not a 256-colour TGA with a 24- or 32-bit palette", false;
  const uint32_t w = Le16(h + 12), hh = Le16(h + 14);
  const size_t image_at = 18 + size_t(256) * (h[7] / 8);
  if (w == 0 || hh == 0 || b.size() < std::max<size_t>(image_at + size_t(w) * hh, 18 + 1024))
    return why = "a TGA shorter than its " + std::to_string(w) + "x" + std::to_string(hh) + " picture", false;
  for (int i = 0; i < 256; ++i) {
    const uint8_t* p = h + 18 + 4 * i;   // B, G, R, A
    uint8_t* e = &out.pal[size_t(4 * i)];
    if (g_paint_plant == 2) std::memcpy(e, p, 4);
    else e[0] = p[3], e[1] = p[2], e[2] = p[1], e[3] = p[0];
  }
  out.w = w, out.h = hh;
  out.idx.resize(size_t(w) * hh);
  const uint8_t* img = h + image_at;
  for (uint32_t y = 0; y < hh; ++y) std::memcpy(&out.idx[size_t(y) * w], img + size_t(g_paint_plant == 1 ? y : hh - 1 - y) * w, w);
  return true;
}

// The colours a palette is recoloured with: the /CART/TEXP record (bytes +2..+5 = the four ranges' last index, +7 = the gradient flag) and four
// slot colours {R, G, B}. `first` = the category entry's colour 0 (the gradient's floor colour, sub_822B5370 +0xF0).
struct Tint {
  const uint8_t* desc = nullptr;
  uint8_t slot[4][3] = {};
  uint8_t first[3] = {};
};

// sub_8332D328 (r9 = 0, r10 = 255): palette entries start..end (inclusive) times the colour {A = 255, R, G, B} / 255; alpha unchanged.
inline void MultiplyRange(uint8_t* pal, int start, int end, const uint8_t c[4]) {
  for (int j = start; j <= end && j < 256; ++j) {
    uint8_t* e = pal + 4 * j;
    e[1] = uint8_t(unsigned(e[1]) * c[1] / 255u);
    e[2] = uint8_t(unsigned(e[2]) * c[2] / 255u);
    e[3] = uint8_t(unsigned(e[3]) * c[3] / 255u);
    e[0] = uint8_t(unsigned(e[0]) * c[0] * 255u / 65025u);
  }
}
// sub_822B48C0 (r9 = 0): the same multiply; an entry whose alpha (times the colour's) is below 255 becomes opaque and its colour moves from
// 0.85 x the floor colour (alpha 0) to the multiplied colour (alpha 255): ((m - floor) * a) / 255 + floor, signed (divw).
inline void GradientRange(uint8_t* pal, int start, int end, const uint8_t c[4], const uint8_t first[3]) {
  const int fl[3] = {int(float(first[0]) * kGradientFloor), int(float(first[1]) * kGradientFloor), int(float(first[2]) * kGradientFloor)};
  for (int j = start; j <= end && j < 256; ++j) {
    uint8_t* e = pal + 4 * j;
    for (int ch = 1; ch <= 3; ++ch) e[ch] = uint8_t(unsigned(e[ch]) * c[ch] / 255u);
    const unsigned a = unsigned(e[0]) * c[0] / 255u;
    e[0] = uint8_t(a);
    if (a != 255) {
      e[0] = 255;
      for (int ch = 1; ch <= 3; ++ch) e[ch] = uint8_t((int(e[ch]) - fl[ch - 1]) * int(a) / 255 + fl[ch - 1]);
    }
  }
}
// sub_822B4308: no record: every entry takes the colour times its own brightness ((max + min) / 2 of R, G, B) / 255.
inline void TintByBrightness(uint8_t* pal, const uint8_t rgb[3]) {
  for (int j = 0; j < 256; ++j) {
    uint8_t* e = pal + 4 * j;
    int mx = 0, mn = 255;
    for (int ch = 1; ch <= 3; ++ch) mx = std::max<int>(mx, e[ch]), mn = std::min<int>(mn, e[ch]);
    const float b = float((mx + mn) >> 1) * (1.0f / 255.0f);
    for (int ch = 1; ch <= 3; ++ch) e[ch] = uint8_t(int(float(rgb[ch - 1]) * b));
  }
}
// The four ranges (sub_822B5370 +0x50..+0x170; the logo tint sub_822B6378 +0x334..+0x3D8): range i = indices from the last range's end + 1 to the
// record's byte 2 + i; a 0 byte ends the walk; after an end of 255 the next range starts at 0. `gradient` = the category paint (the logo tint
// takes the plain multiply only).
inline void RecolourRanges(uint8_t* pal, const Tint& t, bool gradient) {
  if (!t.desc) return;
  int start = 0;
  for (int i = 0; i < 4; ++i) {
    const int end = t.desc[2 + i];
    if (end == 0) break;
    const uint8_t c[4] = {255, t.slot[i][0], t.slot[i][1], t.slot[i][2]};
    if (gradient && t.desc[7] != 0) GradientRange(pal, start, end, c, t.first);
    else MultiplyRange(pal, start, end, c);
    start = end < 255 ? end + 1 : 0;
  }
}
// sub_822B5370: a category's palette (a record: the ranges; none: the brightness tint with the category's colour).
inline void RecolourCategory(uint8_t* pal, const Tint& t) {
  if (t.desc) RecolourRanges(pal, t, true);
  else TintByBrightness(pal, t.slot[0]);
}
// sub_822B4848: the 8888 picture (A, R, G, B per texel) of an indexed one.
inline Bytes Expand(const Indexed& p) {
  Bytes o(p.idx.size() * 4);
  for (size_t i = 0; i < p.idx.size(); ++i) std::memcpy(&o[4 * i], &p.pal[4 * size_t(p.idx[i])], 4);
  return o;
}

// One logo record of the work blob (32 bytes at +616; BE; sub_822AE3D8 copies it into the paint's 1092-byte record).
struct Record {
  int index = 0, category = 255, layer = 255;
  uint16_t design = 0xFFFF;
  uint8_t kind = 255;
  int16_t x = 0, y = 0;
  uint16_t angle = 0, sx = 100, sy = 100;
  uint8_t rgb[4][3] = {};
};
inline Record ReadRecord(const uint8_t* r, int index) {
  Record o;
  o.index = index, o.category = r[0], o.layer = r[1], o.design = Be16(r + 2), o.kind = r[30];
  for (int i = 0; i < 4; ++i) std::memcpy(o.rgb[i], r + 4 + 4 * i, 3);
  o.x = int16_t(Be16(r + 20)), o.y = int16_t(Be16(r + 22)), o.angle = Be16(r + 24), o.sx = Be16(r + 26), o.sy = Be16(r + 28);
  return o;
}

// fctiwz: truncation toward zero, saturating (NaN -> the smallest int: always outside a picture).
inline int Trunc(float f) {
  if (!(f > -2147483520.f)) return INT32_MIN;
  if (f >= 2147483520.f) return INT32_MAX;
  return int(f);
}
// sub_822B6378 (r6 = 0): the design drawn into a W x H picture (A, R, G, B; texels it does not reach stay 0). Centre = position + half the
// picture; each texel maps back through the turn (angle degrees, + 90 on category 2) and the scales (percent) to a design texel, nearest.
inline Bytes Raster(const Record& rec, const Indexed& pic, uint32_t W, uint32_t H) {
  Bytes out(size_t(W) * H * 4, 0);
  if (pic.w == 0 || pic.h == 0 || pic.idx.size() < size_t(pic.w) * pic.h) return out;
  const float ang = float(int(rec.angle) + (rec.category == 2 ? 90 : 0)) * 0.017453292f;
  const float s = std::sin(ang), c = std::cos(ang);
  const float inv_x = 1.0f / (float(rec.sx) * 0.01f), inv_y = 1.0f / (float(rec.sy) * 0.01f);   // a scale of 0: inf, every texel falls off the design
  const float cx = float(int(rec.x) + int(W >> 1)), cy = float(int(rec.y) + int(H >> 1));
  const int hw = int(pic.w >> 1), hh = int(pic.h >> 1);
  for (uint32_t y = 0; y < H; ++y) {
    const float dy = float(y) - cy, f0 = dy * s, f13 = dy * c;
    for (uint32_t x = 0; x < W; ++x) {
      const float dx = float(x) - cx;
      const int u = Trunc((dx * c + f0) * inv_x), v = Trunc(-(dx * s - f13) * inv_y);
      if (u == INT32_MIN || v == INT32_MIN || u == INT32_MAX || v == INT32_MAX) continue;
      const int ix = u + hw, iy = v + hh;
      if (ix < 0 || iy < 0 || ix >= int(pic.w) || iy >= int(pic.h)) continue;
      std::memcpy(&out[(size_t(y) * W + x) * 4], &pic.pal[4 * size_t(pic.idx[size_t(iy) * pic.w + size_t(ix)])], 4);
    }
  }
  return out;
}
// sub_822B4E40: the raster laid into the target texel by texel: alpha 255 copies; a partial alpha blends the colour by alpha / 255 and keeps the
// larger alpha; on a logo-layer category a target texel still at alpha 0 then takes the source.
inline void LayIn(Bytes& dst, const Bytes& src, size_t texels, bool logo_layer) {
  texels = std::min({texels, dst.size() / 4, src.size() / 4});
  for (size_t i = 0; i < texels; ++i) {
    uint8_t* d = &dst[4 * i];
    const uint8_t* s = &src[4 * i];
    const unsigned a = s[0];
    if (a == 255) std::memcpy(d, s, 4);
    if (a < 255 && a != 0) {
      for (int ch = 1; ch <= 3; ++ch) d[ch] = uint8_t(unsigned(d[ch]) * (255u - a) / 255u + unsigned(s[ch]) * a / 255u);
      if (d[0] < a) d[0] = uint8_t(a);
    }
    if (logo_layer && d[0] == 0 && a != 0) std::memcpy(d, s, 4);
  }
}
// sub_822B5808 + sub_822D9ED8: a W x H texture's levels as RGBA8 from the 8888 buffer: level 0 = its first W x H texels (zero past its end),
// each smaller level (halved, at least 1) the per-byte average of a 2 x 2 block of the one before. `opaque`: a DXT1 target (no alpha survives).
inline Bytes Chain(const Bytes& buf, uint32_t W, uint32_t H, uint32_t levels, bool opaque) {
  Bytes lvl(size_t(W) * H * 4, 0);
  std::memcpy(lvl.data(), buf.data(), std::min(lvl.size(), buf.size()));
  Bytes out;
  uint32_t w = W, h = H;
  for (uint32_t l = 0; l < levels; ++l) {
    if (l > 0) {
      const uint32_t nw = std::max(1u, w >> 1), nh = std::max(1u, h >> 1);
      Bytes next(size_t(nw) * nh * 4);
      for (uint32_t y = 0; y < nh; ++y)
        for (uint32_t x = 0; x < nw; ++x) {
          const uint32_t x0 = std::min(2 * x, w - 1), x1 = std::min(2 * x + 1, w - 1), y0 = std::min(2 * y, h - 1), y1 = std::min(2 * y + 1, h - 1);
          for (int b = 0; b < 4; ++b) {
            const unsigned sum = lvl[(size_t(y0) * w + x0) * 4 + b] + lvl[(size_t(y0) * w + x1) * 4 + b] + lvl[(size_t(y1) * w + x0) * 4 + b] + lvl[(size_t(y1) * w + x1) * 4 + b];
            next[(size_t(y) * nw + x) * 4 + b] = uint8_t(sum >> 2);
          }
        }
      lvl.swap(next), w = nw, h = nh;
    }
    const size_t at = out.size();
    out.resize(at + lvl.size());
    for (size_t i = 0; i < lvl.size() / 4; ++i) {   // A, R, G, B -> R, G, B, A
      uint8_t* o = &out[at + 4 * i];
      const uint8_t* s = &lvl[4 * i];
      o[0] = s[1], o[1] = s[2], o[2] = s[3], o[3] = opaque ? 255 : s[0];
    }
  }
  return out;
}

// Where the pictures come from (the viewer: the player's pac\car files; a unit: planted bytes).
struct Sources {
  std::function<const Bytes*(int kind)> texp;   // /CART/TEXP key 1000 + kind (null = none)
  std::function<bool(int kind, int number, int entry, Bytes& out, std::string& why)> picture;   // carKK.pac PACH `number`, the `entry`-th entry (in order), decoded
  const Bytes* prts0 = nullptr;                 // /CART/PRTS entry 0 (one 48-byte row per CAEN part; null = no skip, as the game with no row)
};
// The 28-byte record of `number` in a TEXP key (null past its count: the game reads past the table there; ours paints without a record).
inline const uint8_t* TexpRecord(const Bytes* t, int number) {
  if (!t || t->size() < 4 || number < 0) return nullptr;
  const size_t count = Le16(t->data());
  if (size_t(number) >= count || 4 + kTexpRecord * (size_t(number) + 1) > t->size()) return nullptr;
  return t->data() + 4 + kTexpRecord * size_t(number);
}

struct Report {
  int categories = 0, textures = 0, logos = 0;   // categories painted, textures written, logos laid in
  std::vector<std::string> holes;                // what the save / files could not give, named
  std::string Summary() const {
    return "[paint: " + std::to_string(categories) + " categories, " + std::to_string(textures) + " textures, " + std::to_string(logos) + " logos" +
           (holes.empty() ? std::string("]") : ", " + std::to_string(holes.size()) + " holes]");
  }
};

inline Texture* FirstNamed(std::vector<Texture>& tex, const char* name) {
  if (!name) return nullptr;
  for (Texture& t : tex)
    if (!t.live && t.faces == 1 && t.width && t.height && Lower(t.name) == name) return &t;
  return nullptr;
}
// Every texture of the name takes the picture (the game's draws all bind the one stage-list texture of the name: the first match).
inline int WriteByName(Model& m, const char* name, const Bytes& buf, std::vector<char>& painted) {
  int n = 0;
  if (!name || buf.empty()) return 0;
  for (size_t i = 0; i < m.textures.size(); ++i) {
    Texture& t = m.textures[i];
    if (t.live || t.faces != 1 || !t.width || !t.height || Lower(t.name) != name) continue;
    const uint32_t levels = std::max(1u, t.game_levels ? std::min(t.game_levels, std::max(1u, t.mips)) : t.mips);
    t.data = Chain(buf, t.width, t.height, levels, t.format == TexFormat::kBC1);
    t.format = TexFormat::kR8G8B8A8, t.mips = levels, t.game_levels = 0;   // (the chain already holds the level count the game builds)
    painted[i] = 1;
    ++n;
  }
  return n;
}

// The picture of a logo record: kind 26 = the arena's own store (sub_822AFAF8: design < 10, size byte 8 / 9 = 256x256 else 128x128, palette
// already A,R,G,B, rows top-down); kinds 17..25 = the stock catalogue carKK.pac PACH design / 30, entry design mod 30 (sub_822B0AF8 /
// sub_822AFBC0: a TGA like the patterns).
inline bool LogoPicture(const Record& rec, const Bytes& w, const Sources& src, Indexed& out, std::string& why) {
  out = Indexed();
  if (rec.kind == kPlayerLogoKind) {
    const unsigned d = rec.design;
    if (d >= 10) return why = "player logo design " + std::to_string(d) + " (the store holds 0..9)", false;
    const uint8_t sz = w[kLogoSizeAt + 8 * d];
    const bool big = sz == 8 || sz == 9;
    const uint32_t side = big ? 256 : 128;
    const size_t pal = kLogoPaletteAt + 1024 * size_t(d), plane = kLogoPlaneAt + (big ? size_t(d) << 16 : size_t(d) << 14);
    if (pal + 1024 > w.size() || plane + size_t(side) * side > w.size()) return why = "player logo design " + std::to_string(d) + " runs past the work blob", false;
    std::memcpy(out.pal.data(), w.data() + pal, 1024);
    out.w = out.h = side;
    out.idx.assign(w.begin() + std::ptrdiff_t(plane), w.begin() + std::ptrdiff_t(plane + size_t(side) * side));
    return true;
  }
  if (rec.kind < 17 || rec.kind > 25) return why = "logo kind " + std::to_string(rec.kind) + " is not a logo catalogue (17..26)", false;
  Bytes b;
  if (!src.picture || !src.picture(rec.kind, rec.design / 30, rec.design % 30, b, why)) return false;
  return FromCatalogueTga(b, out, why);
}

// One category (sub_822A5380 -> sub_822B8018 / sub_822B7218).
inline void PaintCategory(int k, const Bytes& w, const std::vector<Record>& recs, const Sources& src, Model& m, std::vector<char>& painted, Report& r) {
  const int kind = KindOf(k), sub = SubIndexOf(k), entry = EntryOf(k);
  const uint8_t* ce = w.data() + kColoursAt + kColourStride * size_t(entry);
  const int number = SingleColour(k) ? 0 : Be16(ce + 16);
  const std::string tag = "category " + std::to_string(k) + " (" + kNameA[k] + ")";
  if (TableIndex(kind, number, sub) != k) {
    r.holes.push_back(tag + ": pattern " + std::to_string(number) + " loads into category " + std::to_string(TableIndex(kind, number, sub)) + "'s slot: the game paints nothing here");
    return;
  }
  const int count = PictureCount(kind);
  auto picture = [&](int e, Indexed& out, std::string& why) {
    Bytes b;
    if (e < 0 || e >= count) return why = "entry " + std::to_string(e) + " is past the loader's " + std::to_string(count), false;
    if (!src.picture || !src.picture(kind, number, e, b, why)) return false;
    return FromCatalogueTga(b, out, why);
  };
  Tint t;
  t.desc = src.texp ? TexpRecord(src.texp(kind), number) : nullptr;
  if (SingleColour(k)) {
    const uint8_t* s = w.data() + kSinglesAt + 4 * size_t(entry);
    for (auto& sl : t.slot) std::memcpy(sl, s, 3);
    std::memcpy(t.first, s, 3);
  } else {
    for (int i = 0; i < 4; ++i) std::memcpy(t.slot[i], ce + 4 * i, 3);
    std::memcpy(t.first, ce, 3);
  }
  if (!t.desc) r.holes.push_back(tag + ": no /CART/TEXP record for kind " + std::to_string(kind) + " pattern " + std::to_string(number) + " (the game reads past its table): tinted by brightness");
  std::string why;
  Indexed a;
  if (!picture(sub, a, why)) {
    r.holes.push_back(tag + ": its pattern picture (car" + (kind < 10 ? "0" : "") + std::to_string(kind) + ".pac PACH " + std::to_string(number) + " entry " + std::to_string(sub) + "): " + why);
    return;
  }
  RecolourCategory(a.pal.data(), t);
  Bytes abuf = Expand(a);
  // B: a logo layer starts transparent at its texture's size, with the B pattern (16..19) copied in (sub_822B56F0, sub_822B8018 +0x1CC).
  const bool layer = LogoLayer(k) && g_paint_plant != 3;
  Texture* bt = layer ? FirstNamed(m.textures, NameB(k)) : nullptr;
  Bytes bbuf;
  if (bt) {
    bbuf.assign(size_t(bt->width) * bt->height * 4, 0);
    Indexed b;
    const int be = BEntry(k, sub);
    if (be >= 0) {
      if (picture(be, b, why)) {
        RecolourCategory(b.pal.data(), t);
        const Bytes x = Expand(b);
        std::memcpy(bbuf.data(), x.data(), std::min(x.size(), bbuf.size()));
      } else {
        r.holes.push_back(tag + ": its B pattern (entry " + std::to_string(be) + "): " + why);
      }
    }
  }
  // Logos, in record order (at most 15 per category), into B (a logo layer) or A.
  Texture* tt = layer ? bt : FirstNamed(m.textures, kNameA[k]);
  Bytes& target = layer ? bbuf : abuf;
  int slots = 0;
  for (const Record& rec : recs) {
    if (rec.category != k) continue;
    if (slots++ >= kSlotsPerCategory) break;
    if (rec.design == 0xFFFF) continue;
    if (!tt) {
      r.holes.push_back(tag + ": logo record " + std::to_string(rec.index) + ": the model has no texture " + (layer ? NameB(k) : kNameA[k]) + " to carry it");
      continue;
    }
    Indexed lp;
    if (!LogoPicture(rec, w, src, lp, why)) {
      r.holes.push_back(tag + ": logo record " + std::to_string(rec.index) + " (kind " + std::to_string(rec.kind) + " design " + std::to_string(rec.design) + "): " + why);
      continue;
    }
    Tint lt;
    lt.desc = rec.kind < kPlayerLogoKind && src.texp ? TexpRecord(src.texp(rec.kind), rec.design) : nullptr;
    for (int i = 0; i < 4; ++i) std::memcpy(lt.slot[i], rec.rgb[i], 3);
    RecolourRanges(lp.pal.data(), lt, false);
    const size_t texels = size_t(tt->width) * tt->height;
    if (target.size() < texels * 4) target.resize(texels * 4, 0);   // (the game indexes the buffer by the texture's size)
    LayIn(target, Raster(rec, lp, tt->width, tt->height), texels, LogoLayer(k));
    ++r.logos;
  }
  int n = WriteByName(m, kNameA[k], abuf, painted);
  if (layer && bt) n += WriteByName(m, NameB(k), bbuf, painted);
  const int te = ThirdEntry(k, sub);
  if (te >= 0) {
    Indexed third;
    if (picture(te, third, why)) {
      if (k == 15) RecolourCategory(third.pal.data(), t);   // sub_822B7218 +0x1C0: only category 15's third picture is recoloured
      n += WriteByName(m, NameThird(k), Expand(third), painted);
    } else {
      r.holes.push_back(tag + ": its third picture (entry " + std::to_string(te) + "): " + why);
    }
  }
  r.textures += n;
  ++r.categories;
}

// The whole paint of one created arena: `w` = its 0x9904C-byte work blob, `caen` = the CAEN part the match loader opens (the card's).
inline Report Apply(const Bytes& w, uint32_t caen, const Sources& src, Model& m) {
  Report r;
  if (w.size() != kWorkSize) return r.holes.push_back("the work blob is " + std::to_string(w.size()) + " bytes, not " + std::to_string(kWorkSize) + ": nothing painted"), r;
  const uint8_t* row = src.prts0 && (size_t(caen) + 1) * kPrtsRow <= src.prts0->size() ? src.prts0->data() + size_t(caen) * kPrtsRow : nullptr;
  if (g_paint_plant == 4) row = nullptr;
  std::vector<Record> recs;
  for (size_t i = 0; i < kRecords; ++i) {
    const uint8_t* p = w.data() + kRecordsAt + kRecordSize * i;
    if (p[0] != 255) recs.push_back(ReadRecord(p, int(i)));
  }
  std::vector<char> painted(m.textures.size(), 0);
  for (int k = 0; k < kCategories; ++k) {
    if (k == 3) continue;                                       // sub_822A5380 state 0: the rope colours only
    if (row && k >= 16 && k <= 19 && row[k - 16] == 0) continue;   // sub_822A3738 +0x1AC..+0x1F8: the part has no such object
    if (row && k == 22 && row[45] == 0) continue;               // sub_822A3738 +0x204..+0x220
    PaintCategory(k, w, recs, src, m, painted, r);
  }
  // A material whose diffuse was painted takes its alpha share from the painted picture (jboy.h's rule; scene_live\car_paint.h Apply on the live road).
  std::vector<float> share(painted.size(), -1.f);
  for (Material& mt : m.materials) {
    if (mt.diffuse < 0 || size_t(mt.diffuse) >= painted.size() || !painted[size_t(mt.diffuse)]) continue;
    float& sh = share[size_t(mt.diffuse)];
    if (sh < 0.f) sh = AlphaClearShare(m.textures[size_t(mt.diffuse)]);
    mt.diffuse_alpha_clear = sh;
  }
  return r;
}

// Opens a game pac by its path under the game folder ("pac\car\car.pac"); false + why when it cannot.
using Opener = std::function<bool(const std::string& rel, pac::Pac& out, std::string& why)>;

// The paint of the created arena whose work blob is `car_file` (NNCustomArena.car\SaveData.Dat), into `m`. Read-only: the save is only read.
// car.pac gives /CART/TEXP (PACH 0, its nested entry 0) and /CART/PRTS entry 0 (PACH 2); carKK.pac are opened as the categories ask (the
// pattern kinds come in rising order: one pattern pac is held at a time; the logo pacs stay open for the call).
inline Report ApplyFromSave(const std::filesystem::path& car_file, uint32_t caen, const Opener& open, Model& m) {
  Report r;
  std::vector<uint8_t> raw, w;
  std::string why;
  if (car_file.empty()) return r.holes.push_back("no NNCustomArena.car beside the card: nothing painted (the part files' pictures stay)"), r;
  if (!created_detail::ReadAll(car_file, raw, 256u << 20)) return r.holes.push_back("the .car cannot be read: nothing painted"), r;
  if (!created_detail::Inflate(raw, w, why)) return r.holes.push_back("the .car: " + why + ": nothing painted"), r;
  raw = {};
  std::map<int, Bytes> texp;
  Bytes prts0;
  {
    pac::Pac car;
    std::string err;
    if (!open || !open("pac\\car\\car.pac", car, err)) {
      r.holes.push_back("car.pac not opened (" + err + "): no TEXP records, no part rows");
    } else {
      Bytes nbuf;
      pac::Pach np;
      if (!car.pachs.empty() && pac::GetNested(car.bytes, car.pachs[0], 0, nbuf, np)) {
        for (const pac::Ent& e : np.ents)
          if (e.id >= kTexpKeyBase && e.id < kTexpKeyBase + 68) texp[int(e.id - kTexpKeyBase)] = pac::Decode(nbuf.data() + e.off, e.size);
      } else {
        r.holes.push_back("car.pac PACH 0 holds no /CART/TEXP table: palettes tinted by brightness");
      }
      if (car.pachs.size() > 2) prts0 = pac::Get(car.bytes, car.pachs[2], 0);
    }
  }
  struct Held {
    int kind = -1;
    bool ok = false;
    pac::Pac pac;
    std::string why;
  };
  Held pattern;
  std::map<int, Held> logos;
  Sources s;
  s.prts0 = prts0.empty() ? nullptr : &prts0;
  s.texp = [&](int k) -> const Bytes* {
    const auto it = texp.find(k);
    return it == texp.end() || it->second.empty() ? nullptr : &it->second;
  };
  s.picture = [&](int kind, int number, int entry, Bytes& out, std::string& e) -> bool {
    Held& h = kind <= 16 ? pattern : logos[kind];
    if (h.kind != kind) {
      h = Held();
      h.kind = kind;
      char rel[32];
      std::snprintf(rel, sizeof rel, "pac\\car\\car%02d.pac", kind);
      h.ok = open && open(rel, h.pac, h.why);
    }
    if (!h.ok) return e = "car" + std::string(kind < 10 ? "0" : "") + std::to_string(kind) + ".pac not opened (" + h.why + ")", false;
    if (number < 0 || size_t(number) >= h.pac.pachs.size()) return e = "car" + std::string(kind < 10 ? "0" : "") + std::to_string(kind) + ".pac has no PACH " + std::to_string(number), false;
    const pac::Pach& p = h.pac.pachs[size_t(number)];
    if (entry < 0 || size_t(entry) >= p.ents.size()) return e = "PACH " + std::to_string(number) + " has no entry " + std::to_string(entry), false;
    out = pac::Decode(h.pac.bytes.data() + p.ents[size_t(entry)].off, p.ents[size_t(entry)].size);
    if (out.empty()) return e = "PACH " + std::to_string(number) + " entry " + std::to_string(entry) + " does not decode", false;
    return true;
  };
  Report a = Apply(w, caen, s, m);
  a.holes.insert(a.holes.begin(), r.holes.begin(), r.holes.end());
  return a;
}

}  // namespace paint
}  // namespace car
}  // namespace assets
