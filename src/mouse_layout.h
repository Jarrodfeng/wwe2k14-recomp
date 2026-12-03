// wwe2k14 - S111 MOUSEGRID: where an element of the SELECT SUPERSTAR screen's YXMLBIN layout is on the screen (the portrait
// grid's cells, its tab row, the player slots), computed with the game's own draw arithmetic from the numbers the game
// keeps. docs\systems\select_screen.md section 10; docs\formats\select_layout.md.
//
// A YXMLBIN layout X keeps 192-byte elements at [X+8] (count [X+24]; the getter sub_823BF6B8) and 124-byte record nodes at
// [X+4] (count [X+20]; sub_823BF640: by the id word +0 when [X+40] != 0, else by index). The draw keeps NO screen position
// per element: the layout update sub_823C6668 starts a draw context at 0 with scale 1 and enters a record node; entering a
// node (sub_823BEE70, skipped when node +104 != 0) adds its +80 / +84, multiplies the scale by +92 / +96 and visits its
// children (+100, count +76, 192 bytes each); a group element (sub_823C54C8 +1F4..+300) adds its runtime offset +120 /
// +124 and its local position +4 / +8 times the scale, multiplies the scale by +12 x +132 / +16 x +136 and enters its
// item node (+140); the dispatch's kind table sends kinds 9 / 10 to that group path and kinds 3 / 4 to the picture draw
// sub_823C0740. A picture's place is the same sum (sub_823C0740 +4FC..+508) and its size +20 / +24 times +12 x +132 /
// +16 x +136 and the context's scale (+490 / +498). Its anchor byte (+52) then moves the place by half the CONTEXT's
// size (the size a group of anchor 4 / 5 hands its children: EnterGroup) and picks which point of the box the place is
// (LeafBox; S111 LAYOUTANCHOR). Layout units are 640 x 360; the 1280 x 720 screen is twice that: the global 2D transform
// [0x8392DD80] is scale 2, offset 0 on an HD screen (sub_827EC000; the SmartMenu frame sub_82840508 sets it before its
// menu draw). The SD branch of sub_827EC000 (scale 1.11 / 1.22) is not modelled.
//
// The select screen ([panel + 264] of each panel, [W + 220] of a grid widget) has up to 6 panels at [screen + 44 + 4 i];
// its layout is [[0x839294B4] + 12] = [panel + 268] (MnLayHD p13/7000).
//   - Grid cells: the elements the game puts each player's grid cursor on (sub_8282C320 copies the cell element's x / y
//     into the cursor element's runtime offset): rows 0-3 = element [0x820374A4 + 4 row] + column for the columns
//     [0x820374B8 + 8 row] .. [+4] (sub_82828E40); the tab row 4 = the tab pictures for columns 0 / 3 / 17 / 20
//     (sub_82828D30's ranges -> sub_8282C320's elements); drawn under record 125 (DrawFacePanel: sub_82831618), in its
//     child group whose node holds them.
//   - Slots: each frame the panel's draw sub_828620B8 writes the panel's place (its dummy element [panel + 296]'s x / y,
//     plus the panel floats when its participant is paired) into +80 / +84 of the panel's record [0x82038480 + 8 x
//     participant] (sub_823BF9E8) and draws it: the slot's box = the shown picture pieces of every shown child of that
//     record's group (S114 SELECT2: the slot step shows the plate and the controller icon; the name bar only once done).
// Reads only (each word page-checked); the one state is the select screen seen last (set on the game thread).
#pragma once

#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "guest_read.h"  // GuestWordReadableFast
#include "mouse_hit.h"   // Rect, Word, Float (the one page-checked guest read of the mouse layers)

namespace wwe2k14::mouse_layout {

using mouse_hit::Float;
using mouse_hit::Rect;
using mouse_hit::Word;

// The layout object (sub_823BF6B8, sub_823BF640).
constexpr uint32_t kLayRecords = 4, kLayElems = 8, kLayRecordCount = 20, kLayElemCount = 24, kLayById = 40, kLayRemap = 48;
constexpr uint32_t kRecordStride = 124, kElemStride = 192;
// An element (sub_823C54C8) and a record node (sub_823BEE70).
constexpr uint32_t kElX = 4, kElY = 8, kElSx = 12, kElSy = 16, kElW = 20, kElH = 24, kElAnchor = 52, kElOffX = 120,
                   kElOffY = 124, kElRunSx = 132, kElRunSy = 136, kElItem = 140, kElHidden = 144, kItemKind = 4;
constexpr uint32_t kNodeChildCount = 76, kNodeX = 80, kNodeY = 84, kNodeSx = 92, kNodeSy = 96, kNodeChildren = 100,
                   kNodeSkip = 104;
constexpr uint32_t kKindPicture = 3, kKindPicture2 = 4;  // both drawn by sub_823C0740 (sub_823C54C8's kind table)
constexpr uint32_t kKindGroupSized = 10;  // a group (kinds 9 / 10) whose item is kind 10 lends its size (sub_823C54C8 +1E4)
constexpr uint8_t kAnchorCentre = 4, kAnchorBottomCentre = 5;
constexpr float kLayoutToScreen = 2.0f;
constexpr int32_t kMaxChildren = 256;
// The select screen.
constexpr uint32_t kLayoutMgrPtr = 0x839294B4, kMgrSelectLayout = 12;
constexpr uint32_t kScreenPanels = 44, kPanelScreen = 264, kPanelLayout = 268, kPanelParticipant = 276,
                   kPanelBarSlot = 37020;
constexpr uint32_t kBarRecordTable = 0x82038480;  // {record, group} per participant, 8 bytes (sub_828620B8 +D8)
constexpr int kMaxPanels = 6;
constexpr int32_t kFacePanelRecord = 125;  // DrawFacePanel (sub_82831618: sub_823C6668 r4 = 125)
constexpr uint32_t kCellBaseTable = 0x820374A4, kCellColumnTable = 0x820374B8;  // sub_82828E40
constexpr int kCellRows = 4, kCellMaxColumn = 22, kTabRow = 4;
struct TabCell {
  int column;
  int32_t element;
};
constexpr TabCell kTabCells[] = {{0, 694}, {3, 695}, {17, 696}, {20, 698}};  // sub_8282C320 +F4..+140, sub_82828D30

// The draw context's translation and scale (layout units), the size its group hands its children (ctx +224 / +228) and
// the group that lends its size to 0-sized children (ctx +260). The first five members keep their order (Place{x, y, sx,
// sy, ok}).
struct Place {
  float x = 0, y = 0, sx = 1, sy = 1;
  bool ok = false;
  float cw = 0, ch = 0;
  uint32_t size_from = 0;
};
inline Place Root() { return Place{0, 0, 1, 1, true}; }

inline uint8_t Byte(uint32_t a) {
  if (!a || !GuestWordReadableFast(a & ~3u)) return 0;
  return *REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(a);
}

// Element i of layout X (sub_823BF6B8), 0 when out of range.
inline uint32_t Element(uint32_t X, int32_t i) {
  const uint32_t arr = X ? Word(X + kLayElems) : 0;
  if (!arr || (Word(X + kLayById) && Word(X + kLayRemap))) return 0;  // (the getter's id remap, sub_82411690: not modelled)
  return i >= 0 && i < int32_t(Word(X + kLayElemCount)) ? arr + kElemStride * uint32_t(i) : 0;
}

// Record node `key` of layout X (sub_823BF640), 0 when none.
inline uint32_t Record(uint32_t X, int32_t key) {
  const uint32_t arr = X ? Word(X + kLayRecords) : 0;
  if (!arr) return 0;
  const int32_t n = int32_t(Word(X + kLayRecordCount));
  if (Word(X + kLayById)) {
    for (int32_t k = 0; k < n && k < 4096; ++k)
      if (int32_t(Word(arr + kRecordStride * uint32_t(k))) == key) return arr + kRecordStride * uint32_t(k);
    return 0;
  }
  return key >= 0 && key < n ? arr + kRecordStride * uint32_t(key) : 0;
}

// Entering a record node (sub_823BEE70): not drawn when +104 is set.
inline Place EnterNode(Place c, uint32_t node) {
  if (!c.ok || !node || Word(node + kNodeSkip)) return Place{};
  c.x += Float(node + kNodeX), c.y += Float(node + kNodeY);
  c.sx *= Float(node + kNodeSx), c.sy *= Float(node + kNodeSy);
  return c;
}

// A group element's draw (sub_823C54C8 +180..+354), then its item node. It moves the context by its runtime offset and
// its local position times the context scale (its own anchor never moves it), hands its children a context size (0, 0;
// anchor 4: its +20 / +24; anchor 5: its +20 only), multiplies the scale by +12 x +132 / +16 x +136 and, when its item is
// kind 10, lends its size to its 0-sized children. (The game sets that lender to 0 when any group's draw ends, so a leaf
// drawn after a nested group loses it: not modelled.)
inline Place EnterGroup(Place c, uint32_t e) {
  if (!c.ok || !e) return Place{};
  const uint8_t anchor = Byte(e + kElAnchor);
  const uint32_t item = Word(e + kElItem);
  c.x += Float(e + kElOffX) + Float(e + kElX) * c.sx;
  c.y += Float(e + kElOffY) + Float(e + kElY) * c.sy;
  c.cw = anchor == kAnchorCentre || anchor == kAnchorBottomCentre ? Float(e + kElW) : 0;
  c.ch = anchor == kAnchorCentre ? Float(e + kElH) : 0;
  if (item && Word(item + kItemKind) == kKindGroupSized) c.size_from = e;
  c.sx *= Float(e + kElSx) * Float(e + kElRunSx);
  c.sy *= Float(e + kElSy) * Float(e + kElRunSy);
  return EnterNode(c, item);
}

// A drawn leaf's box in the 1280 x 720 screen: the picture draw sub_823C0740 (kinds 3 / 4) and the sprite draw
// sub_823C03C0 (kind 2) do the same arithmetic. p = the place (context + runtime offset + local position x the context
// scale); w / h = the size +20 / +24 (a 0 takes the lender's, EnterGroup) times +12 x +132 / +16 x +136 and the context
// scale; c = half the context size times the context scale. By the anchor byte +52 (sub_823C0740's anchor switch, then
// the sprite position slot it calls; the drawn corners sub_82BCA190):
//   4: centred on p (slot +20; the pivot +64 / +68 is 0.5, sub_82BC9B30)
//   0 and 6..255: p - c is the top-left corner (slot +64)
//   1: p + (c.x, -c.y) is the top-right corner (slot +72)
//   2: p - c is the bottom-left corner (slot +88)
//   3: p + (c.x, -c.y) is the bottom-right corner (slot +96)
//   5: p - (0, c.y) is the bottom-centre point (slot +80)
// The flip bits move p by the box size and turn the quad half a turn about p, so the box stays; the z turn (+28) is not
// in the box. Not set: no element, a degenerate size, or a 0 size with no lender (the texture's own size is not read).
inline Rect LeafBox(const Place& c, uint32_t e) {
  Rect r;
  if (!c.ok || !e) return r;
  const float x = c.x + Float(e + kElOffX) + Float(e + kElX) * c.sx;
  const float y = c.y + Float(e + kElOffY) + Float(e + kElY) * c.sy;
  float w0 = Float(e + kElW), h0 = Float(e + kElH);
  if (c.size_from && w0 == 0) w0 = Float(c.size_from + kElW);
  if (c.size_from && h0 == 0) h0 = Float(c.size_from + kElH);
  const float w = w0 * Float(e + kElSx) * Float(e + kElRunSx) * c.sx;
  const float h = h0 * Float(e + kElSy) * Float(e + kElRunSy) * c.sy;
  if (!(w > 0 && h > 0 && w < 2048 && h < 2048 && std::isfinite(x) && std::isfinite(y))) return r;
  const float cx = c.cw * c.sx * 0.5f, cy = c.ch * c.sy * 0.5f;
  float x0 = x - cx, y0 = y - cy;  // anchors 0 and 6..255: the top-left corner
  switch (Byte(e + kElAnchor)) {
    case 4: x0 = x - w / 2, y0 = y - h / 2; break;
    case 1: x0 = x + cx - w; break;
    case 2: y0 = y - cy - h; break;
    case 3: x0 = x + cx - w, y0 = y - cy - h; break;
    case 5: x0 = x - w / 2, y0 = y - cy - h; break;
    default: break;
  }
  r.x0 = x0 * kLayoutToScreen, r.y0 = y0 * kLayoutToScreen;
  r.x1 = (x0 + w) * kLayoutToScreen, r.y1 = (y0 + h) * kLayoutToScreen;
  r.set = true;
  return r;
}

// The place of leaf e's box centre at runtime offset 0 (layout units): LeafBox's centre less the offset +120 / +124. The draw adds
// the offset unscaled to the place, so the centre moves one for one with it whatever the anchor (S111 FIXCOLOUR review: the colour
// square's circle is an anchor-0 flat rectangle; the same rule as the drawn box, src\mouse_colour_field.h OriginFromDrawn).
inline bool LeafOrigin(const Place& c, uint32_t e, float& ox, float& oy) {
  const Rect r = LeafBox(c, e);
  if (!r.set) return false;
  ox = (r.x0 + r.x1) * 0.5f / kLayoutToScreen - Float(e + kElOffX);
  oy = (r.y0 + r.y1) * 0.5f / kLayoutToScreen - Float(e + kElOffY);
  return std::isfinite(ox) && std::isfinite(oy);
}

// S114 WM30LIST review: the layout scissor. A drawn kind-12 element (sub_823C54C8's kind table, +E0..+128) whose item id [item + 0] is
// 12001 turns the scissor off (sub_823C8CE8); any other turns it on at the element's own rect (sub_823BEFD0: the place + runtime
// offset + local position x the context scale; the size +20 / +24 (a 0 takes the lender's, one <= 0 is 1) x +12 x +132 / +16 x +136
// x the scale; it never reads the context's size). It is one state of the 2D draw ([0x836F3AAC]), so it holds for every element
// drawn after it until the next kind-12 element. Only the anchors sub_823BEFD0's anchor switch skips are modelled (0 and 6..255: the
// place is the top-left corner); a scissor of anchor 1..5 clips nothing here (the box as before).
constexpr uint32_t kKindScissor = 12, kScissorOffId = 12001;
struct Clip {
  bool on = false;
  Rect r;  // not set while `on`: a scissor not modelled, no clip
};
inline Rect ScissorRect(const Place& c, uint32_t el) {
  Rect r;
  const uint8_t anchor = Byte(el + kElAnchor);
  if (anchor >= 1 && anchor <= 5) return r;
  float w0 = Float(el + kElW), h0 = Float(el + kElH);
  if (c.size_from && w0 == 0) w0 = Float(c.size_from + kElW);
  if (c.size_from && h0 == 0) h0 = Float(c.size_from + kElH);
  if (!(w0 > 0)) w0 = 1;
  if (!(h0 > 0)) h0 = 1;
  const float w = w0 * Float(el + kElSx) * Float(el + kElRunSx) * c.sx, h = h0 * Float(el + kElSy) * Float(el + kElRunSy) * c.sy;
  const float x0 = c.x + Float(el + kElOffX) + Float(el + kElX) * c.sx, y0 = c.y + Float(el + kElOffY) + Float(el + kElY) * c.sy;
  if (!(w > 0 && h > 0 && std::isfinite(w) && std::isfinite(h) && std::isfinite(x0) && std::isfinite(y0))) return r;
  r.x0 = x0 * kLayoutToScreen, r.y0 = y0 * kLayoutToScreen;
  r.x1 = (x0 + w) * kLayoutToScreen, r.y1 = (y0 + h) * kLayoutToScreen;
  r.set = true;
  return r;
}

// S114 PLACEBOX: the place element e is drawn from below the entered node `node` (c = the place after entering it): one of its
// children, or below a child GROUP (item kind 9 / 10: the element draw's group case, sub_823C54C8's kind table) entered as the draw
// enters it (EnterGroup), at most kPlaceDepth groups down. A group with +144 set is not drawn (sub_823C54C8 +14..+24), so nothing
// below it has a place; e's own +144 is not read (the place the layout gives e, drawn or not). An item node shared by several group
// elements gives the first in child order. Not ok when e is nowhere below. S114 WM30LIST review: the children are walked in draw
// order, so `clip` ends as the scissor the draw has on when it reaches e (every drawn kind-12 element before it, nested ones too).
constexpr int kPlaceDepth = 4;
constexpr uint32_t kKindGroup = 9;  // kinds 9 / 10 take the group path of sub_823C54C8 (jump table 0x823C5534)
inline Place PlaceBelow(const Place& c, uint32_t node, uint32_t e, Clip& clip, int depth = 0) {
  const uint32_t kids = node ? Word(node + kNodeChildren) : 0;
  const int32_t n = node ? int32_t(Word(node + kNodeChildCount)) : 0;
  if (!c.ok || !kids || !e || n <= 0 || n > kMaxChildren) return Place{};
  for (int32_t j = 0; j < n; ++j) {
    const uint32_t g = kids + kElemStride * uint32_t(j);
    if (g == e) return c;
    if (Word(g + kElHidden)) continue;  // not drawn: no scissor change, nothing below it drawn
    const uint32_t item = Word(g + kElItem), kind = item ? Word(item + kItemKind) : 0;
    if (kind == kKindScissor) {
      clip = Word(item) == kScissorOffId ? Clip{} : Clip{true, ScissorRect(c, g)};
      continue;
    }
    if ((kind != kKindGroup && kind != kKindGroupSized) || depth >= kPlaceDepth) continue;
    const Place p = PlaceBelow(EnterGroup(c, g), item, e, clip, depth + 1);
    if (p.ok) return p;
  }
  return Place{};
}
inline Place PlaceBelow(const Place& c, uint32_t node, uint32_t e, int depth = 0) {
  Clip clip;
  return PlaceBelow(c, node, e, clip, depth);
}
// S114 PLACEBOX: the 1280 x 720 box the layout X places element INDEX i in under record node `key` (the record a page's draw
// enters: the CAS pages' sub_833B3E60 -> sub_823C6668 with [page + 448]), as mouse_cas_core::RowBox places the CAS list bars. Not
// set when the record is skipped, i is not below it or its size is 0 (a text element). S114 WM30LIST review: cut to the scissor the
// draw has on at e (the scissor taken as off when the record is entered); a box wholly outside it is not set (nothing is seen there:
// the 30 Years era cards past the strip's window, #506 ScissorSet|_icon).
inline Rect PlacedBox(uint32_t X, int32_t key, int32_t i) {
  const uint32_t rec = Record(X, key), e = Element(X, i);
  if (!rec || !e) return Rect{};
  Clip clip;
  Rect b = LeafBox(PlaceBelow(EnterNode(Root(), rec), rec, e, clip), e);
  if (!b.set || !clip.on || !clip.r.set) return b;
  b.x0 = std::max(b.x0, clip.r.x0), b.y0 = std::max(b.y0, clip.r.y0);
  b.x1 = std::min(b.x1, clip.r.x1), b.y1 = std::min(b.y1, clip.r.y1);
  return b.x1 > b.x0 && b.y1 > b.y0 ? b : Rect{};
}

// ---- The select screen.
inline std::atomic<uint32_t> g_select_screen{0};
inline void NoteSelectScreen(uint32_t screen) {
  if (screen) g_select_screen.store(screen, std::memory_order_relaxed);
}
inline uint32_t SelectScreen() { return g_select_screen.load(std::memory_order_relaxed); }
inline uint32_t SelectLayout() {
  const uint32_t mgr = Word(kLayoutMgrPtr);
  return mgr ? Word(mgr + kMgrSelectLayout) : 0;
}
inline uint32_t Panel(uint32_t screen, int i) {
  return screen && i >= 0 && i < kMaxPanels ? Word(screen + kScreenPanels + 4 * uint32_t(i)) : 0;
}
// The screen builds its panels once, six of them (one in the list mode: sub_82830190 +5F8..+680), whatever the match:
// a panel that exists is not a slot on screen (the slot handler's live set is, mouse_menu.h OnSlotHandler).
inline int PanelCount(uint32_t screen) {
  int n = 0;
  for (int i = 0; i < kMaxPanels; ++i) n += Panel(screen, i) != 0;
  return n;
}
// The panel of participant p on the screen, 0 when none.
inline uint32_t PanelOf(uint32_t screen, int participant) {
  for (int i = 0; i < kMaxPanels; ++i)
    if (const uint32_t panel = Panel(screen, i); panel && int(Word(panel + kPanelParticipant)) == participant) return panel;
  return 0;
}
// `panel` is one of its own screen's panels (the slot handler's r3 checked before it is believed).
inline bool IsPanel(uint32_t panel) {
  const uint32_t screen = panel ? Word(panel + kPanelScreen) : 0;
  return screen && PanelOf(screen, int(Word(panel + kPanelParticipant))) == panel;
}

// ---- The portrait grid.
// The layout element of grid cell (column, row) (sub_82828E40; row 4 = the tab pictures), -1 when none.
inline int32_t CellElement(int column, int row) {
  if (row == kTabRow) {
    for (const TabCell& t : kTabCells)
      if (t.column == column) return t.element;
    return -1;
  }
  if (row < 0 || row >= kCellRows || column < 0 || column > kCellMaxColumn) return -1;
  const int32_t base = int32_t(Word(kCellBaseTable + 4 * uint32_t(row)));
  const int32_t lo = int32_t(Word(kCellColumnTable + 8 * uint32_t(row)));
  const int32_t hi = int32_t(Word(kCellColumnTable + 8 * uint32_t(row) + 4));
  return base >= 0 && column >= lo && column <= hi ? base + column : -1;
}

// The place inside the child group of `node` whose own node holds element e (entered from c), not ok when none.
inline Place GroupHolding(const Place& c, uint32_t node, uint32_t e) {
  const uint32_t kids = Word(node + kNodeChildren);
  const int32_t n = int32_t(Word(node + kNodeChildCount));
  for (int32_t j = 0; c.ok && kids && e && j < n && j < kMaxChildren; ++j) {
    const uint32_t g = kids + kElemStride * uint32_t(j), item = Word(g + kElItem);
    const uint32_t first = item ? Word(item + kNodeChildren) : 0;
    const int32_t m = item ? int32_t(Word(item + kNodeChildCount)) : 0;
    if (first && m > 0 && e >= first && e < first + kElemStride * uint32_t(m)) return EnterGroup(c, g);
  }
  return Place{};
}

// UI thread: the grid cell (or tab) under the 1280 x 720 point, or false.
inline bool SelectCellAt(float ux, float uy, int& column, int& row) {
  const uint32_t X = SelectLayout(), rec = Record(X, kFacePanelRecord);
  const Place face = EnterNode(Root(), rec);
  const Place cells = GroupHolding(face, rec, Element(X, CellElement(1, 0)));
  if (!cells.ok) return false;
  for (int r = 0; r <= kTabRow; ++r)
    for (int c = 0; c <= kCellMaxColumn; ++c)
      if (LeafBox(cells, Element(X, CellElement(c, r))).Contains(ux, uy)) {
        column = c, row = r;
        return true;
      }
  return false;
}

// ---- The player slots.
// The panel's slot box: the shown picture pieces of every shown child of the panel's group, placed where the panel's draw put
// the group's record. The record's children ARE the panel's group (the layout init sub_823C4D60 +180..+1BC sets record +100 /
// +76 to group [record + 8]'s first element / count; records 119 + k own groups 33 + k, CharSet_00L .. CharSet_13R).
// S114 SELECT2: every frame the panel's state step sub_82861D50 hides all the group's children (+68..+74) and un-hides its
// state's own: the plate SS_status (child [panel + 37012], +F0..+FC), in the slot step (state 0) the controller icon (child
// [panel + 37016], sub_82856E58 +44..+54), and the name bar (child [panel + 37020], sub_82861BE0) only in the done states
// 22..24. S111 MOUSEGRID took the name bar alone, hidden for the whole slot step: no slot box, so no slot click or hover.
inline Rect SlotBox(uint32_t panel) {
  Rect box;
  const uint32_t X = panel ? Word(panel + kPanelLayout) : 0;
  const int32_t p = int32_t(Word(panel + kPanelParticipant));
  if (!X || p < 0 || p >= kMaxPanels) return box;
  const uint32_t rec = Record(X, int32_t(Word(kBarRecordTable + 8 * uint32_t(p))));
  const Place c = EnterNode(Root(), rec);
  const uint32_t kids = rec ? Word(rec + kNodeChildren) : 0;
  const int32_t n = rec ? int32_t(Word(rec + kNodeChildCount)) : 0;
  for (int32_t k = 0; c.ok && kids && k < n && k < kMaxChildren; ++k) {
    const uint32_t child = kids + kElemStride * uint32_t(k);
    if (Word(child + kElHidden)) continue;  // (not drawn in the panel's state)
    const Place b = EnterGroup(c, child);
    const uint32_t node = Word(child + kElItem), parts = node ? Word(node + kNodeChildren) : 0;
    const int32_t m = node ? int32_t(Word(node + kNodeChildCount)) : 0;
    for (int32_t j = 0; b.ok && parts && j < m && j < kMaxChildren; ++j) {
      const uint32_t e = parts + kElemStride * uint32_t(j), kind = Word(Word(e + kElItem) + kItemKind);
      if ((kind == kKindPicture || kind == kKindPicture2) && !Word(e + kElHidden)) box.Add(LeafBox(b, e));
    }
  }
  return box;
}
// Participant p is in `live` (bit p: the panels whose slot handler ran in the last frame).
inline bool Live(uint32_t live, int p) { return p >= 0 && p < kMaxPanels && ((live >> p) & 1u); }
// S114 SEATCLICK: the live set a new frame starts from (src\mouse_menu.h OnSlotHandler, at the frame's first panel):
// `last_set` = the panels whose slot handler ran in frame `last_frame` (the handler's previous frame). It is kept when that
// frame is at most kLiveKeepFrames back, whatever the wall time between them: a stall of the game thread (run 008: a 475 ms
// hitch) is not a new screen. The SLOTRACE rule zeroed the set after 150 ms without a handler call, which left one frame in
// which every plate missed, and a click on a plate then was dropped. The set is dropped (0) when the handler has not run for
// longer (another visit of the screen, whose panels may differ) or never ran.
constexpr uint64_t kLiveKeepFrames = 8;
inline uint32_t NextLive(uint64_t frame, uint64_t last_frame, uint32_t last_set) {
  return last_frame != 0 && frame > last_frame && frame - last_frame <= kLiveKeepFrames ? last_set : 0u;
}

// S114 SLOTRACE: the slot boxes the UI thread hit-tests are the GAME thread's copy, never the live hide flags. Every frame the
// panel's state step sub_82861D50 hides ALL its group's children (+68..+74) before it un-hides its state's own (the plate +F0..+FC,
// the controller icon in the slot handler sub_82856E58 +44..+54): a UI-thread SlotBox read inside that window found no box, and
// with the SELECT2 grace (mouse_slot_graph SlotClickTarget) a click on ANOTHER slot became the seated slot's A. The game thread
// publishes each panel's box right after its slot handler returns (src\mouse_menu.h OnSlotHandler: sub_82861D50's pass for that
// panel is done, case 0 returns straight after the handler), one 64-bit word per participant (whole pixels: x0 / y0 floored,
// x1 / y1 ceiled, int16 each; 0 = no box), so a reader never sees half a box.
inline std::atomic<uint64_t> g_slot_boxes[kMaxPanels] = {};
inline uint64_t PackSlotBox(const Rect& r) {
  if (!r.set || !std::isfinite(r.x0) || !std::isfinite(r.y0) || !std::isfinite(r.x1) || !std::isfinite(r.y1)) return 0;
  const auto px = [](float v) { return int32_t(std::clamp(v, -32768.0f, 32767.0f)); };
  const int32_t x0 = px(std::floor(r.x0)), y0 = px(std::floor(r.y0)), x1 = px(std::ceil(r.x1)), y1 = px(std::ceil(r.y1));
  if (x1 <= x0 || y1 <= y0) return 0;
  return uint64_t(uint16_t(x0)) | uint64_t(uint16_t(y0)) << 16 | uint64_t(uint16_t(x1)) << 32 | uint64_t(uint16_t(y1)) << 48;
}
inline Rect UnpackSlotBox(uint64_t v) {
  Rect r;
  if (!v) return r;
  r.x0 = float(int16_t(uint16_t(v))), r.y0 = float(int16_t(uint16_t(v >> 16)));
  r.x1 = float(int16_t(uint16_t(v >> 32))), r.y1 = float(int16_t(uint16_t(v >> 48)));
  r.set = r.x1 > r.x0 && r.y1 > r.y0;
  return r;
}
// Game thread, after the panel's slot handler: publish its box (the participant [panel + 276]).
inline void PublishSlotBox(uint32_t panel) {
  const int32_t p = panel ? int32_t(Word(panel + kPanelParticipant)) : -1;
  if (p >= 0 && p < kMaxPanels) g_slot_boxes[p].store(PackSlotBox(SlotBox(panel)), std::memory_order_release);
}
// Participant p's published box (any thread).
inline Rect PublishedSlotBox(int p) {
  return p >= 0 && p < kMaxPanels ? UnpackSlotBox(g_slot_boxes[p].load(std::memory_order_acquire)) : Rect{};
}
// UI thread: the live participant whose published slot box holds the 1280 x 720 point, or -1 (a panel that is not live keeps
// its last box: `live` filters it).
inline int PublishedSlotAt(uint32_t live, float ux, float uy) {
  for (int p = 0; p < kMaxPanels; ++p)
    if (Live(live, p) && PublishedSlotBox(p).Contains(ux, uy)) return p;
  return -1;
}

}  // namespace wwe2k14::mouse_layout
