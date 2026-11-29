// wwe2k14 - S111 CASTABS: where the Create a Superstar editor draws its tab bar: the four tab icons and the LB / RB indicators, as
// 1280 x 720 boxes for the mouse's hit test (src\mouse_cas.h arms the presses). Reads guest words only (mouse_layout's page-checked
// reader), so tools\menus\mouse_cas_tabs_unit\mouse_cas_tabs_unit.cpp compiles it over fake guest memory.
// Settled by docs\research\s111\CASTABS.md:
//   - The tab bar object T = H+940 does not draw the tabs: its record (T+448 = 325, sub_833C7300) is the ring-attire strip. The icons and
//     indicators are elements of one group (element 2531 in the player's p22/7000) that is a child of the record the current page P draws
//     ([P+448], 327 for a list page; the page draw sub_833B3E60 -> sub_823C6668 on [P+656]). The group is found here as the record child
//     whose item node holds element 820, so no group number is assumed.
//   - Tab t = picture element 824 + t when it is the current tab (t == T+940), 820 + t when not (sub_833C71A0 hides the other of the pair
//     through +144); both have one place and size, left to right at x 362 + 16 t, so t IS the game's tab index (0 HEAD, 1 BODY, 2 CLOTHING,
//     3 OTHER: the refresh's labels 6362 / 6360 / 6361 / 6363); four dots, none past x 426 (S111 FIXCAS).
//   - The indicators 818 (LB) / 819 (RB) are kind-1 TEXT elements: no size of their own (+20 / +24 are 0); sub_833C7060 hides them
//     (+144 = 1) while the tabs are off (T+936 == 0). The text draw sub_823C3400 sets the font text object's scale (slot +208:
//     +32 / +560 = +132 x +12 x context sx, +36 / +564 likewise in y), measures the string (slot +216 = sub_82BCFB98: glyph advances from
//     the font's own records, sub_82C4D5B8 / sub_82C4C6A0; a code >= 0xE000 (a button icon) is scaled by +560, others by +32; the height
//     is the tallest glyph times the larger of +36 / +564; all halved while the 2D transform's word +20 is 1), and for anchor 4 places the
//     text centred on the element's place (slot +20 -> the centre setter sub_82BC8ED8, half the measured size each side).
// Modelled: one code point strings (the LB / RB strings are one icon each) at anchor 4, without the +20 / +24 fit and the +54 bit 512 shift.
#pragma once

#include <cmath>
#include <cstdint>

#include "mouse_cas_core.h"
#include "mouse_layout.h"

namespace wwe2k14::mouse_cas_tabs {

namespace ml = mouse_layout;
using ml::Float;
using ml::Rect;
using ml::Word;

// The layout elements (sub_833C71A0: 820 + t shown for the other tabs, 824 + t for the current one; sub_833C7060: 818 / 819).
constexpr int32_t kIndicatorLb = 818, kIndicatorRb = 819, kTabOther = 820, kTabCurrent = 824;
constexpr int kTabs = 4;
// A text element (sub_823C3400) and its font's text object.
constexpr uint32_t kElFontSlot = 68, kElFlags = 54, kElFlagScale = 56, kElText = 164, kItemKindText = 1;
constexpr uint32_t kLayFontSlots = 156, kSlotTextObject = 1044;  // text object = [[X + 156 + 4 k] + 1044], k = element +68 (0..7)
constexpr int32_t kFontSlots = 8;
constexpr uint32_t kFlagScaleIs32 = 32, kFlagScaleBy56 = 64, kFlagShift512 = 512;
constexpr uint32_t kTextFont = 520, kTextFixedWidth = 544;  // sub_82BCFB98: the font ([+520]), a fixed advance per unit when +544 > 0
// The font (sub_82C4C6A0 / sub_82C4C4B8 / sub_82C4D5B8): codes below 256 in a direct table at +12; others in groups of 28-byte records.
constexpr uint32_t kFontGroupCount = 0, kFontGroups = 4, kFontDefaultCode = 8, kFontDirect = 12, kGroupStride = 32, kGroupRecCount = 8,
                   kGroupRecs = 16, kGlyphStride = 28, kGlyphAdvance = 16, kGlyphCode = 20;  // +16 u16 advance, +18 u16 height
constexpr uint32_t kIconFirstCode = 0xE000;
constexpr uint32_t k2dTransformPtr = 0x8392DD80, k2dHalfFlag = 20;  // sub_82BCFB98 +80..+94: halves the scales when [[ptr]+20] == 1
constexpr int32_t kMaxGlyphGroups = 64, kMaxGlyphs = 65536;

inline uint32_t Half(uint32_t a) { return (uint32_t(ml::Byte(a)) << 8) | ml::Byte(a + 1); }

// The child group of record node `rec` whose item node holds element e (mouse_layout GroupHolding's walk), 0 when none.
inline uint32_t GroupElementHolding(uint32_t rec, uint32_t e) {
  const uint32_t kids = rec ? Word(rec + ml::kNodeChildren) : 0;
  const int32_t n = rec ? int32_t(Word(rec + ml::kNodeChildCount)) : 0;
  for (int32_t j = 0; kids && e && j < n && j < ml::kMaxChildren; ++j) {
    const uint32_t g = kids + ml::kElemStride * uint32_t(j), item = Word(g + ml::kElItem);
    const uint32_t first = item ? Word(item + ml::kNodeChildren) : 0;
    const int32_t m = item ? int32_t(Word(item + ml::kNodeChildCount)) : 0;
    if (first && m > 0 && e >= first && e < first + ml::kElemStride * uint32_t(m)) return g;
  }
  return 0;
}

// The context inside the tab group of page P's record (not ok: no such group, or the group is hidden).
inline ml::Place TabGroup(uint32_t P, uint32_t& X) {
  X = P ? Word(P + mouse_cas_core::kPLayout) : 0;
  const uint32_t rec = ml::Record(X, int32_t(Word(P + mouse_cas_core::kPRecord)));
  const ml::Place c = ml::EnterNode(ml::Root(), rec);
  const uint32_t g = c.ok ? GroupElementHolding(rec, ml::Element(X, kTabOther)) : 0;
  if (!g || Word(g + ml::kElHidden)) return ml::Place{};
  return ml::EnterGroup(c, g);
}

// The font's glyph record of `code` (sub_82C4C6A0), 0 when the font has none.
inline uint32_t Glyph(uint32_t font, uint32_t code) {
  if (!font) return 0;
  if (code < 256)
    if (const uint32_t g = Word(font + kFontDirect + 4 * code)) return g;
  const uint32_t groups = Word(font + kFontGroups);
  int32_t n = int32_t(Word(font + kFontGroupCount));
  if (n > kMaxGlyphGroups) n = kMaxGlyphGroups;
  for (int32_t i = n - 1; groups && i >= 0; --i) {  // sub_82C4C4B8: the highest group whose code range holds `code`
    const uint32_t grp = groups + kGroupStride * uint32_t(i), recs = Word(grp + kGroupRecs);
    const int32_t cnt = int32_t(Word(grp + kGroupRecCount));
    if (!recs || cnt <= 0 || cnt > kMaxGlyphs) continue;
    if (code < Word(recs + kGlyphCode) || code > Word(recs + kGlyphStride * uint32_t(cnt - 1) + kGlyphCode)) continue;
    int32_t lo = 0, hi = cnt;  // the lower bound by the code word +20
    while (lo < hi) {
      const int32_t mid = (lo + hi) / 2;
      if (Word(recs + kGlyphStride * uint32_t(mid) + kGlyphCode) < code) lo = mid + 1;
      else hi = mid;
    }
    return lo < cnt && Word(recs + kGlyphStride * uint32_t(lo) + kGlyphCode) == code ? recs + kGlyphStride * uint32_t(lo) : 0;
  }
  return 0;
}

// The one code point of the UTF-8 string at s, 0 when it is empty, not one code point, or malformed.
inline uint32_t OneCodePoint(uint32_t s) {
  const uint32_t b0 = s ? ml::Byte(s) : 0;
  uint32_t cp = 0, len = 0;
  if (b0 == 0) return 0;
  if (b0 < 0x80) cp = b0, len = 1;
  else if ((b0 & 0xE0) == 0xC0) cp = b0 & 0x1F, len = 2;
  else if ((b0 & 0xF0) == 0xE0) cp = b0 & 0x0F, len = 3;
  else if ((b0 & 0xF8) == 0xF0) cp = b0 & 0x07, len = 4;
  else return 0;
  for (uint32_t i = 1; i < len; ++i) {
    const uint32_t b = ml::Byte(s + i);
    if ((b & 0xC0) != 0x80) return 0;
    cp = (cp << 6) | (b & 0x3F);
  }
  return ml::Byte(s + len) == 0 ? cp : 0;
}

// The 1280 x 720 box of text element e (layout X) drawn in context c, as the game's text draw measures and places it; not set when
// the element is hidden, not text, or outside what is modelled (see the header).
inline Rect TextBox(const ml::Place& c, uint32_t X, uint32_t e) {
  Rect r;
  if (!c.ok || !X || !e || Word(e + ml::kElHidden)) return r;
  const uint32_t item = Word(e + ml::kElItem);
  if (!item || Word(item + ml::kItemKind) != kItemKindText || ml::Byte(e + ml::kElAnchor) != ml::kAnchorCentre) return r;
  if (Float(e + ml::kElW) > 0 || Float(e + ml::kElH) > 0) return r;  // the fit-to-size rescales (sub_82BCDB18, +A08..+A40): not modelled
  const uint32_t flags = Half(e + kElFlags);
  if (flags & kFlagShift512) return r;
  const int32_t k = int32_t(Word(e + kElFontSlot));
  const uint32_t slot = k >= 0 && k < kFontSlots ? Word(X + kLayFontSlots + 4 * uint32_t(k)) : 0;
  const uint32_t text = slot ? Word(slot + kSlotTextObject) : 0, font = text ? Word(text + kTextFont) : 0;
  const uint32_t cp = OneCodePoint(Word(e + kElText));
  if (!font || !cp || cp == ' ') return r;
  uint32_t g = Glyph(font, cp);
  if (!g) g = Glyph(font, Word(font + kFontDefaultCode));
  if (!g) return r;
  const float sx = Float(e + ml::kElRunSx) * Float(e + ml::kElSx) * c.sx;  // text object +32 / +560 (slot +208)
  const float sy = Float(e + ml::kElRunSy) * Float(e + ml::kElSy) * c.sy;  // +36 / +564
  float s560 = sx, s564 = sy;
  if (!(flags & kFlagScaleIs32) && (flags & kFlagScaleBy56)) s560 *= Float(e + kElFlagScale), s564 *= Float(e + kElFlagScale);
  const uint32_t t2d = Word(k2dTransformPtr);
  const float half = t2d && Word(t2d + k2dHalfFlag) == 1 ? 0.5f : 1.0f;
  const int32_t fixed = int32_t(Word(text + kTextFixedWidth));
  const float adv = fixed > 0 ? float(fixed) : float(Half(g + kGlyphAdvance));
  const float w = adv * (fixed <= 0 && cp >= kIconFirstCode ? s560 : sx) * half;
  const float h = float(Half(g + kGlyphAdvance + 2)) * (sy > s564 ? sy : s564) * half;
  const float x = c.x + Float(e + ml::kElOffX) + Float(e + ml::kElX) * c.sx;
  const float y = c.y + Float(e + ml::kElOffY) + Float(e + ml::kElY) * c.sy;
  if (!(w > 0 && h > 0 && w < 2048 && h < 2048 && std::isfinite(x) && std::isfinite(y))) return r;
  r.x0 = (x - w / 2) * ml::kLayoutToScreen, r.y0 = (y - h / 2) * ml::kLayoutToScreen;
  r.x1 = (x + w / 2) * ml::kLayoutToScreen, r.y1 = (y + h / 2) * ml::kLayoutToScreen;
  r.set = true;
  return r;
}

// Tab t's icon box on page P (whichever of its pair is shown), not set when the bar is not drawn there.
inline Rect TabBox(uint32_t P, int t) {
  uint32_t X = 0;
  const ml::Place g = TabGroup(P, X);
  if (!g.ok || t < 0 || t >= kTabs) return Rect{};
  const uint32_t other = ml::Element(X, kTabOther + t), cur = ml::Element(X, kTabCurrent + t);
  const uint32_t e = other && !Word(other + ml::kElHidden) ? other : cur && !Word(cur + ml::kElHidden) ? cur : 0;
  return e ? ml::LeafBox(g, e) : Rect{};
}
// The tab under the 1280 x 720 point on page P, -1 when none.
inline int TabAt(uint32_t P, float ux, float uy) {
  for (int t = 0; t < kTabs; ++t)
    if (TabBox(P, t).Contains(ux, uy)) return t;
  return -1;
}

// The LB (side 0) / RB (side 1) indicator's box on page P, not set when hidden (tabs off) or not drawn there.
inline Rect IndicatorBox(uint32_t P, int side) {
  uint32_t X = 0;
  const ml::Place g = TabGroup(P, X);
  return g.ok && (side == 0 || side == 1) ? TextBox(g, X, ml::Element(X, side ? kIndicatorRb : kIndicatorLb)) : Rect{};
}
// The press an indicator under the point stands for (mouse_cas_core kLb / kRb), 0 when none.
inline uint32_t IndicatorAt(uint32_t P, float ux, float uy) {
  if (IndicatorBox(P, 0).Contains(ux, uy)) return mouse_cas_core::kLb;
  if (IndicatorBox(P, 1).Contains(ux, uy)) return mouse_cas_core::kRb;
  return 0;
}

}  // namespace wwe2k14::mouse_cas_tabs
