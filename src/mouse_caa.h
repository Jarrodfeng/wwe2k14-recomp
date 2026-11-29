// wwe2k14 - S111 MOUSECAA: click + hover-select for Create-an-Arena's part / layer list and its stage picker.
// docs\research\s111\CREATEINARENA.md (the probe note; the live doc is written when the hooks land).
//
// Both screens take their presses through the shared input mixin at S+140 (S = the screen object), NOT the SmartMenu list:
//   - part / layer list (unit 25722, mixin vt 0x821B8078): the post-move step (slot 24 sub_8337EA80 -> sub_8337DBC8) reads the
//     press word, steps the ABSOLUTE item S+2212 by one item it can land on (Landable below: in mode 0 the header rows and the
//     categories' layer rows are stepped over, in mode 1 the cursor goes round its category's layers), then re-derives the
//     scroll S+2236 and the shown row S+160 (sub_8337E6B8: the cursor rides row 10). Modes S+2216 = 0 (parts) / 1 (layers).
//     Row k (0..17) = layerbox L(k+2) (element 882 + k, frame 667 + 5k; the indented M row 902 + k, frame 767 + 5k) of record
//     204 > Layer_system 1103 > Layer_set 932 in layout [S+32].
//   - stage picker (unit 25763, mixin vt 0x821B8950): selection row S+160, column S+176, counts S+164 / S+180; category
//     S+360 = 0 is record 216, 5 columns x 4 rows of tiles = elements 139 + 5 r + c; a move between rows inside the shown
//     window does not page (sub_8338C640), so the shown row is the target row.
// The mouse is one press STEP armed on the mixin (src\mouse_press.h Arm): UP / DOWN (/ LEFT / RIGHT) until the game's own
// selection is on the target, then the accept on a click. A hover fixes the target ITEM (list) or (row, column) (tiles) once;
// only a move onto ANOTHER row / tile re-targets (ArmT), so neither a still pointer nor a small move inside the row chases the
// scrolling list. Only an item the game's step can land on is a target; the walk still stops when it passes the target
// (the direction flips), when a press moves nothing, or when a press sends the item the other way (the game's wrap).
// Only a mixin that has the input is the live screen (NoteTickT: the tick's gates), so a gated screen below another takes
// no click. Not covered: the venue / crowd / screen categories (records 217 / 220 / 218: tile elements not read) and the
// tab-6 variant (vt 0x821B8A90). The item count is not read (sub_8337D538 derives it): rows are tested by their kind word
// and the item cap 76 (sub_8337DBC8 resets past it); rows past the built list keep kind 255 (sub_8337CD28) and are no target.
// The decisions are pure (templates over a word reader and box callbacks: tools\input_scripts\mouse_caa_unit.cpp, which
// defines MOUSE_CAA_PURE); the guest part at the end binds them to the game's memory and layout.
#pragma once

#include <atomic>
#include <cstdint>

namespace wwe2k14::mouse_caa {

constexpr uint32_t kListVtable = 0x821B8078, kPickVtable = 0x821B8950;
constexpr uint32_t kMixinInScreen = 140;  // S + 140 = the mixin
// The mixin's input gates (sub_823BD358): +216 == 2 (0 = no input, 1 = the page's first tick) and its focus level +212 at
// least the global [0x836F3AA4] (a signed compare); only past them does the tick fill and dispatch the presses.
constexpr uint32_t kMxInput = 216, kMxFocus = 212, kFocusLevelGlobal = 0x836F3AA4;
// Offsets from the mixin (screen offset - 140).
constexpr uint32_t kPressUp = 0x1, kPressDown = 0x2, kPressLeft = 0x4, kPressRight = 0x8, kPressAccept = 0x10;
// Screen offsets.
constexpr uint32_t kScLayout = 32, kScRow = 160, kScRows = 164, kScCol = 176, kScCols = 180, kScCategory = 360,
                   kScItem = 2212, kScMode = 2216, kScScroll = 2236, kScKinds = 360, kKindStride = 24;
constexpr int kListRows = 18, kMaxItem = 76, kTileRowsMax = 4, kTileColsMax = 5;
constexpr int32_t kListRecord = 204, kListSystem = 1103, kListSet = 932, kListBoxL = 882, kListBoxM = 902,
                  kListFrameL = 667, kListFrameM = 767, kListFrameStride = 5;
constexpr int32_t kTileRecord = 216, kTileFirst = 139;
constexpr uint64_t kLiveFrames = 10;  // the mixin's tick was seen within this many guest frames
constexpr uint64_t kClickFrames = 90;  // a click waits at most this long (mouse_press kExpireFrames)
constexpr int kMaxSteps = 90;

enum class Kind : uint32_t { kNone = 0, kList = 1, kTiles = 2 };

struct Hit {
  Kind kind = Kind::kNone;
  int item = 0;           // list: the absolute item
  int row = 0, col = 0;   // tiles
  int at = -1;            // the screen place: list row k, or tile row x 5 + column (a move inside it arms nothing)
};

// The one state: the live screen (game thread) and the armed target (UI thread sets it, the step reads it).
struct State {
  std::atomic<uint32_t> mixin{0};
  std::atomic<uint32_t> kind{0};
  std::atomic<uint64_t> seen{0};
  std::atomic<int32_t> a{0}, b{0};  // target: item (list) / row, column (tiles)
  std::atomic<bool> click{false};
  std::atomic<uint64_t> click_frame{0};
  // the step's own memory of the walk
  std::atomic<int32_t> last_a{-1}, last_b{-1}, dir{0}, steps{0};
  std::atomic<bool> pressed{false};
  std::atomic<int32_t> hover{-1};  // the screen place the last move / click aimed (UI thread)
};
inline State& G() {
  static State s;
  return s;
}

inline void ResetWalk(State& s) {
  s.last_a = -1, s.last_b = -1, s.dir = 0, s.steps = 0, s.pressed = false;
}

// The wheel's notches still to press after a wheel of `detents` (src\mouse_caa_wheel.h): what an earlier wheel left counts only while
// that wheel's step is still the armed action; once a hover / click replaced it (mouse_press holds one action) or it expired, the rest
// is dropped, so a notch is one press of the wheel turned now, never a burst of an old wheel's leftovers.
inline int32_t WheelAfter(int32_t left, bool wheel_armed, int detents) { return (wheel_armed ? left : 0) + int32_t(detents); }

// Game thread: the tick of `mixin` (frame = the guest frame). Keeps the live part-list / picker screen.
template <class Rd>
inline void NoteTickT(uint32_t mixin, uint64_t frame, Rd rd) {
  if (!mixin) return;
  const uint32_t vt = rd(mixin);
  Kind k = Kind::kNone;
  if (vt == kListVtable) k = Kind::kList;
  else if (vt == kPickVtable) k = rd(mixin - kMixinInScreen + kScCategory) == 0 ? Kind::kTiles : Kind::kNone;
  else return;
  // only while it has the input: the part list keeps ticking, gated (+216 = 0 after its accept), while the editor or a
  // screen opened from it has the input, and must not take the live screen from them
  if (rd(mixin + kMxInput) != 2 || int32_t(rd(mixin + kMxFocus)) < int32_t(rd(kFocusLevelGlobal))) return;
  State& s = G();
  if (s.mixin.load() != mixin || s.kind.load() != uint32_t(k)) {
    s.mixin = mixin;
    s.click = false;
    s.hover = -1;
    ResetWalk(s);
  }
  s.kind = uint32_t(k);
  s.seen = frame;
}
inline bool IsLive(uint64_t frame) {
  State& s = G();
  return s.mixin.load() && s.kind.load() && frame <= s.seen.load() + kLiveFrames;
}

// The list row k under the point (box(k) = that row's screen box), -1 when none.
template <class BoxOf>
inline int ListRowAt(float ux, float uy, BoxOf box) {
  for (int k = 0; k < kListRows; ++k)
    if (box(k).Contains(ux, uy)) return k;
  return -1;
}
// The tile (row, column) under the point, false when none.
template <class BoxOf>
inline bool TileAt(float ux, float uy, int rows, int cols, BoxOf box, int& row, int& col) {
  for (int r = 0; r < rows && r < kTileRowsMax; ++r)
    for (int c = 0; c < cols && c < kTileColsMax; ++c)
      if (box(r, c).Contains(ux, uy)) {
        row = r, col = c;
        return true;
      }
  return false;
}

// The items the game's step (sub_8337DBC8) can land on, kind word S+360 + 24 x item (sub_8337CD28: 1 = a part category,
// 2 = that category's layers right below it, 0 = a header, 255 = past the built list). Mode 0: a category (kind 1); the
// step goes over the headers and the layers (the last category's layers send DOWN round to item 1). Mode 1: a layer of the
// cursor's own run of kind-2 rows (its category's layers: a step out of the run goes round to the run's other end,
// sub_8337D738). Anything else would walk round the list until the step cap.
template <class Rd>
inline bool Landable(uint32_t S, uint32_t mode, int item, Rd rd) {
  const auto kind = [&](int i) { return rd(S + kScKinds + kKindStride * uint32_t(i)); };
  if (mode == 0) return kind(item) == 1;
  const int cur = int(rd(S + kScItem));
  if (cur < 1 || cur > kMaxItem) return false;
  for (int i = cur < item ? cur : item, e = cur < item ? item : cur; i <= e; ++i)
    if (kind(i) != 2) return false;
  return true;
}

// What is under the point on the live screen S (= mixin - 140). Rd reads a guest word; listBox(k), tileBox(r, c) give boxes.
template <class Rd, class ListBox, class TileBox>
inline Hit Resolve(uint32_t mixin, Rd rd, float ux, float uy, ListBox listBox, TileBox tileBox) {
  Hit h;
  const uint32_t S = mixin - kMixinInScreen;
  const Kind kind = Kind(G().kind.load());
  if (kind == Kind::kList) {
    const uint32_t mode = rd(S + kScMode);
    if (mode > 1) return h;
    const int k = ListRowAt(ux, uy, listBox);
    if (k < 0) return h;
    const int item = int(rd(S + kScScroll)) + k;
    if (item < 1 || item > kMaxItem || !Landable(S, mode, item, rd)) return h;
    h.kind = Kind::kList, h.item = item, h.at = k;
  } else if (kind == Kind::kTiles) {
    int r = 0, c = 0;
    if (!TileAt(ux, uy, int(rd(S + kScRows)), int(rd(S + kScCols)), tileBox, r, c)) return h;
    h.kind = Kind::kTiles, h.row = r, h.col = c, h.at = r * kTileColsMax + c;
  }
  return h;
}

// Fix the target. A move (click false) over the target already fixed keeps a click that is waiting.
// Returns false when the hit is not of the live screen.
inline bool Aim(const Hit& h, bool click, uint64_t frame) {
  State& s = G();
  if (h.kind == Kind::kNone || uint32_t(h.kind) != s.kind.load()) return false;
  const int32_t a = h.kind == Kind::kList ? h.item : h.row, b = h.kind == Kind::kList ? 0 : h.col;
  const bool same = s.a.load() == a && s.b.load() == b;
  const bool waiting = s.click.load() && frame <= s.click_frame.load() + kClickFrames;
  s.a = a, s.b = b;
  s.click = click || (same && waiting);
  if (click) s.click_frame = frame;
  ResetWalk(s);
  return true;
}

// ---- The press steps (mouse_press::Step shape, `rd` reads the guest word).
template <class Rd>
inline uint32_t ListStepT(uint32_t mixin, bool& done, Rd rd) {
  State& s = G();
  const uint32_t S = mixin - kMixinInScreen;
  const uint32_t mode = rd(S + kScMode);
  if (mode > 1 || s.kind.load() != uint32_t(Kind::kList)) return done = true, 0;
  const int32_t item = int32_t(rd(S + kScItem)), target = s.a.load();
  if (item == target) {
    done = true;
    return s.click.exchange(false) ? kPressAccept : 0;
  }
  const int32_t d = target > item ? 1 : -1, last = s.last_a.load(), dir = s.dir.load();
  const bool stuck = s.pressed.load() && item == last;                             // the press moved nothing
  const bool wrapped = s.pressed.load() && dir != 0 && (item - last) * dir < 0;    // it sent the item the other way
  const bool flipped = dir != 0 && d != dir;                                       // passed it (a skipped row)
  if (stuck || wrapped || flipped || s.steps.fetch_add(1) >= kMaxSteps) return done = true, s.click = false, 0;
  s.dir = d, s.last_a = item, s.pressed = true;
  return d > 0 ? kPressDown : kPressUp;
}

template <class Rd>
inline uint32_t TileStepT(uint32_t mixin, bool& done, Rd rd) {
  State& s = G();
  if (s.kind.load() != uint32_t(Kind::kTiles)) return done = true, 0;
  // the mixin's own row (+20 = S+160) and column (+36 = S+176)
  const int32_t row = int32_t(rd(mixin + kScRow - kMixinInScreen)), col = int32_t(rd(mixin + kScCol - kMixinInScreen));
  const int32_t tr = s.a.load(), tc = s.b.load();
  if (row == tr && col == tc) {
    done = true;
    return s.click.exchange(false) ? kPressAccept : 0;
  }
  const bool stuck = s.pressed.load() && row == s.last_a.load() && col == s.last_b.load();
  if (stuck || s.steps.fetch_add(1) >= kMaxSteps) return done = true, s.click = false, 0;
  s.last_a = row, s.last_b = col, s.pressed = true;
  if (row != tr) return row < tr ? kPressDown : kPressUp;
  return col < tc ? kPressRight : kPressLeft;
}

// UI thread: a move (click false) or click with the hit `h`; arm(mixin, kind) arms the press step. A move inside the row /
// tile the last move aimed arms nothing: the list scrolls under a still pointer, so re-reading that row's item at each
// small move would chase it (the other mouse lists arm once per row as well, src\mouse_cas.h). A move onto another row /
// tile, or a click, aims what is under the pointer now. True when the point is on a row / tile of the live screen.
template <class ArmFn>
inline bool ArmT(const Hit& h, bool click, uint64_t frame, ArmFn arm) {
  State& s = G();
  if (h.kind == Kind::kNone) return s.hover = -1, false;
  if (!click && h.at == s.hover.load()) return true;
  if (!Aim(h, click, frame)) return s.hover = -1, false;
  s.hover = h.at;
  arm(s.mixin.load(), h.kind);
  return true;
}

}  // namespace wwe2k14::mouse_caa

// ---- The guest part: the game's memory, its layout and the press hook.
#ifndef MOUSE_CAA_PURE
#include "frame_stats.h"  // g_guest_frame
#include "mouse_hit.h"    // Rect, Word
#include "mouse_layout.h"
#include "mouse_press.h"

namespace wwe2k14::mouse_caa {

namespace ml = wwe2k14::mouse_layout;
using mouse_hit::Rect;
using mouse_hit::Word;

inline uint64_t Frame() { return g_guest_frame.load(std::memory_order_relaxed); }

// The player's own pad press in this tick (the game's fill wrote the press word) wins: the mouse's walk and click end (S111 WIRE).
inline bool PadWins(uint32_t mixin, bool& done) {
  if (!Word(mixin + mouse_press::kPressWord)) return false;
  done = true;
  G().click = false;
  return true;
}
inline uint32_t ListStep(uint32_t mixin, bool& done) { return PadWins(mixin, done) ? 0 : ListStepT(mixin, done, Word); }
inline uint32_t TileStep(uint32_t mixin, bool& done) { return PadWins(mixin, done) ? 0 : TileStepT(mixin, done, Word); }

// Row k's frame box: the L row, else the indented M row (frame 667 + 5k / 767 + 5k in layerbox 882 + k / 902 + k).
inline Rect ListBoxOf(uint32_t X, int k) {
  ml::Place c = ml::EnterNode(ml::Root(), ml::Record(X, kListRecord));
  c = ml::EnterGroup(c, ml::Element(X, kListSystem));
  c = ml::EnterGroup(c, ml::Element(X, kListSet));
  const ml::Place l = ml::EnterGroup(c, ml::Element(X, kListBoxL + k));
  Rect r = ml::LeafBox(l, ml::Element(X, kListFrameL + kListFrameStride * k));
  if (r.set) return r;
  const ml::Place m = ml::EnterGroup(c, ml::Element(X, kListBoxM + k));
  return ml::LeafBox(m, ml::Element(X, kListFrameM + kListFrameStride * k));
}
// Tile (r, c)'s box: in the child group of record 216 whose node holds the tile (the ScissorSet).
inline Rect TileBoxOf(uint32_t X, int r, int c) {
  const uint32_t rec = ml::Record(X, kTileRecord), e = ml::Element(X, kTileFirst + kTileColsMax * r + c);
  const ml::Place top = ml::EnterNode(ml::Root(), rec);
  return ml::LeafBox(ml::GroupHolding(top, rec, e), e);
}

// Game thread, at the tick of any mixin (REX_HOOK_RAW(sub_823BD358), r3 = the mixin).
inline void NoteTick(uint32_t mixin) { NoteTickT(mixin, Frame(), Word); }

inline Hit HitAt(float ux, float uy) {
  if (!IsLive(Frame())) return Hit{};
  const uint32_t mixin = G().mixin.load(), S = mixin - kMixinInScreen, X = Word(S + kScLayout);
  if (!X) return Hit{};
  return Resolve(
      mixin, Word, ux, uy, [X](int k) { return ListBoxOf(X, k); }, [X](int r, int c) { return TileBoxOf(X, r, c); });
}

// UI thread. True when the point is on a row / tile of the live screen (the caller then skips its other branches).
inline bool Arm(const Hit& h, bool click) {
  return ArmT(h, click, Frame(),
              [](uint32_t mixin, Kind k) { mouse_press::Arm(mixin, k == Kind::kList ? &ListStep : &TileStep); });
}
inline bool OnMove(float ux, float uy) { return Arm(HitAt(ux, uy), false); }
inline bool OnClick(float ux, float uy) { return Arm(HitAt(ux, uy), true); }

}  // namespace wwe2k14::mouse_caa
#endif
