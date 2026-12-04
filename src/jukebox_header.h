// wwe2k14 - S112 JUKEHEAD: the header of OPTIONS > MUSIC JUKEBOX with its two tabs, drawn BY THE GAME (docs\research\s112\JUKEHEAD.md).
// Jarrod (2026-12-04): "the page header controls with ... arrows, and slanted page indicator in the middle (not the screen middle, the
// center between "music jukebox" and "custom music")"; "Second tab should just read "CUSTOM MUSIC" as it's header title"; "We should
// have a way to indicate that custom music is currently selected too". The placement rules are src\jukebox_header_core.h (host-tested).
//
// The jukebox page's layout (MnUIHD.pac p4/0, one node of 147 elements) has its header title (`header` + `header_Shadow`, "MUSIC
// JUKEBOX") but no tab art, and the art the game's own tab header uses (MATCH RULES: tab_tex01 marks, the corsor01 arrows) lives in the
// MATCH RULES / options layouts' own picture packs (p2/1, p2/2), which this page does not load. So everything is drawn with what THIS
// page has, as draw-time copies of its own elements, right after the game drew the page's node (the walker sub_82B3F260, inside the
// node's own draw states), through each element class's own draw:
//   - the second title "CUSTOM MUSIC" and the two arrows '<' '>': copies of `header` and `header_Shadow` (the page's header font,
//     size, white and its drop shadow), moved along the line; the first title is the game's `header` itself, dimmed on the CUSTOM
//     MUSIC tab through its colour (+468..+476, composed into the draw colour by its update, sub_82B532F8);
//   - the two slanted marks (S112 JUKEMARKS): the game's own MATCH RULES mark tab_tex01, from MATCH RULES' picture pack loaded beside
//     the page's own (src\jukebox_header_art.h), drawn by copies of the page's picture element; red for the shown tab and grey for
//     the other, MATCH RULES' own rule (sub_82B3B148). Copies of the flat rectangle `Beta_1`, sheared, stand in when that pack is
//     missing;
//   - the "custom music is on" sign: a copy of the rows' own red check mark `check_tex_1` after the second title while at least one
//     custom track is ticked (visible from both tabs).
// A copy is the element's 1280 / 1152 / 1168 bytes taken AFTER the game updated and drew the original this frame (its world matrix
// +720.., its draw matrix +848.., its composed colour +944..), with our position, string and colour written in, then drawn with the
// class's draw slot (text sub_82B553F8, rectangle sub_82B52628, picture sub_82B4C228). The update slot (14) is never run on a copy:
// it would step the original's tween a second time. Copies are kept in our own guest memory and never enter the layout.
// The arrows' hit boxes (screen 1280 x 720) are published for the mouse / touch family (src\mouse_rules\jukebox_sdk.h g_arrow_source:
// ArrowsForMouse below, set by the app's install). Nothing of ours takes mouse input: the art is the game's own 2D.
//
// Shown only while the jukebox page is open on its main list (not the USER PLAYLIST sub-list, where the tabs do not turn) with the
// mods on (jukebox_custom::Active). Off: the hook only calls the game's walker.
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <span>
#include <string>
#include <vector>

#include "frame_stats.h"            // g_guest_frame
#include "game_files.h"             // the player's fontHD.pac (the font's glyph widths)
#include "guest_read.h"
#include "jukebox_custom.h"         // g_obj, g_page, Active, kVtable, W / Put, CallGuest, GuestNameLocked, the saved choice
#include "jukebox_header_core.h"
#include "jukebox_header_art.h"     // S112 JUKEMARKS: MATCH RULES' picture pack beside the page's, and the real mark's draw object
#include "music_picker_assets.h"    // ParseMenuFont: font000's glyph table from the player's files
#include "mouse_rules/jukebox.h"    // mouse_jukebox::Arrows / Box: the type the mouse / touch family (S112 JUKEMOUSE) reads

REX_EXTERN(__imp__sub_82B3F260);  // the UI node's element walker (each element: update slot 14, then draw slot 15 when shown)
REX_EXTERN(sub_82B553F8);         // the text element's draw (vtable 0x82065FF0 slot 15)
REX_EXTERN(sub_82B52628);         // the flat rectangle's draw (vtable 0x82065E80 slot 15)
REX_EXTERN(sub_82B4C228);         // the picture element's draw (vtable 0x820658C8 slot 15)

namespace wwe2k14::jukebox_header {

// The page frame's words: +1648 = sub_header's INDEX in the page's node (sub_82B3AAB8 +0x1F4 stores sub_82B07580's result, the find-by-
// name that returns an index, -1 when absent; the page's draw turns it into the element with sub_82B3E258), +4 = its layout page. The
// node's element list (sub_82B3F260 / sub_82B3E258: the words at node +12, count [[node+4]+12]). The page's node (sub_82B44C78):
// node [page+576] of the 272-byte array at [[page+8]+8]+704, count +140 (sub_82B3D600).
inline constexpr uint32_t kFrameSubHeader = 1648, kFrameListMode = 12, kFramePage = 4;
inline constexpr uint32_t kNodeElems = 12, kNodeRecord = 4, kRecordCount = 12;
inline constexpr uint32_t kPageHolder = 8, kPageNode = 576, kLayNodes = 704, kLayNodeCount = 140, kNodeStride = 272;
inline constexpr uint32_t kIdxSubHeader = 9, kNameSubHeader = 11;  // sub_header in p4/0 node 0 [file: uipr.py --elements]
// The page's elements by their place in p4/0 node 0 and their name index (element +364 = record +0) [file: uipr.py --elements].
inline constexpr uint32_t kIdxBeta = 1, kIdxShadow = 7, kIdxHeader = 8, kIdxTick = 23;
inline constexpr uint32_t kNameBeta = 3, kNameShadow = 9, kNameHeader = 10, kNameTick = 25;
inline constexpr uint32_t kVtText = 0x82065FF0, kVtRect = 0x82065E80, kVtPicture = 0x820658C8;
inline constexpr uint32_t kSizeText = 1280, kSizeRect = 1152, kSizePicture = 1168;  // sub_82B42B58's allocations per kind
// Element fields (menu_ui.md 3; element +N = record +(N - 364)).
inline constexpr uint32_t kName = 364, kScaleX = 416, kSizeW = 448, kSizeH = 452, kColour = 468, kScaleText = 560, kScaleTextY = 564,
                          kAlignH = 568, kAlignV = 572, kShown = 704, kShown2 = 708, kWorld = 720, kWorld2 = 784, kDraw = 848,
                          kColourOut = 928, kColourInt = 944, kString = 1136, kNumberMode = 1140;
inline constexpr const char* kTitle1 = "MUSIC JUKEBOX";  // text 41203, the header the page shows (its width is measured, not read)

struct Pool {
  uint32_t text[6] = {};  // title 2 shadow, title 2, '<' shadow, '<', '>' shadow, '>'
  uint32_t rect[2] = {};
  uint32_t mark[2] = {};  // the two real marks: copies of the page's picture element drawing tab_tex01
  uint32_t arrow[4] = {}; // MATCH RULES' arrows (S112 JUKEARROWS): left shadow, left face, right shadow, right face (picture copies)
  uint32_t tick = 0;
  uint32_t str_title2 = 0, str_prev = 0, str_next = 0;
  bool ok = false;
};

struct State {
  std::mutex mutex;               // `arrows` and `arrows_frame` (game thread writes, the mouse family's UI thread reads)
  Rect prev_hit, next_hit;
  uint64_t arrows_frame = 0;
  // game thread only (the elements are found again at every walk: nothing of a closed page's layout is kept, S112 JUKEHEAD review)
  Pool pool;
  bool font_tried = false, font_ok = false;
  music_picker::MenuFont font;
  bool dimmed = false;            // the game's header is dimmed by us (restored on the sub-list)
  bool logged = false, warned = false;
  uint32_t why_visit = 0, why_seen = 0;  // the reasons logged this page visit (jukebox_custom::g_visit), one line each
  uint32_t walks = 0;                    // walks seen this visit without finding the jukebox node
  bool matched = false;                  // the node was found this visit
  std::vector<jukebox_custom::Track> catalogue;   // the custom tracks, read once per page visit (the tick)
  uint32_t catalogue_visit = 0;   // jukebox_custom::g_visit when it was read (0 = never)
  uint32_t turns_seen = 0, turns_visit = 0;  // jukebox_custom::g_turns / g_visit as last taken (S112 JUKEARROWS)
  int flash = -1;                 // the arrow flashing since flash_start (0 left, 1 right), -1 none
  uint64_t flash_start = 0;
};
inline State& S() {
  static State s;
  return s;
}

inline float RdF(uint8_t* base, uint32_t a) {
  const uint32_t v = jukebox_custom::W(base, a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
inline void PutF(uint8_t* base, uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  jukebox_custom::Put(base, a, v);
}

inline uint32_t Alloc16(uint32_t bytes) {
  const uint32_t raw = REX_KERNEL_MEMORY()->SystemHeapAlloc(bytes + 16);
  return raw ? (raw + 15u) & ~15u : 0;
}

inline bool MakePool(Pool& p) {
  for (uint32_t& t : p.text) t = Alloc16(kSizeText);
  for (uint32_t& r : p.rect) r = Alloc16(kSizeRect);
  for (uint32_t& m : p.mark) m = Alloc16(kSizePicture);
  for (uint32_t& a : p.arrow) a = Alloc16(kSizePicture);
  p.tick = Alloc16(kSizePicture);
  std::lock_guard lock(jukebox_custom::g_mutex);
  p.str_title2 = jukebox_custom::GuestNameLocked(jukebox_custom::kTabTitle);
  p.str_prev = jukebox_custom::GuestNameLocked("<");
  p.str_next = jukebox_custom::GuestNameLocked(">");
  p.ok = p.tick && p.rect[0] && p.rect[1] && p.mark[0] && p.mark[1] && p.str_title2 && p.str_prev && p.str_next;
  for (uint32_t t : p.text) p.ok = p.ok && t;
  for (uint32_t a : p.arrow) p.ok = p.ok && a;
  return p.ok;
}

// The font's glyph widths (font000 of the player's fontHD.pac, the face the header element draws with: its font slot is 0).
inline void LoadFont(State& s) {
  if (s.font_tried) return;
  s.font_tried = true;
  std::vector<uint8_t> pac(0x40000);
  pac.resize(game_files::Read("game:\\pac\\menu\\fontHD.pac", std::span<uint8_t>(pac.data(), pac.size()), 0));
  s.font_ok = music_picker::ParseMenuFont(pac, s.font);
  if (!s.font_ok) REXLOG_WARN("[wwe2k14][jukebox] header: font000 could not be read from fontHD.pac; the header uses a fixed glyph width");
}
inline int GlyphWidth(const State& s, uint32_t code) {
  if (!s.font_ok) return code == ' ' ? 13 : 22;  // font000's space and a typical capital (sheet px), when the font is not readable
  const auto it = s.font.glyphs.find(code);
  return it == s.font.glyphs.end() ? -1 : int(it->second.w);
}

// The reasons the header art is not drawn, each logged once per page visit (S112 JUKEHEAD2: a check run names the cause).
enum Why : uint32_t { kWhyNotOurs = 1, kWhyNoNode = 2, kWhyElements = 4, kWhySubList = 8, kWhyHidden = 16, kWhyMeasure = 32, kWhyNodeWord = 64, kWhyIndex = 128 };
inline bool FirstWhy(State& s, uint32_t why) {
  const uint32_t visit = jukebox_custom::g_visit.load();
  if (s.why_visit != visit) s.why_visit = visit, s.why_seen = 0, s.walks = 0, s.matched = false;
  if (s.why_seen & why) return false;
  s.why_seen |= why;
  return true;
}

// The element at index i of a node (sub_82B3E258), 0 outside the node.
inline uint32_t ElementAt(uint8_t* base, uint32_t node, uint32_t i) {
  using jukebox_custom::W;
  const uint32_t arr = W(base, node + kNodeElems), rec = W(base, node + kNodeRecord);
  const uint32_t count = rec ? W(base, rec + kRecordCount) : 0;
  return arr && i < count && count <= 4096 ? W(base, arr + 4 * i) : 0;
}

// The page's own node (sub_82B44C78 on the frame's page), 0 when a word on the way is unset.
inline uint32_t PageNode(uint8_t* base, uint32_t frame) {
  using jukebox_custom::W;
  const uint32_t page = W(base, frame + kFramePage), holder = page ? W(base, page + kPageHolder) : 0, lay = holder ? W(base, holder + 8) : 0;
  if (!lay) return 0;
  const uint32_t arr = W(base, lay + kLayNodes), n = W(base, lay + kLayNodeCount), idx = W(base, page + kPageNode);
  return arr && idx < n ? arr + kNodeStride * idx : 0;
}

// Is `node` the jukebox page's node? The element at the frame's sub_header INDEX is a text element named sub_header, and the four
// elements we copy (Beta_1, header_Shadow, header, check_tex_1 into elem[0..3]) are at their places with their names and classes. The
// node the page's own getter names is compared too (a difference is logged once: the content decides). Every walk: a cache keyed on
// the frame's address would outlive the page when the game reopens it at the same address.
inline bool FindElements(uint8_t* base, State& s, uint32_t node, uint32_t frame, uint32_t (&elem)[4]) {
  using jukebox_custom::W;
  const uint32_t sub_idx = W(base, frame + kFrameSubHeader);
  if (sub_idx != kIdxSubHeader) {
    if (FirstWhy(s, kWhyIndex)) REXLOG_INFO("[wwe2k14][jukebox] header off: the page's sub_header index is {} (expected {})", int32_t(sub_idx), kIdxSubHeader);
    return false;
  }
  const uint32_t sub = ElementAt(base, node, sub_idx);
  if (!sub || W(base, sub) != kVtText || W(base, sub + kName) != kNameSubHeader) return false;  // another node
  const uint32_t idx[4] = {kIdxBeta, kIdxShadow, kIdxHeader, kIdxTick}, name[4] = {kNameBeta, kNameShadow, kNameHeader, kNameTick};
  const uint32_t vt[4] = {kVtRect, kVtText, kVtText, kVtPicture};
  for (int k = 0; k < 4; ++k) {
    const uint32_t e = ElementAt(base, node, idx[k]);
    if (!e || W(base, e) != vt[k] || W(base, e + kName) != name[k]) {
      if (FirstWhy(s, kWhyElements))
        REXLOG_WARN("[wwe2k14][jukebox] header off: element {} of the jukebox node is not the one expected (name {} class {:08X})", idx[k],
                    e ? W(base, e + kName) : 0u, e ? W(base, e) : 0u);
      return false;
    }
    elem[k] = e;
  }
  if (const uint32_t want = PageNode(base, frame); want != node && FirstWhy(s, kWhyNodeWord))
    REXLOG_INFO("[wwe2k14][jukebox] header: the jukebox node {:08X} was found by its elements; the page's node word names {:08X}", node, want);
  return true;
}

// A copy of `src` (`bytes` long) moved by dx along the line, with our string (text) and colour level; drawn with `draw`.
inline void DrawTextCopy(PPCContext& ctx, uint8_t* base, uint32_t dst, uint32_t src, float dx, uint32_t str, int rgb_level255, uint32_t alpha255) {
  std::memcpy(rex::memory::GuestPtr(base, dst), rex::memory::GuestPtr(base, src), kSizeText);
  for (uint32_t row3 : {kWorld + 48u, kWorld2 + 48u, kDraw + 48u}) PutF(base, dst + row3, RdF(base, dst + row3) + dx);
  jukebox_custom::Put(base, dst + kString, str);
  jukebox_custom::Put(base, dst + kNumberMode, 0);
  jukebox_custom::Put(base, dst + kShown, 1);
  jukebox_custom::Put(base, dst + kShown2, 1);
  if (rgb_level255 >= 0)
    for (uint32_t c = 0; c < 3; ++c) jukebox_custom::Put(base, dst + kColourInt + 4 * c, uint32_t(rgb_level255));
  jukebox_custom::Put(base, dst + kColourInt + 12, alpha255);
  jukebox_custom::CallGuest(ctx, base, sub_82B553F8, dst);
}

// A rectangle / picture copy placed at (cx, cy) with its own size, an upright matrix (sheared for a stand-in mark), our colour.
// `picture` (a picture copy only): the draw object it draws with instead of the original's (+1136 and +1140, the two words the
// element's init sets to one object, sub_82B4C0A0 +0xC4 / +0xE4), over the whole picture (UV 0, 0 .. 1, 1 at +592..+604: tab_tex01's
// own record values; the draw sub_82B4B6C8 hands them to the object).
inline constexpr uint32_t kPicObj = 1136, kPicObj2 = 1140, kPicUv = 592;
inline void DrawShapeCopy(PPCContext& ctx, uint8_t* base, void (*draw)(PPCContext&, uint8_t*), uint32_t dst, uint32_t src, uint32_t bytes, float cx,
                          float cy, float w, float h, float shear, Rgb rgb, uint32_t alpha255, uint32_t picture = 0, bool turned = false) {
  std::memcpy(rex::memory::GuestPtr(base, dst), rex::memory::GuestPtr(base, src), bytes);
  for (uint32_t m : {kWorld, kWorld2, kDraw}) {
    const float z = RdF(base, dst + m + 56);
    const float rows[16] = {1, 0, 0, 0, shear, 1, 0, 0, 0, 0, 1, 0, cx, cy, z, 1};
    for (uint32_t i = 0; i < 16; ++i) PutF(base, dst + m + 4 * i, rows[i]);
  }
  PutF(base, dst + kScaleX, 1.0f), PutF(base, dst + kScaleX + 4, 1.0f);
  PutF(base, dst + kSizeW, w), PutF(base, dst + kSizeH, h);
  jukebox_custom::Put(base, dst + kShown, 1);
  jukebox_custom::Put(base, dst + kShown2, 1);
  jukebox_custom::Put(base, dst + kColourInt, rgb.r);
  jukebox_custom::Put(base, dst + kColourInt + 4, rgb.g);
  jukebox_custom::Put(base, dst + kColourInt + 8, rgb.b);
  jukebox_custom::Put(base, dst + kColourInt + 12, alpha255);
  if (picture) {
    jukebox_custom::Put(base, dst + kPicObj, picture);
    jukebox_custom::Put(base, dst + kPicObj2, picture);
    // `turned`: the picture turned 180 degrees (UV 1, 1 .. 0, 0), how MATCH RULES' left arrow is its right one (S112 JUKEARROWS).
    const float uv[4] = {turned ? 1.0f : 0.0f, turned ? 1.0f : 0.0f, turned ? 0.0f : 1.0f, turned ? 0.0f : 1.0f};
    for (uint32_t i = 0; i < 4; ++i) PutF(base, dst + kPicUv + 4 * i, uv[i]);
  }
  jukebox_custom::CallGuest(ctx, base, draw, dst);
}

inline void SetHeaderLevel(uint8_t* base, uint32_t header, float level) {
  for (uint32_t c = 0; c < 3; ++c) PutF(base, header + kColour + 4 * c, level);
}

// How many custom tracks are ticked (the saved choice against the tracks there are), the catalogue read once per page visit.
inline size_t CustomOn(State& s) {
  std::lock_guard lock(jukebox_custom::g_mutex);
  if (!jukebox_custom::g_loaded) jukebox_custom::LoadChoicesLocked();
  if (const uint32_t visit = jukebox_custom::g_visit.load(); s.catalogue_visit != visit) {
    s.catalogue = jukebox_custom::ScanCatalogue();
    s.catalogue_visit = visit;
  }
  return jukebox_custom::SelectedCount(s.catalogue, jukebox_custom::g_on);
}

// Game thread, after the game's walker drew `node`.
inline void AfterWalk(PPCContext& ctx, uint8_t* base, uint32_t node) {
  using jukebox_custom::W;
  const uint32_t frame = jukebox_custom::g_obj.load();
  if (!frame) return;
  State& s = S();
  if (!jukebox_custom::PageIsOurs(base, frame)) {
    if (FirstWhy(s, kWhyNotOurs))
      REXLOG_INFO("[wwe2k14][jukebox] header off: the open frame {:08X} is not the jukebox page of ours (mods / custom music {}, class {:08X})", frame,
                  jukebox_custom::Active() ? "on" : "off", W(base, frame));
    return;
  }
  uint32_t elem[4] = {};
  if (!FindElements(base, s, node, frame, elem)) {  // another node (or the reason was logged)
    FirstWhy(s, 0);  // the visit's counters reset when a new visit starts
    if (!s.matched && ++s.walks == 600 && FirstWhy(s, kWhyNoNode))
      REXLOG_WARN("[wwe2k14][jukebox] header off: 600 node walks this visit and none holds the jukebox's elements (the page's node word names {:08X}, "
                  "sub_header index {})", PageNode(base, frame), int32_t(W(base, frame + kFrameSubHeader)));
    return;
  }
  s.matched = true;
  const uint32_t beta = elem[0], shadow = elem[1], header = elem[2], tick = elem[3];
  if (W(base, frame + kFrameListMode) != 0) {  // the USER PLAYLIST sub-list: the game's header alone, undimmed
    if (s.dimmed) SetHeaderLevel(base, header, 1.0f), s.dimmed = false;
    if (FirstWhy(s, kWhySubList)) REXLOG_INFO("[wwe2k14][jukebox] header off: the USER PLAYLIST sub-list (the tabs do not turn there)");
    return;
  }
  if (W(base, header + kShown) == 0 || W(base, header + kShown2) == 0) {  // the game did not draw its header this frame
    if (FirstWhy(s, kWhyHidden))
      REXLOG_INFO("[wwe2k14][jukebox] header off: the page's header element is not shown (+704 {} +708 {})", W(base, header + kShown), W(base, header + kShown2));
    return;
  }
  if (!s.pool.ok && !MakePool(s.pool)) {
    if (!s.warned) REXLOG_WARN("[wwe2k14][jukebox] header: no guest memory for the header copies");
    s.warned = true;
    return;
  }
  LoadFont(s);
  const HeaderLayout L;
  const int tab = jukebox_custom::g_page.load() == 1 ? 1 : 0;
  // The first title: the game's own header, dimmed on the CUSTOM MUSIC tab (its update composes the colour on the next frame).
  SetHeaderLevel(base, header, TitleLevel(tab, 0, L));
  s.dimmed = tab == 1;
  // Measure (screen units) from the header element as the game updated it this frame. Its draw matrix's translation is the text box's
  // centre; the line's top follows the box's y alignment (TextTop, the game's rule).
  Measure m;
  const float box_w = RdF(base, header + kSizeW) * RdF(base, header + kScaleX);
  const float box_h = RdF(base, header + kSizeH) * RdF(base, header + kScaleX + 4);
  const int align_h = int(W(base, header + kAlignH)), align_v = int(W(base, header + kAlignV));
  m.title_left = RdF(base, header + kDraw + 48) - 0.5f * box_w;
  m.scale = RdF(base, header + kScaleText) * 0.5f;
  m.cell = s.font_ok && s.font.cell > 0 ? s.font.cell : 40.0f;
  m.title_top = TextTop(RdF(base, header + kDraw + 52), box_h, m.cell * RdF(base, header + kScaleTextY) * 0.5f, align_v);
  auto width_of = [&](uint32_t c) { return GlyphWidth(s, c); };
  m.w_title1 = TextWidth(kTitle1, width_of, m.scale, L.pen_tail);
  m.w_title2 = TextWidth(jukebox_custom::kTabTitle, width_of, m.scale, L.pen_tail);
  m.w_prev = TextWidth("<", width_of, m.scale, L.pen_tail);
  m.w_next = TextWidth(">", width_of, m.scale, L.pen_tail);
  if (!(m.scale > 0.05f && m.scale < 4.0f) || !(m.title_left > -kUiW && m.title_left < 2 * kUiW)) {
    if (FirstWhy(s, kWhyMeasure))
      REXLOG_WARN("[wwe2k14][jukebox] header off: the header element's measure is out of range (text scale {:.3f}, box left {:.1f})", m.scale, m.title_left);
    return;
  }
  const Placed p = Place(m, L);
  const uint32_t alpha = W(base, header + kColourInt + 12) & 0xFFu;  // the header's own fade
  const float dx_title2 = p.title2_left - m.title_left, dx_prev = p.prev_left - m.title_left, dx_next = p.next_left - m.title_left;
  const Pool& P = s.pool;
  // the second title (shadow, then the text)
  DrawTextCopy(ctx, base, P.text[0], shadow, dx_title2, P.str_title2, -1, W(base, shadow + kColourInt + 12) & 0xFFu);
  DrawTextCopy(ctx, base, P.text[1], header, dx_title2, P.str_title2, int(Level255(TitleLevel(tab, 1, L))), alpha);
  // The arrows' flash (S112 JUKEARROWS): MATCH RULES plays the pressed arrow once from frame 0 (white, red, white). A tab turn is
  // jukebox_custom::g_turns with its press (LT / the left arrow, RT / the right); the first walk of a visit only takes the count.
  const uint64_t now = g_guest_frame.load(std::memory_order_relaxed);
  const uint32_t visit = jukebox_custom::g_visit.load(), turns = jukebox_custom::g_turns.load();
  if (turns != s.turns_seen || visit != s.turns_visit) {
    if (visit == s.turns_visit) {
      const uint32_t press = jukebox_custom::g_turn_press.load();
      s.flash = press == jukebox_custom::kPressLt ? 0 : press == jukebox_custom::kPressRt ? 1 : -1;
      s.flash_start = now;
    }
    s.turns_seen = turns, s.turns_visit = visit;
  }
  // the two slanted marks, coloured as MATCH RULES colours its own (the shown page's red, the other grey): the game's real mark
  // (tab_tex01 from MATCH RULES' picture pack, src\jukebox_header_art.h) drawn by copies of the page's own picture element; the
  // sheared rectangle stands in only when that pack could not be loaded (logged once per jukebox reader). Then the arrows: MATCH
  // RULES' own value arrow corsor01b from the same pack (S112 JUKEARROWS): a black shadow 2 px down-right under a white face that
  // flashes red when pressed, the left one turned 180 degrees, centred on the glyph boxes the hit boxes are built from; the font's
  // '<' '>' stand in when the pack (or that picture) is missing.
  bool real_marks = false, real_arrows = false;
  {
    std::lock_guard art_lock(jukebox_header_art::g_mutex);
    if (const uint32_t obj = jukebox_header_art::MarkObjectLocked(ctx, base, tick)) {
      real_marks = true;
      for (int k = 0; k < 2; ++k)
        DrawShapeCopy(ctx, base, sub_82B4C228, P.mark[k], tick, kSizePicture, p.mark_cx[k], p.centre_y, L.mark_w, L.mark_h, 0.0f,
                      MarkColour(tab, k), alpha, obj);
      if (const uint32_t arrow = jukebox_header_art::g_art.arrow) {
        real_arrows = true;
        for (int k = 0; k < 2; ++k) {
          const float cx = k == 0 ? p.prev_box.cx() : p.next_box.cx();
          const Rgb face = ArrowFace(ArrowTime(s.flash == k ? int64_t(now - s.flash_start) : -1));
          DrawShapeCopy(ctx, base, sub_82B4C228, P.arrow[2 * k], tick, kSizePicture, cx + L.arrow_shadow, p.centre_y + L.arrow_shadow,
                        L.arrow_size, L.arrow_size, 0.0f, kArrowShadow, alpha, arrow, k == 0);
          DrawShapeCopy(ctx, base, sub_82B4C228, P.arrow[2 * k + 1], tick, kSizePicture, cx, p.centre_y, L.arrow_size, L.arrow_size, 0.0f,
                        face, alpha, arrow, k == 0);
        }
      }
    }
  }
  if (!real_arrows) {  // the font's arrows (always white: they are the controls)
    DrawTextCopy(ctx, base, P.text[2], shadow, dx_prev, P.str_prev, -1, W(base, shadow + kColourInt + 12) & 0xFFu);
    DrawTextCopy(ctx, base, P.text[3], header, dx_prev, P.str_prev, 255, alpha);
    DrawTextCopy(ctx, base, P.text[4], shadow, dx_next, P.str_next, -1, W(base, shadow + kColourInt + 12) & 0xFFu);
    DrawTextCopy(ctx, base, P.text[5], header, dx_next, P.str_next, 255, alpha);
  }
  if (!real_marks)
    for (int k = 0; k < 2; ++k)
      DrawShapeCopy(ctx, base, sub_82B52628, P.rect[k], beta, kSizeRect, p.mark_cx[k], p.centre_y, L.rect_w, L.mark_h, L.mark_shear,
                    MarkColour(tab, k), alpha);
  // custom music is on: the rows' own check mark after the second title
  const size_t on = CustomOn(s);
  if (ShowTick(on))
    DrawShapeCopy(ctx, base, sub_82B4C228, P.tick, tick, kSizePicture, p.tick_cx, p.centre_y, L.tick_size, L.tick_size, 0.0f, Rgb{255, 255, 255},
                  alpha);
  {
    std::lock_guard lock(s.mutex);
    s.prev_hit = p.prev_hit, s.next_hit = p.next_hit;
    s.arrows_frame = g_guest_frame.load(std::memory_order_relaxed);
  }
  if (!s.logged) {
    s.logged = true;
    REXLOG_INFO("[wwe2k14][jukebox] header: title 1 at x {:.0f} width {:.0f} (scale {:.2f}, font {}), arrows at x {:.0f} / {:.0f} ({}), marks {:.0f} / {:.0f} "
                "({}; the titles' middle {:.0f}), title 2 at x {:.0f}, line y {:.0f} (box {:.0f} x {:.0f}, align x {} y {}); {} custom track(s) on",
                m.title_left, m.w_title1, m.scale, s.font_ok ? "font000" : "fixed widths", p.prev_box.cx(), p.next_box.cx(),
                real_arrows ? "MATCH RULES' corsor01b" : "font", p.mark_cx[0],
                p.mark_cx[1], real_marks ? "MATCH RULES' tab_tex01" : "stand-in rectangles", 0.5f * (m.title_left + m.w_title1 + p.title2_left),
                p.title2_left, p.centre_y, box_w, box_h, align_h, align_v, on);
  }
}

// Any thread: the two arrows' hit boxes in the game's 1280 x 720 screen while the header was drawn in the last two guest frames, else
// unset (no arrows on screen).
struct ArrowRects {
  Rect prev, next;
};
inline ArrowRects ArrowBoxes() {
  State& s = S();
  ArrowRects a;
  std::lock_guard lock(s.mutex);
  const uint64_t now = g_guest_frame.load(std::memory_order_relaxed);
  if (!s.prev_hit.set || now > s.arrows_frame + 2) return a;
  a.prev = s.prev_hit, a.next = s.next_hit;
  return a;
}

// The same boxes in the mouse / touch family's type (S112 JUKEMOUSE, src\mouse_rules\jukebox_sdk.h g_arrow_source = &ArrowsForMouse,
// set by the app's install).
inline mouse_jukebox::Arrows ArrowsForMouse() {
  const ArrowRects r = ArrowBoxes();
  auto box = [](const Rect& q) {
    mouse_jukebox::Box b;
    b.x0 = q.x0, b.y0 = q.y0, b.x1 = q.x1, b.y1 = q.y1, b.set = q.set;
    return b;
  };
  mouse_jukebox::Arrows a;
  a.prev = box(r.prev), a.next = box(r.next);
  return a;
}

}  // namespace wwe2k14::jukebox_header

// The UI node walker: the game's elements, then (on the open jukebox page's node only) our header copies inside the node's draw.
REX_HOOK_RAW(sub_82B3F260) {
  const uint32_t node = ctx.r3.u32;
  __imp__sub_82B3F260(ctx, base);
  if (wwe2k14::jukebox_custom::g_obj.load(std::memory_order_relaxed) == 0) return;
  const PPCContext saved = ctx;
  wwe2k14::jukebox_header::AfterWalk(ctx, base, node);
  ctx = saved;
}
