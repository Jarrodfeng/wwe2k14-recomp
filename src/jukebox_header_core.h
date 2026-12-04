// wwe2k14 - S112 JUKEHEAD: the header of OPTIONS > MUSIC JUKEBOX with its two tabs, the decisions with no game in them (host-tested:
// tools\music\jukebox_header_test.cpp). The hooks that draw it are src\jukebox_header.h; the finding is docs\research\s112\JUKEHEAD.md.
//
// Jarrod (2026-12-04): "the page header controls with ... arrows, and slanted page indicator in the middle (not the screen middle, the
// center between "music jukebox" and "custom music")"; the tab controls are the ARROWS (LB / RB stay the page's tick-all / untick-all).
// So the header line reads, left to right, in the page's own header font:
//     MUSIC JUKEBOX   <   //   >   CUSTOM MUSIC   [tick]
// The first title is the page's own header element where the game puts it; everything after it is placed from that title's right
// edge, so the two slanted marks sit exactly half way between the two titles. The tick (the rows' own red check mark) shows when at
// least one custom track is ticked, so "custom music is on" is visible from the first tab.
//
// Units: the game's 1280 x 720 menu screen (every box the mouse layer tests is in it). A text's width is the font's own pen rule
// (docs\formats\ui_font.md "Pen advance": each glyph advances by its sheet width less 2 px, times the text scale) at the element's
// text scale halved (the UI text draw halves the element's scale before it sets it on the text object, sub_82B546E0 +0x230).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "assets/xctd_ranged.h"     // ReadArtPach: only the XCTD blocks the pac's first kArtPrefix bytes need are read and decoded

namespace wwe2k14::jukebox_header {

inline constexpr float kUiW = 1280.0f, kUiH = 720.0f;

struct Rect {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
  float cx() const { return (x0 + x1) * 0.5f; }
  float cy() const { return (y0 + y1) * 0.5f; }
  bool Contains(float x, float y) const { return set && x >= x0 && x < x1 && y >= y0 && y < y1; }
};

inline Rect Centred(float cx, float cy, float w, float h) { return Rect{cx - w * 0.5f, cy - h * 0.5f, cx + w * 0.5f, cy + h * 0.5f, true}; }

// Every number of the look in one place. [file] = read from the MATCH RULES tab set of MnUIHD.pac p2/0 node 3 (the game's own tab
// header) or from the page's own layout p4/0; [design] = ours.
struct HeaderLayout {
  float gap = 16.0f;            // [design] a title's edge to the nearer arrow's glyph box
  float arrow_to_mark = 30.0f;  // [file] the tab glyph's centre to the nearer mark's centre (LB x 520 / first mark x 550; last mark 582 / RB 612)
  float mark_pitch = 16.0f;     // [file] mark centre to mark centre (tab_tex01_1..3 at x 550 / 566 / 582)
  float mark_w = 16.0f;         // [file] tab_tex01_k's box (p2/0 node 3 elements 10..12: 16 x 16, pivot 0.5): the real mark is drawn
                                //        at it and the arrows' hit boxes keep clear of it (S112 JUKEMARKS)
  float mark_h = 16.0f;         // [file] tab_tex01_k's box height
  float rect_w = 10.0f;         // [file] the stand-in mark (no picture pack): the solid run per row in tab_tex01 (10 px wide, 16 rows)
  float mark_shear = -0.34f;    // [file] the stand-in's slant: the run slides 5.5 px right over the 16 rows going up: x' = x + shear * y
  float title_dim = 0.5f;       // [design] the title of the tab that is not shown
  float tick_gap = 10.0f;       // [design] the second title's right edge to the tick's box
  float tick_size = 24.0f;      // [design] the rows' check mark (check_tex_1, 32 x 32 in a 34-high row) at the title's height
  float min_hit = 40.0f;        // [design] an arrow's hit box is at least this wide and tall (a finger)
  float arrow_size = 16.0f;     // [file] MATCH RULES' value arrow: its ATB layer's 8 x 8 quad at its elements' scale 2.0 (p2/0 corsor01L_c_1)
  float arrow_shadow = 2.0f;    // [file] its shadow layer's offset (1, 1) at that scale
  int pen_tail = 2;             // [file] ui_font.md: font000 advances by its sheet width less 2 px
};

// What the hooks read from the game each frame, in screen units.
struct Measure {
  float title_left = 390.0f;  // the header text box's left edge (the element's world centre less half its box)
  float title_top = 72.0f;    // the header text line's top (TextTop: the element's draw y is its box's CENTRE, not the line's top)
  float scale = 0.7f;         // sheet px -> screen units: the element's text scale x 0.5
  float cell = 40.0f;         // the font's glyph cell height in sheet px
  float w_title1 = 0, w_title2 = 0, w_prev = 0, w_next = 0;  // drawn widths (TextWidth)
};

struct Placed {
  float title2_left = 0;     // where the second title's box starts (same y as the first)
  float prev_left = 0, next_left = 0;  // the two arrow glyphs' left edges
  float centre_y = 0;        // the line's middle (marks, tick, hit boxes)
  float mark_cx[2] = {0, 0};
  float tick_cx = 0;
  float marks_mid = 0;       // the middle of the two marks
  Rect prev_hit, next_hit;   // the arrows' hit boxes
  Rect prev_box, next_box;   // the arrows' glyph boxes
};

// A string's width in screen units: the sum of each glyph's advance (sheet width less the pen tail) times the scale, plus the last
// glyph's tail. `width_of(code)` = the glyph's sheet width, < 0 when the font has no such glyph (it then counts as a space, ' ').
inline float TextWidth(const std::string& s, const std::function<int(uint32_t)>& width_of, float scale, int pen_tail = 2) {
  float px = 0;
  const int space = std::max(0, width_of(uint32_t(' ')));
  bool any = false;
  for (unsigned char c : s) {
    int w = width_of(uint32_t(c));
    if (w < 0) w = space;
    px += float(std::max(0, w - pen_tail));
    any = true;
  }
  if (any) px += float(pen_tail);
  return px * scale;
}

// Where a text element's line starts (screen y), the game's own rule (sub_82B546E0, the UI text's draw): the draw matrix's translation
// is the text BOX's centre (a glyph vertex = the pen less half the box, +784..+7A0 / +A34..+A50), and the box's y alignment (element
// +572, passed on the stack) puts the pen in it (+3B4..+434): 1 = the line centred in the box, 2 = the line ending at the box's bottom,
// any other value = the box's top. line_h = the font's line height at the element's text size; one line.
inline float TextTop(float box_cy, float box_h, float line_h, int valign) {
  const float top = box_cy - 0.5f * box_h;
  if (valign == 1) return top + 0.5f * (box_h - line_h);
  if (valign == 2) return top + box_h - line_h;
  return top;
}

// The header line from the first title's right edge: arrow, two marks, arrow, second title, tick. The marks' middle is the middle of
// the two titles' facing edges whenever the two arrow glyphs are as wide as each other (they are: '<' and '>' share one width in font000).
inline Placed Place(const Measure& m, const HeaderLayout& L) {
  Placed p;
  const float r1 = m.title_left + m.w_title1;
  p.centre_y = m.title_top + 0.5f * m.cell * m.scale;
  p.prev_left = r1 + L.gap;
  const float prev_cx = p.prev_left + 0.5f * m.w_prev;
  p.marks_mid = prev_cx + 0.5f * L.mark_pitch + L.arrow_to_mark;
  p.mark_cx[0] = p.marks_mid - 0.5f * L.mark_pitch;
  p.mark_cx[1] = p.marks_mid + 0.5f * L.mark_pitch;
  const float next_cx = p.marks_mid + 0.5f * L.mark_pitch + L.arrow_to_mark;
  p.next_left = next_cx - 0.5f * m.w_next;
  p.title2_left = p.next_left + m.w_next + L.gap;
  p.tick_cx = p.title2_left + m.w_title2 + L.tick_gap + 0.5f * L.tick_size;
  const float gh = m.cell * m.scale;  // a glyph's drawn height
  p.prev_box = Rect{p.prev_left, m.title_top, p.prev_left + m.w_prev, m.title_top + gh, true};
  p.next_box = Rect{p.next_left, m.title_top, p.next_left + m.w_next, m.title_top + gh, true};
  // A hit box: the glyph box grown to min_hit, but never past the marks (a click between the arrows is not an arrow).
  auto hit = [&](const Rect& g, bool left_side) {
    Rect h = Centred(g.cx(), p.centre_y, std::max(L.min_hit, g.x1 - g.x0), std::max(L.min_hit, g.y1 - g.y0));
    const float inner = left_side ? p.mark_cx[0] - 0.5f * L.mark_w - 2.0f : p.mark_cx[1] + 0.5f * L.mark_w + 2.0f;
    if (left_side) h.x1 = std::min(h.x1, inner);
    else h.x0 = std::max(h.x0, inner);
    return h;
  };
  p.prev_hit = hit(p.prev_box, true);
  p.next_hit = hit(p.next_box, false);
  return p;
}

// The level (0..1) a part is drawn at: the shown tab's title and mark white, the other dimmed. tab: 0 MUSIC JUKEBOX, 1 CUSTOM MUSIC.
inline float TitleLevel(int tab, int which, const HeaderLayout& L) { return tab == which ? 1.0f : L.title_dim; }
// The marks' colours, MATCH RULES' own rule (sub_82B3B148, its header's tab_tex01_1..3): the shown page's mark is set to (234, 10, 6)
// (the four words at 0x820656E0, through sub_82B07848), every other mark back to its layout colour (sub_82B07908: tab_tex01_k's 0.235
// grey = 60 of 255). The same rule colours the stand-in marks.
struct Rgb {
  uint32_t r = 0, g = 0, b = 0;
};
inline constexpr Rgb kMarkLit{234, 10, 6}, kMarkDim{60, 60, 60};
inline Rgb MarkColour(int tab, int which) { return tab == which ? kMarkLit : kMarkDim; }

// The real mark's picture (src\jukebox_header_art.h): MnUIHD.pac's PACH 2 (/MENU/UI01, MATCH RULES' project), its picture pack keys 1
// (textures) and 2 (sprites), tab_tex01 = picture 12 of that pack (p2/0 node 3 elements 10..12: element +540 = 12 with +620 = -1, so
// the picture element's init sub_82B4C0A0 takes +540 as the index).
inline constexpr int kArtPach = 2;
inline constexpr uint32_t kArtKeyTextures = 1, kArtKeySprites = 2, kPicTabTex = 12;

// MATCH RULES' value arrows (S112 JUKEARROWS, docs\research\s112\JUKEARROWS.md): corsor01L_c_1 / corsor01R_c_1 are animations 0 / 1
// of the same pack's key 2 (corsor01l_c / corsor01r_c, ATB0, 10 frames at 30 per second), and both draw one texture, corsor01b =
// picture 25 of key 1 (a white 16 x 16 arrow, its shape in the alpha). Each is two layers: a shadow (black, moved 1, 1) under a face
// whose colour keys are white at frame 0, red (255, 0, 0) at 3 and 7, white at 10; the left one is the right one turned 180 degrees.
// MATCH RULES rests both on the last frame (white face: its row setter sub_82B3B500 mode 2 -> slot 8) and plays the pressed one once
// from frame 0 on LEFT / RIGHT (mode 0 / 1 -> slot 4): the red flash. Each layer is drawn as an 8 x 8 quad (the ATB layer record's
// two size words, set on the draw object by sub_82BB8AC0 through slot +44), so the elements' scale 2.0 makes it 16 px: one texel each.
inline constexpr uint32_t kPicArrow = 25;
inline constexpr float kArrowFrames = 10.0f;  // ATB0 +0x2C, the player's end (sub_82BB94E0 -> anim +152)
inline constexpr float kArrowStep = 0.5f;     // anim frames per drawn frame: 30 (sub_82BB89D0) over the game's 60 ([0x8392DC58])
inline constexpr Rgb kArrowShadow{0, 0, 0};

// The face's colour at anim time t (frames, held at 0 and 10 outside): linear between the keys, each byte cut toward zero as the
// game's key evaluator does for a colour track (sub_82BB96B8, type 2: prev + (next - prev) x u through fctidz).
inline Rgb ArrowFace(float t) {
  struct Key {
    float f, r, g, b;
  };
  static constexpr Key k[4] = {{0, 255, 255, 255}, {3, 255, 0, 0}, {7, 255, 0, 0}, {10, 255, 255, 255}};
  t = std::clamp(t, 0.0f, kArrowFrames);
  for (int i = 0; i < 3; ++i)
    if (t <= k[i + 1].f) {
      const float u = (t - k[i].f) / (k[i + 1].f - k[i].f);
      auto mix = [&](float a, float b) { return uint32_t(a + (b - a) * u); };
      return Rgb{mix(k[i].r, k[i + 1].r), mix(k[i].g, k[i + 1].g), mix(k[i].b, k[i + 1].b)};
    }
  return Rgb{255, 255, 255};
}

// An arrow's anim time `frames` drawn frames after its press; < 0 = not pressed: it rests on the last frame.
inline float ArrowTime(int64_t frames) { return frames < 0 ? kArrowFrames : std::min(kArrowFrames, float(frames) * kArrowStep); }

inline uint32_t Le32At(const std::vector<uint8_t>& b, size_t o) {
  uint32_t v = 0;
  if (o + 4 <= b.size()) std::memcpy(&v, b.data() + o, 4);
  return v;
}

// The top-level PACH number `ordinal` of an unpacked EPAC / EPK8 pac (`b`, or a prefix of it): PACHs one after another from 0x4000,
// each padded to 2 KB (the walk of src\assets\pac.h OpenBytes). [at, at + size) = its header to its last entry's end. False when the
// walk does not reach it inside `b` or a PACH on the way does not fit.
inline bool FindPach(const std::vector<uint8_t>& b, int ordinal, size_t& at, size_t& size) {
  if (ordinal < 0 || b.size() < 0x4000 + 8 || (std::memcmp(b.data(), "EPAC", 4) != 0 && std::memcmp(b.data(), "EPK8", 4) != 0)) return false;
  size_t pos = 0x4000;
  int k = 0;
  while (pos + 8 <= b.size()) {
    if (std::memcmp(b.data() + pos, "PACH", 4) != 0) {
      pos += 0x800;
      continue;
    }
    const uint32_t count = Le32At(b, pos + 4);
    if (count == 0 || count > 4096 || pos + 8 + 12 * size_t(count) > b.size()) return false;
    const size_t first = pos + 8 + 12 * size_t(count);
    size_t end = first;
    for (uint32_t i = 0; i < count; ++i) {
      const size_t off = Le32At(b, pos + 8 + 12 * size_t(i) + 4), sz = Le32At(b, pos + 8 + 12 * size_t(i) + 8);
      if (off > b.size() - first || sz > b.size() - first - off) return false;
      end = std::max(end, first + off + sz);
    }
    if (k == ordinal) {
      at = pos, size = end - pos;
      return true;
    }
    pos = (end + 0x7FF) & ~size_t(0x7FF);
    ++k;
  }
  return false;
}

// Does the PACH at `at` hold an entry with key `id`?
inline bool PachHasKey(const std::vector<uint8_t>& b, size_t at, uint32_t id) {
  if (at + 8 > b.size() || std::memcmp(b.data() + at, "PACH", 4) != 0) return false;
  const uint32_t count = Le32At(b, at + 4);
  for (uint32_t i = 0; i < count && at + 8 + 12 * size_t(i) + 12 <= b.size(); ++i)
    if (Le32At(b, at + 8 + 12 * size_t(i)) == id) return true;
  return false;
}

// MnUIHD.pac's PACH kArtPach as stored, read through `rd` (ranged reads of the compressed file, `file_size` bytes): an XCTD pac is
// indexed with small reads and only the blocks covering its first kArtPrefix unpacked bytes are read and decoded; a stored pac is
// read up to kArtPrefix. Never the whole 12 MB file (S112 JUKEMARKS review: the first header draw read all of it on the game thread).
inline constexpr uint64_t kArtPrefix = 1u << 20;  // PACH 2 ends at unpacked 0x3A005 in the player's file
inline bool ReadArtPach(const xctd_ranged::ReadFn& rd, uint64_t file_size, std::vector<uint8_t>& out, std::string& why) {
  uint8_t head[4] = {};
  if (file_size < 16 || !rd(0, head, 4)) return why = "MnUIHD.pac could not be read", false;
  std::vector<uint8_t> prefix;
  if (xctd_ranged::Be32(head) == 0x0FF512EDu) {
    xctd_ranged::Index ix;
    if (!xctd_ranged::BuildIndex(rd, file_size, ix, why)) return false;
    if (!xctd_ranged::DecodeRange(rd, ix, 0, std::min<uint64_t>(ix.out_total, kArtPrefix), prefix, why)) return false;
  } else {
    prefix.resize(size_t(std::min<uint64_t>(file_size, kArtPrefix)));
    if (!rd(0, prefix.data(), prefix.size())) return why = "MnUIHD.pac could not be read", false;
  }
  size_t at = 0, size = 0;
  if (!FindPach(prefix, kArtPach, at, size)) return why = "PACH 2 (/MENU/UI01) not found in MnUIHD.pac", false;
  if (!PachHasKey(prefix, at, kArtKeyTextures) || !PachHasKey(prefix, at, kArtKeySprites))
    return why = "MnUIHD.pac PACH 2 has no picture pack (keys 1 / 2)", false;
  out.assign(prefix.begin() + std::ptrdiff_t(at), prefix.begin() + std::ptrdiff_t(at + size));
  return true;
}

inline uint32_t Level255(float level) { return uint32_t(std::lround(std::clamp(level, 0.0f, 1.0f) * 255.0f)); }

// The tick shows while at least one custom track is ticked.
inline bool ShowTick(size_t custom_on) { return custom_on > 0; }

// Where a game-screen point lands in a window of ww x wh pixels: the menus are the centred 16:9 picture (letterboxed / pillarboxed)
// unless `plain` (the picture stretched over the window). The same fit as src\mouse_script_core.h UiToPixel / PixelToUi.
inline void UiToWindow(float ux, float uy, float ww, float wh, bool plain, float& x, float& y) {
  if (plain) {
    x = ux * ww / kUiW, y = uy * wh / kUiH;
    return;
  }
  const float k = std::min(ww / kUiW, wh / kUiH), ox = (ww - kUiW * k) / 2, oy = (wh - kUiH * k) / 2;
  x = ux * k + ox, y = uy * k + oy;
}

}  // namespace wwe2k14::jukebox_header
