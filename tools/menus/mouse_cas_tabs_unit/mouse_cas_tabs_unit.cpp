// S111 CASTABS: host unit for src\mouse_cas_tabs.h (the Create a Superstar tab bar's boxes) over a fake guest memory.
// Scene, with the player's p22/7000 numbers (py -I tools\menus\yxmlbin.py --pac menu/MnLayHD.pac --leaf p22/7000): page P draws record 1
// whose one child is the group element 2531 (layout x 197, y 37, anchor 4, size 0) holding elements 818..827: the LB / RB text elements
// (x -27 / 26, scale 0.6, size 0, anchor 4, font slot 0, one icon code each: U+E00B / U+E00E) and the tab pictures 820 + t / 824 + t
// (x -12 + 8 t, 8 x 8, anchor 4). The font holds the two icons at 42 x 40 (the icon quads of the menu captures, docs\formats\ui_font.md)
// and 'A' at 20 x 40; the 2D transform's word +20 is 1 (the measure halves).
// Required: tab t's icon is screen x 362 + 16 t .. 378 + 16 t, y 66 .. 82; the LB box is centred on (340, 74), 25.2 x 24; RB on (446, 74);
// a hidden indicator (tabs off), a hidden group or a hidden lit / dim pair gives none; the fixed advance +544, the +54 bit 64 scale and the
// default glyph follow the measure; what is not modelled (two code points, a +20 fit) gives none.
// `--twin pixelflag`: the 2D transform's +20 flag is 0 (the measure does not halve).  `--twin record`: the page's record is one that does
// not hold the tab group (as the tab bar's own record 325).  `--twin order` (S111 FIXCAS): the dots laid right to left (t no longer the
// game's left-to-right tab index). All must make the checks FAIL (tools\menus\mouse_cas_tabs_selftest.py).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "mouse_cas_tabs.h"

namespace mt = wwe2k14::mouse_cas_tabs;
namespace mc = wwe2k14::mouse_cas_core;
namespace ml = wwe2k14::mouse_layout;
using rex_stub::Mem;

static int g_fails = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++g_fails;
}
static bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }
static void PutWord(uint32_t a, uint32_t v) {
  uint8_t* p = Mem().bytes.data() + (a - Mem().heap.base);
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
}
static void PutFloat(uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  PutWord(a, v);
}
static void PutByte(uint32_t a, uint8_t v) { Mem().bytes[a - Mem().heap.base] = v; }
static void PutHalf(uint32_t a, uint32_t v) { PutByte(a, uint8_t(v >> 8)), PutByte(a + 1, uint8_t(v)); }

constexpr uint32_t kBase = 0x82000000, kSize = 0x01A00000;  // up to past the 2D transform pointer 0x8392DD80
constexpr uint32_t kPage = 0x82010000, kLayout = 0x82020000, kRecords = 0x82030000, kElems = 0x82100000, kNode = 0x82040000,
                   kOtherNode = 0x82041000, kPictureItem = 0x82042000, kTextItem = 0x82042100, kFontSlot = 0x82043000,
                   kText = 0x82044000, kFont = 0x82045000, kGroups = 0x82046000, kGlyphs = 0x82047000, kDirectA = 0x82048000,
                   kStrLb = 0x82049000, kStrRb = 0x82049010, kStrTwo = 0x82049020, kStrMissing = 0x82049030, kTransform = 0x8204A000;
constexpr int32_t kGroupElem = 2531, kElemCount = 2600;

static uint32_t El(int32_t i) { return kElems + ml::kElemStride * uint32_t(i); }

static void PutLeaf(uint32_t e, float x, float y, float s, float w, float h, uint32_t item) {
  PutFloat(e + ml::kElX, x), PutFloat(e + ml::kElY, y);
  PutFloat(e + ml::kElSx, s), PutFloat(e + ml::kElSy, s);
  PutFloat(e + ml::kElW, w), PutFloat(e + ml::kElH, h);
  PutFloat(e + ml::kElRunSx, 1), PutFloat(e + ml::kElRunSy, 1);
  PutByte(e + ml::kElAnchor, ml::kAnchorCentre);
  PutWord(e + ml::kElItem, item);
}
static void PutString(uint32_t a, const char* s) {
  for (size_t i = 0;; ++i) {
    PutByte(a + uint32_t(i), uint8_t(s[i]));
    if (!s[i]) break;
  }
}
static void PutGlyph(uint32_t g, uint32_t code, uint32_t adv, uint32_t h) {
  PutHalf(g + mt::kGlyphAdvance, adv), PutHalf(g + mt::kGlyphAdvance + 2, h), PutWord(g + mt::kGlyphCode, code);
}

static void BuildScene(const std::string& twin) {
  rex_stub::Memory& m = Mem();
  m.heap.base = kBase, m.heap.size = kSize;
  m.bytes.assign(kSize, 0);
  // the layout: record 1 = the page's (its one child: the tab group), record 2 = another (its one child holds no tab element)
  PutWord(kLayout + ml::kLayRecords, kRecords), PutWord(kLayout + ml::kLayRecordCount, 3);
  PutWord(kLayout + ml::kLayElems, kElems), PutWord(kLayout + ml::kLayElemCount, kElemCount);
  for (uint32_t r = 1; r <= 2; ++r) {
    const uint32_t rec = kRecords + ml::kRecordStride * r;
    PutFloat(rec + ml::kNodeSx, 1), PutFloat(rec + ml::kNodeSy, 1);
    PutWord(rec + ml::kNodeChildCount, 1);
  }
  PutWord(kRecords + ml::kRecordStride * 1 + ml::kNodeChildren, El(kGroupElem));
  PutWord(kRecords + ml::kRecordStride * 2 + ml::kNodeChildren, El(kGroupElem + 1));
  // the tab group (2531) and a second group (2532) whose node holds element 900 only
  const uint32_t group = El(kGroupElem);
  PutLeaf(group, 197, 37, 1, 0, 0, kNode);
  PutWord(kNode + ml::kNodeChildren, El(mt::kIndicatorLb)), PutWord(kNode + ml::kNodeChildCount, 10);
  PutFloat(kNode + ml::kNodeSx, 1), PutFloat(kNode + ml::kNodeSy, 1);
  PutLeaf(El(kGroupElem + 1), 0, 0, 1, 0, 0, kOtherNode);
  PutWord(kOtherNode + ml::kNodeChildren, El(900)), PutWord(kOtherNode + ml::kNodeChildCount, 1);
  PutFloat(kOtherNode + ml::kNodeSx, 1), PutFloat(kOtherNode + ml::kNodeSy, 1);
  PutWord(kPictureItem + ml::kItemKind, ml::kKindPicture), PutWord(kTextItem + ml::kItemKind, mt::kItemKindText);
  for (int t = 0; t < mt::kTabs; ++t) {
    const float x = twin == "order" ? 12.0f - 8.0f * float(t) : -12.0f + 8.0f * float(t);  // the twin lays the dots right to left
    PutLeaf(El(mt::kTabOther + t), x, 0, 1, 8, 8, kPictureItem);
    PutLeaf(El(mt::kTabCurrent + t), x, 0, 1, 8, 8, kPictureItem);
    // tab 0 is the current one (T+940 = 0): sub_833C71A0 hides 820 + t and shows 824 + t for it, the reverse for the other three
    PutWord(El(t == 0 ? mt::kTabOther + t : mt::kTabCurrent + t) + ml::kElHidden, 1);
  }
  // the LB / RB text elements, font slot 0 -> the text object -> the font
  PutLeaf(El(mt::kIndicatorLb), -27, 0, 0.6f, 0, 0, kTextItem), PutWord(El(mt::kIndicatorLb) + mt::kElText, kStrLb);
  PutLeaf(El(mt::kIndicatorRb), 26, 0, 0.6f, 0, 0, kTextItem), PutWord(El(mt::kIndicatorRb) + mt::kElText, kStrRb);
  PutString(kStrLb, "\xEE\x80\x8B"), PutString(kStrRb, "\xEE\x80\x8E");  // U+E00B, U+E00E
  PutString(kStrTwo, "\xEE\x80\x8B\xEE\x80\x8E"), PutString(kStrMissing, "\xEE\x80\x90");  // two icons; U+E010 (not in the font)
  PutWord(kLayout + mt::kLayFontSlots, kFontSlot), PutWord(kFontSlot + mt::kSlotTextObject, kText);
  PutWord(kText + mt::kTextFont, kFont);
  PutWord(kFont + mt::kFontGroupCount, 1), PutWord(kFont + mt::kFontGroups, kGroups), PutWord(kFont + mt::kFontDefaultCode, 'A');
  PutWord(kFont + mt::kFontDirect + 4 * 'A', kDirectA), PutGlyph(kDirectA, 'A', 20, 40);
  PutWord(kGroups + mt::kGroupRecCount, 3), PutWord(kGroups + mt::kGroupRecs, kGlyphs);
  PutGlyph(kGlyphs, 0xE00B, 42, 40), PutGlyph(kGlyphs + mt::kGlyphStride, 0xE00E, 42, 40), PutGlyph(kGlyphs + 2 * mt::kGlyphStride, 0xE013, 44, 40);
  PutWord(mt::k2dTransformPtr, kTransform), PutWord(kTransform + mt::k2dHalfFlag, twin == "pixelflag" ? 0 : 1);
  // the page: its layout and record
  PutWord(kPage + mc::kPLayout, kLayout), PutWord(kPage + mc::kPRecord, twin == "record" ? 2 : 1);
}

int main(int argc, char** argv) {
  const std::string twin = argc > 2 && std::string(argv[1]) == "--twin" ? argv[2] : "";
  BuildScene(twin);
  std::printf("scene: the CAS tab group of p22/7000 under the page's record%s\n", twin.empty() ? "" : (" [TWIN: " + twin + "]").c_str());

  // tabs: group (197, 37) + icon x -12 + 8 t, 8 x 8 centred -> layout 181 + 8 t .. 189 + 8 t, 33 .. 41 -> screen x 2
  for (int t = 0; t < mt::kTabs; ++t) {
    const ml::Rect b = mt::TabBox(kPage, t);
    Check(b.set && Near(b.x0, 362.0f + 16.0f * float(t)) && Near(b.x1, 378.0f + 16.0f * float(t)) && Near(b.y0, 66) && Near(b.y1, 82),
          "tab " + std::to_string(t) + "'s icon is x " + std::to_string(362 + 16 * t) + ".." + std::to_string(378 + 16 * t) + ", y 66..82");
  }
  Check(mt::TabAt(kPage, 370, 74) == 0 && mt::TabAt(kPage, 418, 74) == 3, "a point on tab 0 / tab 3 gives 0 / 3 (lit or dim, whichever is shown)");
  Check(mt::TabAt(kPage, 361, 74) == -1 && mt::TabAt(kPage, 370, 90) == -1, "left of the bar / below it gives none");
  // S111 FIXCAS: t is the game's own tab index T+940, left to right (0 HEAD, 1 BODY, 2 CLOTHING, 3 OTHER): the third dot is tab 2, and the
  // bar has four dots, so x 426 (= 362 + 16 x 4, run 001's "tab 4" point) is on none
  Check(mt::TabAt(kPage, 402, 74) == 2, "x 402 (the third dot, 394..410) is tab 2 (CLOTHING)");
  Check(mt::TabAt(kPage, 426, 74) == -1 && mt::TabAt(kPage, 434, 74) == -1, "x 426 / 434 (where a fifth dot would be) is no tab: the bar has four");
  PutWord(El(mt::kTabCurrent) + ml::kElHidden, 1);  // tab 0's other icon (820) is hidden already: now both are
  Check(mt::TabAt(kPage, 370, 74) == -1, "tab 0 with both icons hidden gives none");
  PutWord(El(mt::kTabCurrent) + ml::kElHidden, 0);

  // LB: place (197 - 27, 37) = (170, 37); size 42 x 0.6 x 0.5 = 12.6 by 40 x 0.6 x 0.5 = 12 (layout) -> screen 25.2 x 24 centred on (340, 74)
  const ml::Rect lb = mt::IndicatorBox(kPage, 0), rb = mt::IndicatorBox(kPage, 1);
  Check(lb.set && Near(lb.x0, 327.4f) && Near(lb.x1, 352.6f) && Near(lb.y0, 62) && Near(lb.y1, 86), "the LB box is x 327.4..352.6, y 62..86");
  Check(rb.set && Near(rb.x0, 433.4f) && Near(rb.x1, 458.6f) && Near(rb.y0, 62) && Near(rb.y1, 86), "the RB box is x 433.4..458.6, y 62..86");
  Check(mt::IndicatorAt(kPage, 340, 74) == mc::kLb && mt::IndicatorAt(kPage, 446, 74) == mc::kRb, "a point on LB / RB gives LB / RB");
  Check(mt::IndicatorAt(kPage, 355, 74) == 0 && mt::IndicatorAt(kPage, 340, 60) == 0, "right of LB / above it gives none");
  PutWord(El(mt::kIndicatorLb) + ml::kElHidden, 1);  // sub_833C7060 with the tabs off
  Check(mt::IndicatorAt(kPage, 340, 74) == 0, "a hidden indicator (tabs off) gives none");
  PutWord(El(mt::kIndicatorLb) + ml::kElHidden, 0);

  // the measure's own rules
  PutWord(kText + mt::kTextFixedWidth, 30);
  const ml::Rect fixed = mt::IndicatorBox(kPage, 0);
  Check(fixed.set && Near(fixed.x1 - fixed.x0, 18), "a fixed advance +544 = 30 gives width 30 x 0.6 x 0.5 x 2 = 18");
  PutWord(kText + mt::kTextFixedWidth, 0);
  PutHalf(El(mt::kIndicatorLb) + mt::kElFlags, mt::kFlagScaleBy56), PutFloat(El(mt::kIndicatorLb) + mt::kElFlagScale, 2);
  const ml::Rect scaled = mt::IndicatorBox(kPage, 0);
  Check(scaled.set && Near(scaled.x1 - scaled.x0, 50.4f) && Near(scaled.y1 - scaled.y0, 48), "+54 bit 64 with +56 = 2 doubles the icon");
  PutHalf(El(mt::kIndicatorLb) + mt::kElFlags, mt::kFlagScaleBy56 | mt::kFlagScaleIs32);
  const ml::Rect is32 = mt::IndicatorBox(kPage, 0);
  Check(is32.set && Near(is32.x1 - is32.x0, 25.2f), "+54 bit 32 keeps the plain scale (bit 64 ignored)");
  PutHalf(El(mt::kIndicatorLb) + mt::kElFlags, 0);
  PutWord(El(mt::kIndicatorLb) + mt::kElText, kStrMissing);
  const ml::Rect fallback = mt::IndicatorBox(kPage, 0);
  Check(fallback.set && Near(fallback.x1 - fallback.x0, 12), "a code the font lacks takes the default glyph ('A', 20 wide, not an icon: x 0.6 x 0.5 x 2 = 12)");
  PutWord(El(mt::kIndicatorLb) + mt::kElText, kStrTwo);
  Check(!mt::IndicatorBox(kPage, 0).set, "two code points (the pen and kerning are not modelled) give none");
  PutWord(El(mt::kIndicatorLb) + mt::kElText, kStrLb);
  PutFloat(El(mt::kIndicatorLb) + ml::kElW, 10);
  Check(!mt::IndicatorBox(kPage, 0).set, "a +20 fit width (not modelled) gives none");
  PutFloat(El(mt::kIndicatorLb) + ml::kElW, 0);

  PutWord(El(kGroupElem) + ml::kElHidden, 1);
  Check(mt::TabAt(kPage, 370, 74) == -1 && mt::IndicatorAt(kPage, 340, 74) == 0, "a hidden tab group (the host's +144 = 1) gives no tab and no indicator");
  PutWord(El(kGroupElem) + ml::kElHidden, 0);

  std::printf("%s mouse_cas_tabs_unit (%d failing)\n", g_fails ? "FAIL" : "PASS", g_fails);
  return g_fails ? 1 : 0;
}
