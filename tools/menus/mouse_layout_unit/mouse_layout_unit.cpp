// S111 YXSLOTS: host unit for src\mouse_layout.h SlotAt / Live over a fake guest memory (the review's ghost slot).
//
// The scene: a select screen with SIX panels (the game builds six whatever the match), each with its name-bar record, bar
// group and one picture piece (30 x 10 layout units, anchor 4). Only panels 0 and 1 had their slot handler run in the last
// frame ("drawn": their records hold the places sub_828620B8 wrote); panels 2..5 were never drawn, so their records keep the
// init's place (0, 0) and their bars are still "shown" (not hidden): four ghost boxes at the top left.
// Required: a point on a drawn slot gives that participant; a point on the ghost boxes and a point off every slot give -1
// (SlotAt takes the live set, bit p = panel p's handler ran last frame).
// `--twin`: the live set is the OLD rule (every panel that exists is live: PanelCount() == 6 -> all six). The same checks must
// FAIL then (the ghost point answers participant 2): tools\menus\mouse_layout_selftest.py requires that.
// The production headers are compiled unchanged over tools\menus\mouse_layout_unit\stubs (a plain byte buffer as guest memory).
#include <cstdio>
#include <cstring>
#include <string>

#include "mouse_layout.h"

namespace ml = wwe2k14::mouse_layout;
using rex_stub::Mem;

static int g_fails = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++g_fails;
}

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

constexpr uint32_t kBase = 0x82000000, kSize = 0x01A00000;  // up to 0x839294B4 + 4 (the layout manager pointer)
constexpr uint32_t kMgr = 0x82100000, kLayout = 0x82110000, kRecords = 0x82120000, kBarElems = 0x82130000,
                   kBarNodes = 0x82140000, kPieces = 0x82150000, kPicItem = 0x82160000, kScreen = 0x82200000,
                   kPanelBase = 0x82300000, kPanelStride = 0x10000;

static uint32_t PanelAddr(int i) { return kPanelBase + kPanelStride * uint32_t(i); }

// A record node (124 bytes) at `rec` with place (x, y) and one child array.
static void PutNode(uint32_t node, float x, float y, uint32_t children, uint32_t count) {
  PutFloat(node + ml::kNodeX, x), PutFloat(node + ml::kNodeY, y);
  PutFloat(node + ml::kNodeSx, 1), PutFloat(node + ml::kNodeSy, 1);
  PutWord(node + ml::kNodeChildren, children), PutWord(node + ml::kNodeChildCount, count);
  PutWord(node + ml::kNodeSkip, 0);
}

static void PutElement(uint32_t e, float x, float y, float w, float h, uint32_t item) {
  PutFloat(e + ml::kElX, x), PutFloat(e + ml::kElY, y);
  PutFloat(e + ml::kElSx, 1), PutFloat(e + ml::kElSy, 1);
  PutFloat(e + ml::kElW, w), PutFloat(e + ml::kElH, h);
  PutFloat(e + ml::kElOffX, 0), PutFloat(e + ml::kElOffY, 0);
  PutFloat(e + ml::kElRunSx, 1), PutFloat(e + ml::kElRunSy, 1);
  PutByte(e + ml::kElAnchor, ml::kAnchorCentre);
  PutWord(e + ml::kElItem, item), PutWord(e + ml::kElHidden, 0);
}

// Record i of the layout = the name bar of participant i; its place is where its panel's draw put it (the drawn ones).
static void BuildScene(float drawn_x[], float drawn_y[]) {
  rex_stub::Memory& m = Mem();
  m.heap.base = kBase, m.heap.size = kSize;
  m.bytes.assign(kSize, 0);
  PutWord(ml::kLayoutMgrPtr, kMgr);
  PutWord(kMgr + ml::kMgrSelectLayout, kLayout);
  PutWord(kLayout + ml::kLayRecords, kRecords), PutWord(kLayout + ml::kLayRecordCount, ml::kMaxPanels);
  PutWord(kPicItem + ml::kItemKind, ml::kKindPicture);
  for (int i = 0; i < ml::kMaxPanels; ++i) {
    const uint32_t rec = kRecords + ml::kRecordStride * uint32_t(i), bar = kBarElems + ml::kElemStride * uint32_t(i),
                   node = kBarNodes + ml::kRecordStride * uint32_t(i), piece = kPieces + ml::kElemStride * uint32_t(i);
    PutWord(ml::kBarRecordTable + 8 * uint32_t(i), uint32_t(i));          // participant i -> record i
    PutNode(rec, drawn_x[i], drawn_y[i], bar, 1);                          // (0, 0) when never drawn: the init's place
    PutElement(bar, 0, 0, 0, 0, node);                                     // the bar group element (child 0)
    PutNode(node, 0, 0, piece, 1);
    PutElement(piece, 40, 10, 30, 10, kPicItem);                           // one centred picture piece
    const uint32_t panel = PanelAddr(i);
    PutWord(kScreen + ml::kScreenPanels + 4 * uint32_t(i), panel);
    PutWord(panel + ml::kPanelScreen, kScreen), PutWord(panel + ml::kPanelLayout, kLayout);
    PutWord(panel + ml::kPanelParticipant, uint32_t(i)), PutWord(panel + ml::kPanelBarSlot, 0);
  }
}

// ---- S111 LAYOUTANCHOR: a leaf's box per anchor byte (LeafBox / EnterGroup), planted over the same fake memory.
static bool Near(const ml::Rect& r, float x0, float y0, float x1, float y1) {
  auto eq = [](float a, float b) { return a > b - 0.01f && a < b + 0.01f; };
  return r.set && eq(r.x0, x0) && eq(r.y0, y0) && eq(r.x1, x1) && eq(r.y1, y1);
}

// The header's LeafBox before LAYOUTANCHOR (anchor 4 only, no group size, no lent size). `--old-leafbox` runs the anchor
// checks through it; tools\menus\mouse_layout_selftest.py requires every "(old wrong)" check to FAIL then.
static ml::Rect OldLeafBox(const ml::Place& c, uint32_t e) {
  ml::Rect r;
  if (!c.ok || !e || ml::Byte(e + ml::kElAnchor) != ml::kAnchorCentre) return r;
  const float x = c.x + ml::Float(e + ml::kElOffX) + ml::Float(e + ml::kElX) * c.sx;
  const float y = c.y + ml::Float(e + ml::kElOffY) + ml::Float(e + ml::kElY) * c.sy;
  const float w = ml::Float(e + ml::kElW) * ml::Float(e + ml::kElSx) * ml::Float(e + ml::kElRunSx) * c.sx;
  const float h = ml::Float(e + ml::kElH) * ml::Float(e + ml::kElSy) * ml::Float(e + ml::kElRunSy) * c.sy;
  if (!(w > 0 && h > 0 && w < 2048 && h < 2048 && std::isfinite(x) && std::isfinite(y))) return r;
  const float x0 = x - w / 2, y0 = y - h / 2;
  r.x0 = x0 * ml::kLayoutToScreen, r.y0 = y0 * ml::kLayoutToScreen;
  r.x1 = (x0 + w) * ml::kLayoutToScreen, r.y1 = (y0 + h) * ml::kLayoutToScreen;
  r.set = true;
  return r;
}

// A group element at `g` (local x, y, scale s, size w x h, anchor) whose item node `node` has kind `kind` (9 or 10).
static void PutGroup(uint32_t g, uint32_t node, uint32_t kind, uint8_t anchor, float x, float y, float s, float w, float h) {
  PutElement(g, x, y, w, h, node);
  PutFloat(g + ml::kElSx, s), PutFloat(g + ml::kElSy, s);
  PutByte(g + ml::kElAnchor, anchor);
  PutNode(node, 0, 0, 0, 0);
  PutWord(node + ml::kItemKind, kind);
}

// A picture leaf at `e`: local (x, y), size w x h, anchor.
static void PutLeaf(uint32_t e, float x, float y, float w, float h, uint8_t anchor) {
  PutElement(e, x, y, w, h, kPicItem);
  PutByte(e + ml::kElAnchor, anchor);
}

static void AnchorChecks(bool old) {
  auto box = [old](const ml::Place& c, uint32_t e) { return old ? OldLeafBox(c, e) : ml::LeafBox(c, e); };
  auto tag = [](bool old_right) { return std::string(old_right ? " (old right)" : " (old wrong)"); };
  // A group of anchor 4 at (300, 200), 200 x 100, scale 0.5: its children's context is (300, 200), scale 0.5, and half its
  // size times that scale, (50, 25). Each child: local (20, 10) -> p = (310, 205); 40 x 20 -> 20 x 10. Screen = 2 x.
  PutGroup(0x82400000, 0x82410000, 9, 4, 300, 200, 0.5f, 200, 100);
  const ml::Place g4 = ml::EnterGroup(ml::Root(), 0x82400000);
  Check(g4.ok && g4.cw == 200 && g4.ch == 100 && g4.sx == 0.5f && g4.size_from == 0,
        "an anchor-4 group hands its children its size 200 x 100 and scale 0.5");
  struct Case {
    uint8_t anchor;
    float x0, y0, x1, y1;
    bool old_right;
    const char* what;
  };
  const Case cases[] = {
      {4, 600, 400, 640, 420, true, "anchor 4 in an anchor-4 group: centred on p"},
      {0, 520, 360, 560, 380, false, "anchor 0 in an anchor-4 group: p - half the group size is the top-left corner"},
      {1, 680, 360, 720, 380, false, "anchor 1 in an anchor-4 group: p + (cx, -cy) is the top-right corner"},
      {2, 520, 340, 560, 360, false, "anchor 2 in an anchor-4 group: p - half the group size is the bottom-left corner"},
      {3, 680, 340, 720, 360, false, "anchor 3 in an anchor-4 group: p + (cx, -cy) is the bottom-right corner"},
      {5, 600, 340, 640, 360, false, "anchor 5 in an anchor-4 group: p - (0, cy) is the bottom-centre point"},
      {7, 520, 360, 560, 380, false, "anchor 7 (above 5) in an anchor-4 group: as anchor 0"},
  };
  for (uint32_t k = 0; k < sizeof(cases) / sizeof(cases[0]); ++k) {
    const uint32_t e = 0x82420000 + 0x100 * k;
    PutLeaf(e, 20, 10, 40, 20, cases[k].anchor);
    Check(Near(box(g4, e), cases[k].x0, cases[k].y0, cases[k].x1, cases[k].y1), cases[k].what + tag(cases[k].old_right));
  }
  // A group of anchor 0 hands no size: an anchor-0 child's p is its top-left corner.
  PutGroup(0x82400200, 0x82410200, 9, 0, 300, 200, 0.5f, 200, 100);
  PutLeaf(0x82430000, 20, 10, 40, 20, 0);
  Check(Near(box(ml::EnterGroup(ml::Root(), 0x82400200), 0x82430000), 620, 410, 660, 430),
        "anchor 0 in an anchor-0 group: p is the top-left corner (no group size)" + tag(false));
  // A group of anchor 5 hands its width only: x moves by half of it, y not.
  PutGroup(0x82400400, 0x82410400, 9, 5, 300, 200, 0.5f, 200, 100);
  PutLeaf(0x82430200, 20, 10, 40, 20, 0);
  Check(Near(box(ml::EnterGroup(ml::Root(), 0x82400400), 0x82430200), 520, 410, 560, 430),
        "anchor 0 in an anchor-5 group: x moves by half the group width, y not" + tag(false));
  // A kind-10 group lends its size 60 x 30 to a 0-sized child (anchor 4 at local 0, 0 -> centred on (100, 100)).
  PutGroup(0x82400600, 0x82410600, 10, 4, 100, 100, 1, 60, 30);
  PutLeaf(0x82430400, 0, 0, 0, 0, 4);
  Check(Near(box(ml::EnterGroup(ml::Root(), 0x82400600), 0x82430400), 140, 170, 260, 230),
        "a 0-sized child of a kind-10 group takes the group's size" + tag(false));
  // The same 0-sized child in a kind-9 group has no size: no box.
  PutWord(0x82410600 + ml::kItemKind, 9);
  Check(!box(ml::EnterGroup(ml::Root(), 0x82400600), 0x82430400).set, "a 0-sized child of a kind-9 group has no box" + tag(true));
}

int main(int argc, char** argv) {
  const bool twin = argc > 1 && std::string(argv[1]) == "--twin";
  const bool old_leaf = argc > 1 && std::string(argv[1]) == "--old-leafbox";
  // Drawn panels 0 and 1: places (200, 100) and (400, 100) in layout units; the rest never drawn: (0, 0).
  float x[6] = {200, 400, 0, 0, 0, 0}, y[6] = {100, 100, 0, 0, 0, 0};
  BuildScene(x, y);
  const uint32_t screen = kScreen;

  std::printf("scene: %d panels exist, handler ran for panels 0 and 1%s\n", ml::PanelCount(screen), twin ? " [TWIN: old rule]" : "");
  Check(ml::PanelCount(screen) == 6, "six panels exist");
  // The live set the slot handler builds (mouse_menu.h OnSlotHandler): bit p = the panel's handler ran last frame.
  const uint32_t live = twin ? ((1u << ml::PanelCount(screen)) - 1) : 0x3u;

  const ml::Rect d0 = ml::SlotBox(ml::Panel(screen, 0)), d1 = ml::SlotBox(ml::Panel(screen, 1)),
                 g2 = ml::SlotBox(ml::Panel(screen, 2));
  Check(d0.set && d0.Contains(480, 220) && d1.set && d1.Contains(880, 220), "the drawn slots' boxes hold (480,220) and (880,220)");
  Check(g2.set && g2.Contains(80, 20), "the never-drawn panel's bar is shown at (0,0): its ghost box holds (80,20)");

  Check(ml::SlotAt(screen, live, 480, 220) == 0, "point on drawn slot 0 -> participant 0");
  Check(ml::SlotAt(screen, live, 880, 220) == 1, "point on drawn slot 1 -> participant 1");
  Check(ml::SlotAt(screen, live, 80, 20) == -1, "point on the ghost boxes at (0,0) -> -1 (no slot)");
  Check(ml::SlotAt(screen, live, 1000, 600) == -1, "point off every slot -> -1");
  Check(ml::SlotAt(screen, 0, 480, 220) == -1, "no handler ran last frame -> -1");
  Check(ml::Live(live, 0) && ml::Live(live, 1) && !ml::Live(live, 6) && !ml::Live(live, -1), "Live: bits 0 / 1 set, out of range not");

  AnchorChecks(old_leaf);

  std::printf("%s mouse_layout_unit (%d failing)\n", g_fails ? "FAIL" : "PASS", g_fails);
  return g_fails ? 1 : 0;
}
