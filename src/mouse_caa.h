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
// S114 ARMCORES: the armed target and its click are ONE mouse_ask word (they were separate atomics: a step could read a hover's new
// target with the older click and accept the wrong item, and its own `click = false` could drop a click stored meanwhile); the step
// spends only the word it read, and its walk memory is the game thread's own, started over when the word's serial changes.
#pragma once

#include <atomic>
#include <cstdint>

#include "mouse_ask.h"          // the target and the click with who armed them, one word with its serial
#include "mouse_script_core.h"  // ArmedBy

namespace wwe2k14::mouse_caa {

constexpr uint32_t kListVtable = 0x821B8078, kPickVtable = 0x821B8950;
constexpr uint32_t kMixinInScreen = 140;  // S + 140 = the mixin
// The mixin's input gates (sub_823BD358): +216 == 2 (0 = no input, 1 = the page's first tick) and its focus level +212 at
// least the global [0x836F3AA4] (a signed compare); only past them does the tick fill and dispatch the presses.
constexpr uint32_t kMxInput = 216, kMxFocus = 212, kFocusLevelGlobal = 0x836F3AA4;
// Offsets from the mixin (screen offset - 140).
constexpr uint32_t kPressUp = 0x1, kPressDown = 0x2, kPressLeft = 0x4, kPressRight = 0x8, kPressAccept = 0x10;
// Screen offsets (S = mixin - 140). kSCategory and kSKinds are both +360, of two different screen classes: the stage picker's
// category (sub_8338A568, r3 = S of the 0x821B8950 screen) and the part list's first kind word (sub_8337DBC8's walk, S of the
// 0x821B8078 screen). The prefix is kS, never kSc: kSc names are the scene record's section ids (tools\scene\guest_model_unit.py
// L3 keeps those unique across src; S114 CLEANUP).
constexpr uint32_t kSLayout = 32, kSRow = 160, kSRows = 164, kSCol = 176, kSCols = 180, kSCategory = 360,
                   kSItem = 2212, kSMode = 2216, kSScroll = 2236, kSKinds = 360, kKindStride = 24;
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

// The one state.
struct State {
  // Game thread -> UI thread (NoteTickT, at the tick): the live screen.
  std::atomic<uint32_t> mixin{0};
  std::atomic<uint32_t> kind{0};
  std::atomic<uint64_t> seen{0};
  // UI thread -> game thread: the target (the item of a list, mouse_ask::RowCol(row, column) of the tiles) and act 1 = a click (the
  // accept once there), with who armed it: ONE word, stored by one arm and read in one load.
  mouse_ask::AskCell ask;
  // Game thread: the step's memory of the walk of the ask whose serial is `walk` (a new ask starts it over).
  uint16_t walk = 0;
  int32_t last_a = -1, last_b = -1, dir = 0, steps = 0;
  bool pressed = false;
  // UI thread: the screen place the last move / click aimed, and the live screen it was read on (another screen forgets it).
  int32_t hover = -1;
  uint32_t hover_mixin = 0, hover_kind = 0;
};
inline State& G() {
  static State s;
  return s;
}

// Game thread: the walk memory, for the ask `a` (kept while it is the same ask, started over for a new one).
inline void WalkFor(State& s, const mouse_ask::Ask& a) {
  if (a.serial == s.walk) return;
  s.walk = a.serial;
  s.last_a = -1, s.last_b = -1, s.dir = 0, s.steps = 0, s.pressed = false;
}

// The wheel's notches still to press (src\mouse_caa_wheel.h WheelNotches: ONE mouse_ask CountCell word, S114 ARMCORES review; it was a
// static atomic the step zeroed whatever it held, so a wheel turned after the step's load was lost).
// UI thread, a wheel of `detents`: what an earlier wheel left counts only while that wheel's step is still the armed action; once a
// hover / click replaced it (mouse_press holds one action) or it expired, the rest is dropped, so a notch is one press of the wheel
// turned now, never a burst of an old wheel's leftovers (nor another source's: CountCell::Add).
inline void WheelTurn(mouse_ask::CountCell& c, bool wheel_armed, int detents, mouse_ask::Src src) {
  if (wheel_armed) c.Add(detents, src, -mouse_ask::CountCell::kNoLimit, mouse_ask::CountCell::kNoLimit);
  else c.Set(detents, src);
}
// Game thread, the wheel's step ends (another screen, the player's own press): the notches it read are dropped, only while they are
// still the word (a wheel turned since stands: its own arm steps it).
inline void WheelDrop(mouse_ask::CountCell& c, const mouse_ask::Count& seen) { c.ClearIf(seen); }

// Game thread: the tick of `mixin` (frame = the guest frame). Keeps the live part-list / picker screen.
template <class Rd>
inline void NoteTickT(uint32_t mixin, uint64_t frame, Rd rd) {
  if (!mixin) return;
  const uint32_t vt = rd(mixin);
  Kind k = Kind::kNone;
  if (vt == kListVtable) k = Kind::kList;
  else if (vt == kPickVtable) k = rd(mixin - kMixinInScreen + kSCategory) == 0 ? Kind::kTiles : Kind::kNone;
  else return;
  // only while it has the input: the part list keeps ticking, gated (+216 = 0 after its accept), while the editor or a
  // screen opened from it has the input, and must not take the live screen from them
  if (rd(mixin + kMxInput) != 2 || int32_t(rd(mixin + kMxFocus)) < int32_t(rd(kFocusLevelGlobal))) return;
  State& s = G();
  if (s.mixin.load() != mixin || s.kind.load() != uint32_t(k)) {
    s.ask.Clear();  // an ask made for the screen before (first: a UI arm that reads the new mixin below comes after this clear)
    s.mixin = mixin;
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
  const auto kind = [&](int i) { return rd(S + kSKinds + kKindStride * uint32_t(i)); };
  if (mode == 0) return kind(item) == 1;
  const int cur = int(rd(S + kSItem));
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
    const uint32_t mode = rd(S + kSMode);
    if (mode > 1) return h;
    const int k = ListRowAt(ux, uy, listBox);
    if (k < 0) return h;
    const int item = int(rd(S + kSScroll)) + k;
    if (item < 1 || item > kMaxItem || !Landable(S, mode, item, rd)) return h;
    h.kind = Kind::kList, h.item = item, h.at = k;
  } else if (kind == Kind::kTiles) {
    int r = 0, c = 0;
    if (!TileAt(ux, uy, int(rd(S + kSRows)), int(rd(S + kSCols)), tileBox, r, c)) return h;
    h.kind = Kind::kTiles, h.row = r, h.col = c, h.at = r * kTileColsMax + c;
  }
  return h;
}

// UI thread: fix the target, one store. A move (click false) over the target of a click that is waiting keeps the click; a move to
// another target, or over a click whose step can no longer spend it (`step_live` false: the press expired, kClickFrames), replaces
// it with a hover. Returns false when the hit is not of the live screen.
inline bool Aim(const Hit& h, bool click, bool step_live) {
  State& s = G();
  if (h.kind == Kind::kNone || uint32_t(h.kind) != s.kind.load()) return false;
  const int target = h.kind == Kind::kList ? h.item : mouse_ask::RowCol(h.row, h.col);
  if (click) {
    s.ask.Click(mouse_ask::Ask{target, 1}, mouse_script::ArmedBy());
  } else if (!s.ask.Aim(target, mouse_script::ArmedBy())) {  // a click is waiting (Aim refused, the word untouched)
    if (!step_live || s.ask.Load().target != target) s.ask.Click(mouse_ask::Ask{target, 0}, mouse_script::ArmedBy());
  }
  return true;
}

// ---- The press steps (mouse_press::Step shape, `rd` reads the guest word). Each reads the ask once.
// On the target: the ask read is spent, only while it is still that word (an ask stored since, an identical click too: the next
// fill walks it, done stays false); a click's accept follows.
inline uint32_t Reached(State& s, const mouse_ask::Ask& a, bool& done) {
  if (!s.ask.ClearIf(a)) return 0;
  done = true;
  return a.select() ? kPressAccept : 0;
}
// The walk cannot reach it: the ask read ends with nothing pressed (one stored since stays on: walked at the next fill).
inline uint32_t GiveUp(State& s, const mouse_ask::Ask& a, bool& done) {
  done = s.ask.ClearIf(a);
  return 0;
}

template <class Rd>
inline uint32_t ListStepT(uint32_t mixin, bool& done, Rd rd) {
  State& s = G();
  const mouse_ask::Ask a = s.ask.Load();  // the target, the click and who armed them, one load
  WalkFor(s, a);
  const uint32_t S = mixin - kMixinInScreen;
  const uint32_t mode = rd(S + kSMode);
  if (mode > 1 || s.kind.load() != uint32_t(Kind::kList) || a.target < 0) return done = true, 0;
  const int32_t item = int32_t(rd(S + kSItem)), target = a.target;
  if (item == target) return Reached(s, a, done);
  const int32_t d = target > item ? 1 : -1, last = s.last_a, dir = s.dir;
  const bool stuck = s.pressed && item == last;                             // the press moved nothing
  const bool wrapped = s.pressed && dir != 0 && (item - last) * dir < 0;    // it sent the item the other way
  const bool flipped = dir != 0 && d != dir;                                // passed it (a skipped row)
  if (stuck || wrapped || flipped || s.steps++ >= kMaxSteps) return GiveUp(s, a, done);
  s.dir = d, s.last_a = item, s.pressed = true;
  return d > 0 ? kPressDown : kPressUp;
}

template <class Rd>
inline uint32_t TileStepT(uint32_t mixin, bool& done, Rd rd) {
  State& s = G();
  const mouse_ask::Ask a = s.ask.Load();  // the tile, the click and who armed them, one load
  WalkFor(s, a);
  if (s.kind.load() != uint32_t(Kind::kTiles) || a.target < 0) return done = true, 0;
  // the mixin's own row (+20 = S+160) and column (+36 = S+176)
  const int32_t row = int32_t(rd(mixin + kSRow - kMixinInScreen)), col = int32_t(rd(mixin + kSCol - kMixinInScreen));
  const int32_t tr = mouse_ask::RowOf(a.target), tc = mouse_ask::ColOf(a.target);
  if (row == tr && col == tc) return Reached(s, a, done);
  const bool stuck = s.pressed && row == s.last_a && col == s.last_b;
  if (stuck || s.steps++ >= kMaxSteps) return GiveUp(s, a, done);
  s.last_a = row, s.last_b = col, s.pressed = true;
  if (row != tr) return row < tr ? kPressDown : kPressUp;
  return col < tc ? kPressRight : kPressLeft;
}

// UI thread: a move (click false) or click with the hit `h`; arm(mixin, kind) arms the press step; `step_live` = the armed step can
// still spend a click (Aim). A move inside the row / tile the last move aimed on the same live screen arms nothing: the list scrolls
// under a still pointer, so re-reading that row's item at each small move would chase it (the other mouse lists arm once per row as
// well, src\mouse_cas.h). A move onto another row / tile, or a click, aims what is under the pointer now. True when the point is on a
// row / tile of the live screen.
template <class ArmFn>
inline bool ArmT(const Hit& h, bool click, bool step_live, ArmFn arm) {
  State& s = G();
  if (h.kind == Kind::kNone) return s.hover = -1, false;
  const uint32_t mixin = s.mixin.load(), kind = s.kind.load();
  if (s.hover_mixin != mixin || s.hover_kind != kind) s.hover = -1, s.hover_mixin = mixin, s.hover_kind = kind;  // another screen
  if (!click && h.at == s.hover) return true;
  if (!Aim(h, click, step_live)) return s.hover = -1, false;
  s.hover = h.at;
  arm(mixin, h.kind);
  return true;
}

}  // namespace wwe2k14::mouse_caa

// ---- The guest part: the game's memory, its layout and the press hook.
#ifndef MOUSE_CAA_PURE
#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "mouse_hit.h"    // Rect, Word
#include "mouse_layout.h"
#include "mouse_press.h"

namespace wwe2k14::mouse_caa {

namespace ml = wwe2k14::mouse_layout;
using mouse_hit::Rect;
using mouse_hit::Word;

inline uint64_t Frame() { return g_guest_frame.load(std::memory_order_relaxed); }

// The player's own pad press in this tick (the game's fill wrote the press word) wins: the mouse's walk and click end (S111 WIRE),
// the ask dropped only while it is the word read here (S114 ARMCORES: a click stored since stays).
inline bool PadWins(uint32_t mixin, bool& done) {
  if (!Word(mixin + mouse_press::kPressWord)) return false;
  done = true;
  const mouse_ask::Ask a = G().ask.Load();
  G().ask.ClearIf(a);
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
  const uint32_t mixin = G().mixin.load(), S = mixin - kMixinInScreen, X = Word(S + kSLayout);
  if (!X) return Hit{};
  return Resolve(
      mixin, Word, ux, uy, [X](int k) { return ListBoxOf(X, k); }, [X](int r, int c) { return TileBoxOf(X, r, c); });
}

// UI thread. True when the point is on a row / tile of the live screen (the caller then skips its other branches).
inline bool Arm(const Hit& h, bool click) {
  return ArmT(h, click, mouse_press::Live(G().mixin.load()),
              [](uint32_t mixin, Kind k) { mouse_press::Arm(mixin, k == Kind::kList ? &ListStep : &TileStep); });
}
inline bool OnMove(float ux, float uy) { return Arm(HitAt(ux, uy), false); }
inline bool OnClick(float ux, float uy) { return Arm(HitAt(ux, uy), true); }

}  // namespace wwe2k14::mouse_caa
#endif
