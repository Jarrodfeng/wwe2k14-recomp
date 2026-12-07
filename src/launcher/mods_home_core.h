// S112 MODSHOME (docs\research\s112\MODSHOME.md; Jarrod 2026-12-03: "a dedicated enter point via these square images for GAMEPLAY,
// SUPERSTARS, MUSIC, LOGOS, TRONS. Then the arena viewer should be its own wide button below the squares ... two columns for a vertical
// phone, three for widescreen ... naturally be able to reposition smoothly and not be hard coded"): the MODS page's home, the pure part.
// No ImGui, no platform: the category list, the tile grid (columns from the width, the tile size from the width and, when the page must
// not scroll, the height), the cover crop of the background picture, the text size and the soft drop shadow's layers. Both launchers
// draw from it (src\launcher\mods_home.h); tools\tests\mods_home_test.cpp checks it.
//
// Adding a category = one row in LAUNCHER_MODS_CATEGORIES and its page in each launcher (ModsPage<Id>, which the compiler asks for);
// nothing here is per position.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace launcher::mods_home {

// The categories, in reading order (Jarrod's order): X(Id, name). The one list: the enum (k<Id>), the tiles (kCategories) and each
// launcher's page dispatch (LAUNCHER_MODS_PAGE_CASE) are all made from it. `name` is drawn in the game's menu face (font000), upper case
// like the game's menus.
#define LAUNCHER_MODS_CATEGORIES(X) \
  X(Gameplay, "GAMEPLAY")           \
  X(Superstars, "SUPERSTARS")       \
  X(Music, "MUSIC")                 \
  X(Logos, "LOGOS")                 \
  X(Trons, "TRONS")

#define LAUNCHER_MODS_CAT_ENUM(id, name) k##id,
enum Cat { LAUNCHER_MODS_CATEGORIES(LAUNCHER_MODS_CAT_ENUM) };
#undef LAUNCHER_MODS_CAT_ENUM

struct Category {
  Cat id;
  const char* name;
};

#define LAUNCHER_MODS_CAT_ROW(id, name) {k##id, name},
inline constexpr Category kCategories[] = {LAUNCHER_MODS_CATEGORIES(LAUNCHER_MODS_CAT_ROW)};
#undef LAUNCHER_MODS_CAT_ROW
inline constexpr int kCategoryCount = int(sizeof(kCategories) / sizeof(kCategories[0]));

// A launcher's category dispatch, one case per row, each calling the launcher's own `ModsPage<Id>()` (a member of its App):
//   switch (mods_cat_) { LAUNCHER_MODS_CATEGORIES(LAUNCHER_MODS_PAGE_CASE) default: <the home>; break; }
// A row with no page in a launcher does not compile there (tools\tests\mods_home_pages_twin.cpp proves it).
#define LAUNCHER_MODS_PAGE_CASE(id, name) \
  case ::launcher::mods_home::k##id:      \
    ModsPage##id();                       \
    break;

inline const char* Name(int cat) {
  for (const Category& c : kCategories)
    if (int(c.id) == cat) return c.name;
  return "MODS";
}

// The tile background, Jarrod's own art (assets\launcher\mods_tile_bg.jpg): built into the PC launcher as RCDATA resource 104 (like the
// logo, 101), next to the phone launcher (its APK's assets; the PC test build's folder) under this name.
inline constexpr const char* kTileImageFile = "mods_tile_bg.jpg";
inline constexpr int kTileImageResource = 104;
inline constexpr int kTileImageMaxH = 600;  // decoded once, scaled down to at most this height (a tile is a crop of it)

// The PC launcher's MODS tabs (Settings::mods_tab: 0 TRONS, 1 TITLES, 2 LOGOS, 3 MUSIC, 4 SUPERSTARS; its automation's `tab` /
// `mods_tab` steps name them) and the category page that holds each; -1 = none (the home). TITLES (the title-reveal videos) shares the
// TRONS page with TRONS: both are the mods folder's videos under one USE MY VIDEOS switch. Each PC page sets its own tab when it opens.
inline int TabCategory(int tab) {
  switch (tab) {
    case 0:
    case 1: return kTrons;
    case 2: return kLogos;
    case 3: return kMusic;
    case 4: return kSuperstars;
    default: return -1;
  }
}

// ---------------------------------------------------------------- the grid
struct Params {
  float width = 0;   // the room across, pixels
  float height = 0;  // the room down for the tiles and the wide button, pixels; 0 = no limit (the page scrolls)
  float unit = 1;    // pixels per density-independent unit (the launcher's DPI / ui scale)
  int count = kCategoryCount;
  int min_cols = 2, max_cols = 3;  // 2 on an upright phone or a narrow window, 3 when wide
  float min_tile = 190;            // units: a third column comes when each of the three tiles can stay this wide
  float gap = 12;                  // units, between tiles and above the wide button
  float min_fit = 120;             // units: a height-limited tile never goes below this (the page scrolls instead)
  float wide_h = 84;               // units: the wide button's height
  int wides = 1;                   // S115 TELAUNCH: wide buttons stacked under the tiles, one gap apart (PC: ARENA VIEWER, TRON EDITOR)
};

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;  // from the grid's top left
};

struct Grid {
  int cols = 0, rows = 0, count = 0;
  float side = 0, gap = 0;
  float x0 = 0;      // the grid's left edge (centred in the width)
  float width = 0;   // cols * side + (cols - 1) * gap
  float height = 0;  // tiles + gap + the wide buttons
  Rect wide;         // the (first) wide button under the tiles, as wide as the grid
  int wides = 1;     // how many wide buttons (Params::wides, at least 1)

  // Wide button i (0 = `wide`): each directly under the one before, one gap apart, the same size.
  Rect Wide(int i) const {
    Rect r = wide;
    r.y += float(i) * (wide.h + gap);
    return r;
  }

  // Tile i: row-major; a last row with fewer tiles is centred under the full rows.
  Rect Tile(int i) const {
    Rect r;
    if (cols <= 0 || i < 0 || i >= count) return r;
    const int row = i / cols, col = i % cols;
    const int in_row = std::min(cols, count - row * cols);
    const float shift = float(cols - in_row) * (side + gap) * 0.5f;
    r.x = x0 + shift + float(col) * (side + gap);
    r.y = float(row) * (side + gap);
    r.w = r.h = side;
    return r;
  }
};

// Columns for a width: as many as fit at min_tile each (with the gaps), within [min_cols, max_cols].
inline int Columns(float width, float unit, int min_cols = 2, int max_cols = 3, float min_tile = 190, float gap = 12) {
  const float u = unit > 0 ? unit : 1.f;
  const int fit = int(std::floor((width / u + gap) / (min_tile + gap)));
  return std::clamp(fit, min_cols, std::max(min_cols, max_cols));
}

inline Grid Layout(const Params& p) {
  Grid g;
  const float u = p.unit > 0 ? p.unit : 1.f;
  g.count = std::max(p.count, 0);
  g.cols = Columns(p.width, u, p.min_cols, p.max_cols, p.min_tile, p.gap);
  g.rows = g.count > 0 ? (g.count + g.cols - 1) / g.cols : 0;
  g.gap = p.gap * u;
  const float wide_h = p.wide_h * u;
  g.wides = std::max(p.wides, 1);
  const float wides_h = float(g.wides) * wide_h + float(g.wides - 1) * g.gap;  // (one wide button: wide_h, as before)
  float side = std::max(0.f, (p.width - float(g.cols - 1) * g.gap) / float(g.cols));
  if (p.height > 0 && g.rows > 0) {  // the whole home in the room down (the PC window), never below min_fit
    const float fit = (p.height - wides_h - float(g.rows) * g.gap) / float(g.rows);
    side = std::min(side, std::max(fit, p.min_fit * u));
  }
  g.side = std::floor(side);
  g.width = float(g.cols) * g.side + float(g.cols - 1) * g.gap;
  g.x0 = std::floor(std::max(0.f, (p.width - g.width) * 0.5f));
  const float tiles_h = g.rows > 0 ? float(g.rows) * g.side + float(g.rows - 1) * g.gap : 0.f;
  g.wide.x = g.x0, g.wide.w = g.width, g.wide.h = wide_h;
  g.wide.y = tiles_h + (g.rows > 0 ? g.gap : 0.f);
  g.height = g.wide.y + wides_h;
  return g;
}

// ---------------------------------------------------------------- the picture and the text
struct Uv {
  float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
};
// The centre of an iw x ih picture cropped to the box's shape (cover: the box is filled, nothing stretched).
inline Uv Cover(int iw, int ih, float w, float h) {
  Uv uv;
  if (iw <= 0 || ih <= 0 || w <= 0 || h <= 0) return uv;
  const float ia = float(iw) / float(ih), ba = w / h;
  if (ia > ba) {
    const float k = ba / ia;
    uv.u0 = (1 - k) * 0.5f, uv.u1 = 1 - uv.u0;
  } else {
    const float k = ia / ba;
    uv.v0 = (1 - k) * 0.5f, uv.v1 = 1 - uv.v0;
  }
  return uv;
}

// The text size (the menu face's line height, px) for a box: `w100` = the widest name's width at 100 px. The name fills at most `fill` of
// the box's width and its height is at most `cap` of the box's height.
inline float TextPx(float box_w, float box_h, float w100, float cap = 0.22f, float fill = 0.84f) {
  float px = box_h * cap;
  if (w100 > 0) px = std::min(px, box_w * fill * 100.f / w100);
  return std::max(0.f, std::floor(px));
}

// The soft drop shadow (Jarrod 2026-12-03: "a soft drop shadow? Shadow pointing down and to the right, only a little bit out from the
// text, not far enough that there would be a gap"): the text drawn in black at these offsets, each faint, under the white text. The first
// layers start inside the glyph's edge (no gap between text and shadow); the blur ring sits around the furthest offset.
struct ShadowLayer {
  float dx = 0, dy = 0;
  int alpha = 0;  // 0..255
};
inline constexpr int kShadowLayers = 8;
inline int Shadow(float px, ShadowLayer out[kShadowLayers]) {
  const float o = std::max(1.f, px * 0.07f), r = o * 0.5f;
  int n = 0;
  for (int i = 1; i <= 4; ++i) {  // down-right, a step at a time, from a quarter of the offset to all of it
    const float t = float(i) / 4.f;
    out[n++] = {o * t, o * t, 46};
  }
  const float ring[4][2] = {{r, 0}, {0, r}, {-r, 0}, {0, -r}};  // the blur around the full offset (never up or left of the glyph)
  for (const auto& q : ring) out[n++] = {o + q[0], o + q[1], 26};
  return n;
}

}  // namespace launcher::mods_home
