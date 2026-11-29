// S111 MOUSECAS: host unit for src\mouse_cas_core.h (the Create a Superstar list page's mouse) over a fake guest memory.
// Scene: a settled editor host H and a list page P with 6 rows shown of its 17 bar slots; the layout holds the group element
// and 17 centre-anchored bars (screen x 120..480, y 118 + 24 k .. 142 + 24 k, CREATEINPUT's numbers; layout units are half).
// The player's file has the bars at anchor 0 (top-left, LeafBox since LAYOUTANCHOR); one such bar is checked below.
// Required: a point on row 5 gives 5; off the list gives -1; a point on a bar past the row count gives -1; the step presses the
// shortest way (wrap) and A only on a click once there; the arming conditions refuse a moving host and another page class.
// The page's words are the game's: the move's wrap word mixin+28 is a FLAG (the mixin ctor sub_823BE530 sets 1; the move sub_823BC968
// tests it for zero), the row count is P+52 (= mixin+24), the cursor mixin+20 (S111 MOUSECAS review).
// `--twin wrap`: the step ignores the move's wrap flag.  `--twin count`: every one of the 17 bars counts as shown.
// `--twin offset` (S111 FIXCAS): the record sits 70 layout units right (the rows are not where the route's points expect them).
// All must make the checks FAIL (tools\menus\mouse_cas_selftest.py requires it). Headers compiled unchanged over mouse_layout_unit's stubs.
#include <cstdio>
#include <cstring>
#include <string>

#include "mouse_cas_core.h"

namespace mc = wwe2k14::mouse_cas_core;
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

constexpr uint32_t kBase = 0x82000000, kSize = 0x00400000;
constexpr uint32_t kHost = 0x82010000, kPage = 0x82020000, kLayout = 0x82030000, kRecords = 0x82040000, kElems = 0x82050000,
                   kNode = 0x82060000, kFirstBar = 2, kGroupElem = 1;

static void PutBar(uint32_t e, float x, float y, float w, float h, uint8_t anchor = ml::kAnchorCentre) {
  if (anchor == ml::kAnchorCentre) x += w / 2, y += h / 2;  // (x, y) = the top-left corner; a centred bar's place is its centre
  PutFloat(e + ml::kElX, x), PutFloat(e + ml::kElY, y);
  PutFloat(e + ml::kElSx, 1), PutFloat(e + ml::kElSy, 1);
  PutFloat(e + ml::kElW, w), PutFloat(e + ml::kElH, h);
  PutFloat(e + ml::kElRunSx, 1), PutFloat(e + ml::kElRunSy, 1);
  PutByte(e + ml::kElAnchor, anchor);
}

static void BuildScene(int rows_shown, uint32_t wrap_flag, float record_x) {
  rex_stub::Memory& m = Mem();
  m.heap.base = kBase, m.heap.size = kSize;
  m.bytes.assign(kSize, 0);
  // the layout: one record (key 1) holding group element 1 whose item node's children are the 17 bars
  PutWord(kLayout + ml::kLayRecords, kRecords), PutWord(kLayout + ml::kLayRecordCount, 2);
  PutWord(kLayout + ml::kLayElems, kElems), PutWord(kLayout + ml::kLayElemCount, kFirstBar + mc::kMaxRows);
  PutFloat(kRecords + ml::kRecordStride + ml::kNodeSx, 1), PutFloat(kRecords + ml::kRecordStride + ml::kNodeSy, 1);
  PutFloat(kRecords + ml::kRecordStride + ml::kNodeX, record_x);  // 0 in the player's file (the record's runtime place)
  const uint32_t group = kElems + ml::kElemStride * kGroupElem;
  PutFloat(group + ml::kElSx, 1), PutFloat(group + ml::kElSy, 1), PutFloat(group + ml::kElRunSx, 1), PutFloat(group + ml::kElRunSy, 1);
  PutWord(group + ml::kElItem, kNode);
  PutFloat(kNode + ml::kNodeSx, 1), PutFloat(kNode + ml::kNodeSy, 1);
  for (int k = 0; k < mc::kMaxRows; ++k) PutBar(kElems + ml::kElemStride * uint32_t(kFirstBar + k), 60, 59 + 12.0f * float(k), 180, 12);
  // the host and its settled list page
  PutWord(kHost, mc::kHostVtable), PutWord(kHost + mc::kHState, 2), PutWord(kHost + mc::kHPage, kPage);
  PutWord(kPage, mc::kListVtable), PutWord(kPage + mc::kPState, 2);
  PutWord(kPage + mc::kPLayout, kLayout), PutWord(kPage + mc::kPRecord, 1), PutWord(kPage + mc::kPGroup, kGroupElem);
  PutWord(kPage + mc::kPBars, kFirstBar), PutWord(kPage + mc::kPRowCount, uint32_t(rows_shown));
  PutWord(kPage + mc::kPMixin + mc::kMixinWrap, wrap_flag);
  PutWord(kPage + mc::kPMixin + mc::kMixinRow, 0);  // the cursor on row 0
}

int main(int argc, char** argv) {
  const std::string twin = argc > 2 && std::string(argv[1]) == "--twin" ? argv[2] : "";
  const int shown = 6;
  BuildScene(twin == "count" ? mc::kMaxRows : shown, twin == "wrap" ? 0 : 1, twin == "offset" ? 70.0f : 0.0f);
  std::printf("scene: list page, %d rows shown of %d bars%s\n", shown, mc::kMaxRows, twin.empty() ? "" : (" [TWIN: " + twin + "]").c_str());

  // row 5's bar: screen y 118 + 24 * 5 = 238 .. 262, x 120..480
  Check(mc::RowAt(kPage, 300, 250) == 5, "a pointer on row 5 gives row 5");
  Check(mc::RowAt(kPage, 300, 130) == 0, "a pointer on row 0 gives row 0");
  Check(mc::RowAt(kPage, 100, 250) == -1, "left of the list gives none");
  Check(mc::RowAt(kPage, 300, 20) == -1, "above the list gives none");
  Check(mc::RowAt(kPage, 300, 118 + 24 * 8 + 5) == -1, "a bar past the row count (row 8 of 6) gives none");

  // the player's file has the bars at anchor 0 (top-left; LAYOUTANCHOR): with the group's zero context size the same corner
  // gives the same row
  PutBar(kElems + ml::kElemStride * uint32_t(kFirstBar + 5), 60, 59 + 12.0f * 5, 180, 12, 0);
  Check(mc::RowAt(kPage, 300, 250) == 5, "a bar at anchor 0 (the file's) gives its row");
  PutBar(kElems + ml::kElemStride * uint32_t(kFirstBar + 5), 60, 59 + 12.0f * 5, 180, 12);

  // S111 FIXCAS: the rows' own boxes are the list's left panel (run 001's route hovered and clicked x 640, right of it: nothing took them)
  const ml::Rect r0 = mc::RowBox(kPage, 0);
  Check(r0.set && r0.x0 == 120 && r0.x1 == 480 && r0.y0 == 118 && r0.y1 == 142, "row 0's bar is x 120..480, y 118..142 (the list's left panel)");
  Check(mc::RowAt(kPage, 300, 130) == 0 && mc::RowAt(kPage, 300, 154) == 1 && mc::RowAt(kPage, 300, 178) == 2,
        "the route's row points (300, 130 / 154 / 178) give rows 0 / 1 / 2");
  Check(mc::RowAt(kPage, 640, 130) == -1 && mc::RowAt(kPage, 640, 360) == -1, "x 640 (run 001's row points) is right of the list: none");
  Check(!mc::RowBox(kPage, shown).set && !mc::RowBox(kPage, -1).set, "a bar past the row count, or row -1, has no box");

  const bool wraps = twin != "wrap";
  Check(mc::RowDir(2, 5, false, shown) == mc::kDown && mc::RowDir(5, 2, false, shown) == mc::kUp, "step direction without wrap: down to a later row, up to an earlier one");
  Check(mc::RowDir(0, 5, wraps, shown) == mc::kUp, "wrapping over 6 rows the shortest way from row 0 to row 5 is UP");
  Check(mc::RowDir(5, 0, wraps, shown) == mc::kDown, "wrapping over 6 rows the shortest way from row 5 to row 0 is DOWN");
  Check(mc::RowDir(3, 3, wraps, shown) == 0, "on the row: no direction");

  bool done = false;
  // through the page's own words (the glue's reading): row 0, the wrap flag 1, 6 rows
  Check(mc::ListPressOf(kPage + mc::kPMixin, 5, false, 0, done) == mc::kUp && !done, "from the page's words (row 0, wrap flag 1, 6 rows) toward row 5: UP");
  done = false;
  Check(mc::ListPress(2, 5, true, shown, true, 0, done) == mc::kDown && !done, "a click three rows away presses DOWN, not done");
  done = false;
  Check(mc::ListPress(5, 5, true, shown, true, 0, done) == mc::kAccept && done, "a click with the cursor on the row presses A and ends");
  done = false;
  Check(mc::ListPress(5, 5, true, shown, false, 0, done) == 0 && done, "a hover with the cursor on the row presses nothing and ends");
  done = false;
  Check(mc::ListPress(2, 9, true, shown, true, 0, done) == 0 && done, "a target past the row count ends with nothing pressed");
  done = false;
  Check(mc::ListPress(2, 5, true, shown, true, mc::kMaxMoves, done) == 0 && done,
        "a target not reached after kMaxMoves moves (a move the game refuses) ends: no press fights the pad for ever");

  done = false;
  Check(mc::TabPress(0, 2, true, false, done) == mc::kRb && !done, "tab 0 to tab 2: RB");
  done = false;
  Check(mc::TabPress(3, 1, true, false, done) == mc::kLb && !done, "tab 3 to tab 1: LB");
  done = false;
  Check(mc::TabPress(0, 2, true, true, done) == 0 && !done, "a tab change still running: wait, press nothing");
  done = false;
  Check(mc::TabPress(0, 2, false, false, done) == 0 && done, "tabs off (T+936 == 0): ends with nothing pressed");
  done = false;
  Check(mc::TabPress(2, 2, true, false, done) == 0 && done, "on the tab: ends");

  Check(mc::HostIdle(kHost) && mc::ListPageOf(kHost) == kPage, "settled host: idle, its list page found");
  PutWord(kHost + mc::kHTabChange, 1);
  Check(!mc::HostIdle(kHost), "H+976 != 0 (a tab change): not idle");
  PutWord(kHost + mc::kHTabChange, 0), PutWord(kHost + mc::kHTransition, 2);
  Check(!mc::HostIdle(kHost), "H+984 != 0 (a page transition): not idle");
  PutWord(kHost + mc::kHTransition, 0), PutWord(kPage, 0x821BBBA0);
  Check(mc::ListPageOf(kHost) == 0, "another page class (the item page): no list page");
  PutWord(kPage, mc::kListVtable), PutWord(kPage + mc::kPState, 1);
  Check(mc::ListPageOf(kHost) == 0, "a list page not yet settled (P+16 != 2): none");

  std::printf("%s mouse_cas_unit (%d failing)\n", g_fails ? "FAIL" : "PASS", g_fails);
  return g_fails ? 1 : 0;
}
