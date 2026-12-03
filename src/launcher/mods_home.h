// S112 MODSHOME (docs\research\s112\MODSHOME.md): the MODS home's drawing, shared by the PC launcher (app\mods_home.inc) and the phone
// launcher (launcher_mobile\mods_home_group.inc). The layout maths is mods_home_core.h; this draws one tile (the background picture
// cropped to the tile, or a red glow drawn in code when the picture is missing; the name in the game's menu face, white, with a soft drop
// shadow; the hover / held / focus / disabled states) and decodes the picture.
//
// The text goes through the caller's own menu-face functions (each launcher reads font000 from the player's game files at run time,
// game_font.h; nothing of the game ships): `size(px, text)` -> ImVec2 and `text(draw_list, pos, px, colour, text)` (MenuTextSize /
// MenuTextRaw).
//
// stb_image.h must be included before this header (both launchers include it once with STB_IMAGE_IMPLEMENTATION, with JPEG on).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "imgui.h"
#include "imgui_internal.h"  // ImDrawListSharedData (the white pixel under the glow's triangles)
#include "launcher_theme.h"
#include "mods_home_core.h"

namespace launcher::mods_home {

// Jarrod's JPEG (or any PNG) -> straight RGBA, at most kTileImageMaxH tall. False when it cannot be read (the tiles draw the red glow).
inline bool DecodeTileImage(const unsigned char* bytes, size_t n, std::vector<uint8_t>& rgba, int& w, int& h) {
  rgba.clear(), w = h = 0;
  if (!bytes || n == 0 || n > (64u << 20)) return false;
  int iw = 0, ih = 0, comp = 0;
  stbi_uc* px = stbi_load_from_memory(bytes, int(n), &iw, &ih, &comp, 4);
  if (!px) return false;
  if (iw <= 0 || ih <= 0) {
    stbi_image_free(px);
    return false;
  }
  if (ih > kTileImageMaxH) {
    const int dh = kTileImageMaxH, dw = std::max(1, int(std::lround(double(iw) * dh / ih)));
    rgba = theme::Resample(px, iw, ih, dw, dh);
    w = dw, h = dh;
  } else {
    rgba.assign(px, px + size_t(iw) * size_t(ih) * 4);
    w = iw, h = ih;
  }
  stbi_image_free(px);
  return !rgba.empty();
}

struct TileImage {
  ImTextureRef tex;
  int w = 0, h = 0;  // 0 = no picture (the red glow)
};

struct TileLook {
  bool hover = false, held = false, focused = false, enabled = true;
};

// The missing-picture fallback: dark red with a brighter centre (the picture's look), one fan of triangles.
inline void RedGlow(ImDrawList* dl, ImVec2 a, ImVec2 b) {
  const ImU32 corner = IM_COL32(34, 2, 4, 255), side = IM_COL32(70, 3, 7, 255), mid = IM_COL32(150, 6, 12, 255);
  const ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
  const ImVec2 ring[8] = {{a.x, a.y}, {c.x, a.y}, {b.x, a.y}, {b.x, c.y}, {b.x, b.y}, {c.x, b.y}, {a.x, b.y}, {a.x, c.y}};
  const ImVec2 uv = dl->_Data->TexUvWhitePixel;
  const auto i0 = ImDrawIdx(dl->_VtxCurrentIdx);
  dl->PrimReserve(8 * 3, 9);
  dl->PrimWriteVtx(c, uv, mid);
  for (int i = 0; i < 8; ++i) dl->PrimWriteVtx(ring[i], uv, i % 2 == 0 ? corner : side);
  for (int i = 0; i < 8; ++i) {
    dl->PrimWriteIdx(i0);
    dl->PrimWriteIdx(ImDrawIdx(i0 + 1 + i));
    dl->PrimWriteIdx(ImDrawIdx(i0 + 1 + (i + 1) % 8));
  }
}

// The widest category name at 100 px in the caller's menu face, and the text size every tile uses (the home reads as one set).
template <class SizeFn>
inline float CategoryTextPx(float side, SizeFn&& size) {
  float w100 = 0;
  for (const Category& c : kCategories) w100 = std::max(w100, size(100.f, c.name).x);
  return TextPx(side, side, w100);
}
// The wide button's text size: its own name, up to 42 % of its height.
template <class SizeFn>
inline float WideTextPx(float w, float h, const char* name, SizeFn&& size) {
  return TextPx(w, h, size(100.f, name).x, 0.42f, 0.8f);
}

// One tile in [a, b]: the picture (cover crop) or the glow, the state, the name centred with its soft shadow.
template <class SizeFn, class TextFn>
inline void DrawTile(ImDrawList* dl, ImVec2 a, ImVec2 b, const TileImage& img, const char* name, float px, const TileLook& look,
                     float unit, SizeFn&& size, TextFn&& text) {
  const float w = b.x - a.x, h = b.y - a.y;
  if (w <= 0 || h <= 0) return;
  if (img.w > 0 && img.h > 0) {
    const Uv uv = Cover(img.w, img.h, w, h);
    dl->AddImage(img.tex, a, b, ImVec2(uv.u0, uv.v0), ImVec2(uv.u1, uv.v1));
  } else {
    RedGlow(dl, a, b);
  }
  if (!look.enabled) dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 150));
  else if (look.held) dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 70));
  else if (look.hover) dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 22));
  const ImU32 rim = look.focused || look.hover ? IM_COL32(255, 255, 255, 200) : IM_COL32(0, 0, 0, 150);
  dl->AddRect(a, b, rim, 0, 0, look.focused ? 2.5f * unit : 1.f * unit);
  if (!name || !*name || px <= 0) return;
  ImVec2 ts = size(px, name);
  if (ts.x > w * 0.92f) px *= w * 0.92f / ts.x, ts = size(px, name);  // (a long name in a narrow box)
  const ImVec2 at(std::floor(a.x + (w - ts.x) * 0.5f), std::floor(a.y + (h - ts.y) * 0.5f));
  ShadowLayer layers[kShadowLayers];
  const int n = Shadow(px, layers);
  for (int i = 0; i < n; ++i)
    text(dl, ImVec2(at.x + layers[i].dx, at.y + layers[i].dy), px,
         IM_COL32(0, 0, 0, look.enabled ? layers[i].alpha : layers[i].alpha / 2), name);
  text(dl, at, px, look.enabled ? IM_COL32_WHITE : IM_COL32(170, 170, 176, 255), name);
}

}  // namespace launcher::mods_home
