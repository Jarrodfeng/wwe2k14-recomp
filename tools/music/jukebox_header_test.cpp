// S112 JUKEHEAD unit: src\jukebox_header_core.h (the jukebox header's placement: titles, arrows, slanted marks, tick, the arrows' hit
// boxes) at the game's 1280 x 720 menu screen, and the same boxes through the window fit at 16:9, 21:9, 32:9, 4:3 and a phone's 20:9
// (against src\mouse_script_core.h, the mouse layer's own fit). No game, no SDK.
//   pwsh -NoProfile -File tools\music\build_jukebox_header_unit.ps1
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "src/jukebox_header_core.h"
#include "src/mouse_script_core.h"

namespace jh = wwe2k14::jukebox_header;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const std::string& what) {
  if (ok) {
    ++g_pass;
  } else {
    ++g_fail;
    std::printf("FAIL: %s\n", what.c_str());
  }
}
static bool Near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }

// Writes a PACH at `at` ('PACH', LE count, count x {LE id, LE offset, LE size}, the data after the table) and returns its end.
static size_t AddPach(std::vector<uint8_t>& b, size_t at, const std::vector<std::pair<uint32_t, uint32_t>>& ents) {
  const size_t first = at + 8 + 12 * ents.size();
  size_t total = 0;
  for (const auto& e : ents) total += e.second;
  if (b.size() < first + total) b.resize(first + total, 0);
  auto le = [&](size_t o, uint32_t v) { std::memcpy(b.data() + o, &v, 4); };
  std::memcpy(b.data() + at, "PACH", 4);
  le(at + 4, uint32_t(ents.size()));
  size_t off = 0;
  for (size_t i = 0; i < ents.size(); ++i) {
    le(at + 8 + 12 * i, ents[i].first), le(at + 12 + 12 * i, uint32_t(off)), le(at + 16 + 12 * i, ents[i].second);
    std::memset(b.data() + first + off, int(0x40 + ents[i].first), ents[i].second);
    off += ents[i].second;
  }
  return first + total;
}

// A synthetic font: capitals 24 px, '<' / '>' 19 px, space 13 px, 'I' 12 px; '#' missing.
static int Width(uint32_t c) {
  if (c == ' ') return 13;
  if (c == '<' || c == '>') return 19;
  if (c == 'I') return 12;
  if (c >= 'A' && c <= 'Z') return 24;
  return -1;
}

int main() {
  // ---- widths: the pen rule (sheet width less 2 px each, the last glyph's tail added back), times the scale
  Check(Near(jh::TextWidth("", Width, 0.7f), 0.0f), "empty string is 0 wide");
  Check(Near(jh::TextWidth("A", Width, 1.0f), 24.0f), "one glyph = its sheet width");
  Check(Near(jh::TextWidth("AB", Width, 1.0f), 22.0f + 24.0f), "two glyphs = (24 - 2) + 24");
  Check(Near(jh::TextWidth("A I", Width, 0.5f), (22.0f + 11.0f + 12.0f) * 0.5f), "space and a narrow glyph, scaled");
  Check(Near(jh::TextWidth("A#", Width, 1.0f), jh::TextWidth("A ", Width, 1.0f)), "a missing glyph counts as a space");
  Check(Near(jh::TextWidth("<", Width, 0.7f), jh::TextWidth(">", Width, 0.7f)), "the two arrows are as wide as each other");

  // ---- the text's top (review): the draw matrix's translation is the text BOX's centre (sub_82B546E0: a glyph vertex = the pen less
  // half the box, +784..+7A0 / +A34..+A50), and the box's y alignment (element +572) places the line in it (+3B4..+434: 0 the box's
  // top, 1 the line centred, 2 its bottom). Box centre 84, box 24 high, a 28 px line.
  Check(Near(jh::TextTop(84.0f, 24.0f, 28.0f, 0), 72.0f), "y alignment 0: the line starts at the box's top");
  Check(Near(jh::TextTop(84.0f, 24.0f, 28.0f, 1) + 14.0f, 84.0f), "y alignment 1: the line's middle is the box's centre");
  Check(Near(jh::TextTop(84.0f, 24.0f, 28.0f, 2) + 28.0f, 96.0f), "y alignment 2: the line ends at the box's bottom");
  Check(Near(jh::TextTop(84.0f, 24.0f, 28.0f, 7), 72.0f), "another y alignment value: the box's top (the game's fall-through)");

  // ---- the line: the page's header (x 390, y 72, text scale 1.4 -> 0.7 on the text object) and the two titles
  const jh::HeaderLayout L;
  jh::Measure m;
  m.title_left = 390.0f, m.title_top = 72.0f, m.scale = 0.7f, m.cell = 40.0f;
  m.w_title1 = jh::TextWidth("MUSIC JUKEBOX", Width, m.scale);
  m.w_title2 = jh::TextWidth("CUSTOM MUSIC", Width, m.scale);
  m.w_prev = jh::TextWidth("<", Width, m.scale);
  m.w_next = jh::TextWidth(">", Width, m.scale);
  const jh::Placed p = jh::Place(m, L);
  const float r1 = m.title_left + m.w_title1;
  Check(Near(p.marks_mid, 0.5f * (r1 + p.title2_left)), "the marks' middle is the middle between the two titles (not the screen's)");
  Check(Near(p.mark_cx[1] - p.mark_cx[0], L.mark_pitch), "the marks are one MATCH RULES pitch apart");
  Check(Near(p.mark_cx[0] - p.prev_box.cx(), L.arrow_to_mark), "the left arrow is the MATCH RULES glyph distance from the first mark");
  Check(Near(p.next_box.cx() - p.mark_cx[1], L.arrow_to_mark), "the right arrow is the same distance from the second mark");
  Check(Near(p.prev_left - r1, L.gap) && Near(p.title2_left - (p.next_left + m.w_next), L.gap), "a gap of the same size beside each title");
  Check(p.title2_left > p.next_box.x1 && p.prev_box.x0 > r1, "the arrows sit between the titles");
  Check(Near(p.centre_y, m.title_top + 0.5f * m.cell * m.scale), "the line's middle is the glyph cell's middle");
  Check(p.tick_cx > p.title2_left + m.w_title2, "the tick follows the second title");
  Check(p.tick_cx + 0.5f * L.tick_size < jh::kUiW, "the tick stays on the screen");
  // hit boxes: at least a finger, around the glyph, never reaching the marks, not overlapping
  for (const jh::Rect* r : {&p.prev_hit, &p.next_hit}) {
    Check(r->set, "a hit box is set");
    Check(r->y1 - r->y0 >= L.min_hit - 0.01f, "a hit box is at least min_hit tall");
  }
  Check(p.prev_hit.x1 - p.prev_hit.x0 >= 0.5f * L.min_hit, "the left hit box keeps at least half a finger's width");
  Check(p.prev_hit.Contains(p.prev_box.cx(), p.centre_y) && p.next_hit.Contains(p.next_box.cx(), p.centre_y), "each arrow's middle is in its box");
  Check(p.prev_hit.x1 <= p.mark_cx[0] - 0.5f * L.mark_w && p.next_hit.x0 >= p.mark_cx[1] + 0.5f * L.mark_w, "no hit box reaches a mark");
  Check(!p.prev_hit.Contains(p.marks_mid, p.centre_y) && !p.next_hit.Contains(p.marks_mid, p.centre_y), "a click between the marks is no arrow");
  Check(p.prev_hit.x1 <= p.next_hit.x0, "the two hit boxes do not overlap");

  // ---- levels: the shown tab white, the other dimmed (titles 0.5, marks the MATCH RULES grey 60 / 255)
  Check(jh::TitleLevel(0, 0, L) == 1.0f && jh::TitleLevel(0, 1, L) == L.title_dim, "tab 0: MUSIC JUKEBOX lit, CUSTOM MUSIC dim");
  Check(jh::TitleLevel(1, 1, L) == 1.0f && jh::TitleLevel(1, 0, L) == L.title_dim, "tab 1: CUSTOM MUSIC lit, MUSIC JUKEBOX dim");
  {
    const jh::Rgb lit = jh::MarkColour(1, 1), dim = jh::MarkColour(0, 1);
    Check(lit.r == 234 && lit.g == 10 && lit.b == 6, "the shown tab's mark is MATCH RULES' red (234, 10, 6)");
    Check(dim.r == 60 && dim.g == 60 && dim.b == 60, "the other mark is tab_tex01's layout grey (0.235 = 60)");
    Check(jh::MarkColour(0, 0).r == 234 && jh::MarkColour(1, 0).r == 60, "tab 0 lights mark 0 only");
  }
  // the real mark is tab_tex01's 16 x 16 box; the hit boxes stay clear of all of it (checked above with L.mark_w)
  Check(L.mark_w == 16.0f && L.mark_h == 16.0f && L.rect_w < L.mark_w, "the mark's box is the picture's 16 x 16; the stand-in is narrower");
  Check(p.prev_hit.x1 <= p.mark_cx[0] - 8.0f && p.next_hit.x0 >= p.mark_cx[1] + 8.0f, "no hit box reaches the 16-px picture");

  // ---- the PACH walk (FindPach / PachHasKey): MnUIHD.pac's layout in small: an EPAC head, PACH 0 not ending on 2 KB, PACH 1, PACH 2
  // with keys 0 / 1 / 2. The walk must round each PACH's end up to 2 KB (planted: PACH 0 ends at 0x44AC, the next starts at 0x4800).
  {
    std::vector<uint8_t> b(0x4000, 0);
    std::memcpy(b.data(), "EPAC", 4);
    const size_t p0 = 0x4000, e0 = AddPach(b, p0, {{0, 1176}});
    const size_t p1 = (e0 + 0x7FF) & ~size_t(0x7FF), e1 = AddPach(b, p1, {{0, 219}});
    const size_t p2 = (e1 + 0x7FF) & ~size_t(0x7FF), e2 = AddPach(b, p2, {{0, 100}, {1, 300}, {2, 50}});
    size_t at = 0, size = 0;
    Check(e0 % 0x800 != 0 && p1 == 0x4800, "the planted PACH 0 does not end on 2 KB");
    Check(jh::FindPach(b, 2, at, size) && at == p2 && size == e2 - p2, "PACH 2 is found where it starts, its whole span");
    Check(jh::FindPach(b, 0, at, size) && at == p0 && size == e0 - p0, "PACH 0 too");
    Check(!jh::FindPach(b, 3, at, size), "no PACH 3 in the buffer");
    Check(jh::PachHasKey(b, p2, 1) && jh::PachHasKey(b, p2, 2) && !jh::PachHasKey(b, p2, 3) && !jh::PachHasKey(b, p1, 1), "the keys PACH 2 holds");
    std::vector<uint8_t> cut(b.begin(), b.begin() + std::ptrdiff_t(p2 + 20));
    Check(!jh::FindPach(cut, 2, at, size), "a prefix that cuts PACH 2 finds nothing (never reads past it)");
    std::vector<uint8_t> bad = b;
    bad[p1 + 4] = 0xFF, bad[p1 + 5] = 0xFF;  // PACH 1 claims 65535 entries
    Check(!jh::FindPach(bad, 2, at, size), "a PACH whose table runs past the buffer stops the walk");
    std::vector<uint8_t> raw = b;
    std::memcpy(raw.data(), "XXXX", 4);
    Check(!jh::FindPach(raw, 2, at, size), "a buffer without the EPAC head is refused");
  }

  // ---- the file read (ReadArtPach): ranged reads, never the whole pac. A stored 3 MB EPAC with PACH 2 near its start: the bytes asked
  // of the reader stay within the 1 MB prefix (planted: the landed code read the whole file before it looked for PACH 2).
  {
    std::vector<uint8_t> b(0x4000, 0);
    std::memcpy(b.data(), "EPAC", 4);
    const size_t p0 = 0x4000, e0 = AddPach(b, p0, {{0, 1176}});
    const size_t p1 = (e0 + 0x7FF) & ~size_t(0x7FF), e1 = AddPach(b, p1, {{0, 219}});
    const size_t p2 = (e1 + 0x7FF) & ~size_t(0x7FF), e2 = AddPach(b, p2, {{0, 100}, {1, 300}, {2, 50}});
    b.resize(3u << 20, 0x5A);
    uint64_t asked = 0, calls = 0;
    const wwe2k14::xctd_ranged::ReadFn rd = [&](uint64_t off, uint8_t* o, size_t n) {
      asked += n, ++calls;
      if (off + n > b.size()) return false;
      std::memcpy(o, b.data() + off, n);
      return true;
    };
    std::vector<uint8_t> out;
    std::string why;
    Check(jh::ReadArtPach(rd, b.size(), out, why) && out.size() == e2 - p2 && std::equal(out.begin(), out.end(), b.begin() + std::ptrdiff_t(p2)),
          "the stored pac's PACH 2 comes back byte for byte (" + why + ")");
    Check(asked <= jh::kArtPrefix + 4 && asked < b.size(), "only the 1 MB prefix is read, not the 3 MB file (" + std::to_string(asked) + " bytes)");
    const wwe2k14::xctd_ranged::ReadFn broken = [](uint64_t, uint8_t*, size_t) { return false; };
    Check(!jh::ReadArtPach(broken, b.size(), out, why) && !why.empty(), "a file that cannot be read is refused with a reason");
    std::vector<uint8_t> xx = b;
    std::memcpy(xx.data(), "\x0F\xF5\x12\xED", 4);  // an XCTD head with no block table: the index refuses it
    const wwe2k14::xctd_ranged::ReadFn rx = [&](uint64_t off, uint8_t* o, size_t n) {
      if (off + n > xx.size()) return false;
      std::memcpy(o, xx.data() + off, n);
      return true;
    };
    Check(!jh::ReadArtPach(rx, xx.size(), out, why), "an XCTD pac whose index does not build is refused (" + why + ")");
  }
  Check(!jh::ShowTick(0) && jh::ShowTick(1) && jh::ShowTick(40), "the tick shows with one custom track on or more");

  // ---- the same boxes on screens of every shape: the menus are the centred 16:9 picture; a point in a hit box lands in the window
  // inside the picture, and the mouse layer's own inverse (mouse_script::PixelToUi) brings it back into the same box.
  struct Win { float w, h; const char* name; } wins[] = {{1920, 1080, "16:9 1080p"}, {2560, 1440, "16:9 1440p"}, {2560, 1080, "21:9"},
                                                          {3440, 1440, "21:9 1440"}, {5120, 1440, "32:9"}, {1024, 768, "4:3"},
                                                          {2400, 1080, "phone 20:9"}, {1280, 720, "720p"}};
  for (const Win& w : wins) {
    for (const jh::Rect* r : {&p.prev_hit, &p.next_hit}) {
      float x = 0, y = 0;
      jh::UiToWindow(r->cx(), r->cy(), w.w, w.h, false, x, y);
      int32_t xi = 0, yi = 0;
      wwe2k14::mouse_script::UiToPixel(r->cx(), r->cy(), w.w, w.h, false, xi, yi);
      Check(std::fabs(x - float(xi)) <= 0.51f && std::fabs(y - float(yi)) <= 0.51f, std::string("our fit equals the mouse layer's at ") + w.name);
      float ux = 0, uy = 0;
      wwe2k14::mouse_script::PixelToUi(float(xi), float(yi), w.w, w.h, false, ux, uy);
      Check(r->Contains(ux, uy), std::string("an arrow's middle, clicked in the window, is that arrow at ") + w.name);
      // the 16:9 picture's rectangle in the window
      const float k = std::min(w.w / 1280.0f, w.h / 720.0f), ox = (w.w - 1280.0f * k) / 2, oy = (w.h - 720.0f * k) / 2;
      Check(x >= ox && x <= w.w - ox && y >= oy && y <= w.h - oy, std::string("the arrow is inside the picture at ") + w.name);
      Check((r->x1 - r->x0) * k >= 20.0f || w.h < 720.0f, std::string("an arrow's hit box is at least 20 window px wide at ") + w.name);
    }
    // plain (stretched) presentation: the same round trip
    float x = 0, y = 0, ux = 0, uy = 0;
    jh::UiToWindow(p.next_hit.cx(), p.next_hit.cy(), w.w, w.h, true, x, y);
    wwe2k14::mouse_script::PixelToUi(x, y, w.w, w.h, true, ux, uy);
    Check(p.next_hit.Contains(ux, uy), std::string("stretched picture round trip at ") + w.name);
  }

  // ---- a wider first title (another language's header) moves everything after it, keeping the middle rule
  jh::Measure m2 = m;
  m2.w_title1 += 100.0f;
  const jh::Placed q = jh::Place(m2, L);
  Check(Near(q.title2_left - p.title2_left, 100.0f) && Near(q.marks_mid, 0.5f * (m2.title_left + m2.w_title1 + q.title2_left)),
        "a wider first title shifts the controls and keeps them in the middle");

  // ---- MATCH RULES' arrow (S112 JUKEARROWS): the face's colour keys and the flash's clock
  {
    auto eq = [](jh::Rgb c, uint32_t r, uint32_t g, uint32_t b) { return c.r == r && c.g == g && c.b == b; };
    Check(eq(jh::ArrowFace(0), 255, 255, 255) && eq(jh::ArrowFace(10), 255, 255, 255), "the face is white at frames 0 and 10");
    Check(eq(jh::ArrowFace(3), 255, 0, 0) && eq(jh::ArrowFace(5), 255, 0, 0) && eq(jh::ArrowFace(7), 255, 0, 0), "the face is red from frame 3 to 7");
    // sub_82BB96B8's colour track (type 2): each byte prev + (next - prev) x u, cut toward zero (fctidz), not rounded
    Check(eq(jh::ArrowFace(1.5f), 255, 127, 127) && eq(jh::ArrowFace(8.5f), 255, 127, 127), "half way between white and red, cut like the game's");
    Check(eq(jh::ArrowFace(-4), 255, 255, 255) && eq(jh::ArrowFace(40), 255, 255, 255), "outside 0..10 the end keys hold");
    Check(jh::ArrowTime(-1) == jh::kArrowFrames, "an arrow not pressed rests on the last frame (MATCH RULES' slot 8)");
    Check(jh::ArrowTime(0) == 0.0f && jh::ArrowTime(6) == 3.0f && jh::ArrowTime(20) == 10.0f && jh::ArrowTime(500) == 10.0f,
          "a press plays the 10 frames at half a frame per drawn frame, then rests");
    Check(eq(jh::ArrowFace(jh::ArrowTime(10)), 255, 0, 0), "ten frames after a press the face is red");
    const jh::HeaderLayout la;
    Check(la.arrow_size == 16.0f && la.arrow_shadow == 2.0f, "the arrow is its layer's 8 x 8 quad at scale 2, its shadow 1 at scale 2");
    Check(jh::kPicArrow == 25 && jh::kPicArrow != jh::kPicTabTex, "corsor01b is picture 25 of MATCH RULES' pack");
  }
  std::printf("jukebox_header_test: %d passed, %d failed\n", g_pass, g_fail);
  std::printf("line: title 1 %.1f..%.1f, arrows %.1f / %.1f, marks %.1f / %.1f, title 2 from %.1f, tick %.1f, y %.1f\n", m.title_left, r1,
              p.prev_box.cx(), p.next_box.cx(), p.mark_cx[0], p.mark_cx[1], p.title2_left, p.tick_cx, p.centre_y);
  return g_fail ? 1 : 0;
}
