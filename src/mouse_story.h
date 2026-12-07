// wwe2k14 - S111 MOUSESTORY: click + hover-select for the Create-A-Story editors. docs\research\s111\CREATEINSTORY.md.
//
// Every story widget is a story-base object O (ctor sub_82A1AA28) with its input mixin at M = O + 28; the 78 story mixin vtables
// (0x82057BF0..0x8205EDD8) share the tick sub_823BD358, the per-pad fill sub_823BD788 and the generic move sub_823BC968. So the
// mouse enters exactly where it does for the CAS list pages: mouse_press::Arm(M, StoryStep), run by mouse_press::OnFill at the
// game's own fill of M. Hover MOVES the game's own selection: the row word M+20 (UP / DOWN) of M+24 rows (wrap M+28), or, for
// the subtitle editor, the column word M+36 (LEFT / RIGHT) of M+40 columns (wrap M+44); the game draws its own highlight. A
// click moves there, then presses A (the class's own accept, slot 22).
// Rects: the layout X = [O+280] under the draw record [O+288] (the story base draw sub_82A1C248); row k's element per class
// (kRules). The row rule is believed only while it explains the game's own highlight: the element ID of the CURRENT row must be
// the one the draw recorded at [O+312] (sub_82A1B948 stores its r4, an element index), else the class is refused for that frame
// (a wrong guess never clicks).
// Covered (rules read): the 12234 SYSTEM MENU (0x82059C28), the 12299 subtitle editor (0x8205D9D8), the 12290 list
// (0x8205D160), the 12264 RESULT editor (0x8205B008: its draw sub_82A664D8 is task slot 31 of 0x8205B0E0 = that mixin + 216).
// NOT covered: the 12271 scene editor, the 12290 chapter page (0x8205CD08), the 12290 stack-table list (0x8205CFF8), the 12340
// widget (rows not read), 0x8205AEA8 (its draw not read) and the 12179 tutorial controller (its input is the message box).
// The ask is ONE word (mouse_ask::KeyedCell: the mixin, the row, the click's press, who armed it; S111 ARMATOMIC): a hover never
// replaces a pending click (S111 MOUSESTATE), and the step drops an OS arm while a script runs. A pad press seen at the step (the
// game's fill of the mouse's pad put bits in the press word) ends the aim: the controller continues from the game's own row.
// The pure part (core::) takes the guest reader as a type, so tools\input_scripts\mouse_story_unit.cpp runs it on planted words;
// define WWE_MOUSE_STORY_CORE_ONLY to leave out the game part.
// Hooks (in the shared files, added by the main session): mouse_press::OnFill -> mouse_story::NoteFill; the mouse listener's
// OnMouseMove / OnMouseDown -> mouse_story::OnMove / OnClick (they return true when the story widget took the event).
#pragma once

#include <cmath>
#include <cstdint>

#include "cas_row_core.h"       // cas_row::PlanRow (the generic move's shorter way round)
#include "mouse_ask.h"          // Keyed / KeyedCell (the armed ask as one word)

namespace wwe2k14::mouse_story {

namespace core {

// The press word's bits (mouse_press.h; the game part static_asserts them).
constexpr uint32_t kUp = 0x1, kDown = 0x2, kLeft = 0x4, kRight = 0x8, kAccept = 0x10;
// The story base object and its mixin (CREATEINSTORY).
constexpr uint32_t kMixinOff = 28, kLayoutOff = 280, kRecordOff = 288, kCursorElemOff = 312;
// The mixin's words (sub_823BC968): row, count, wrap, on; column, count, wrap, on; the press word (the tick clears it first).
constexpr uint32_t kRow = 20, kRows = 24, kRowWrap = 28, kRowsOn = 32, kCol = 36, kCols = 40, kColWrap = 44, kColsOn = 48;
constexpr uint32_t kPressWord = 56;
constexpr uint32_t kStoryVtLo = 0x82057BF0, kStoryVtHi = 0x8205EDD8;
constexpr int kMaxRows = 64;
constexpr uint32_t kStepBudget = 80;  // presses one aim may spend (a move that lands nowhere ends it)
// The YXMLBIN layout (mouse_layout.h; copied here because that file needs the SDK). The group table [X+12] (16 bytes {child
// count, children}, count [X+28]) is what sub_823BE9A0 indexes.
constexpr uint32_t kLayRecords = 4, kLayElems = 8, kLayGroups = 12, kLayRecordCount = 20, kLayElemCount = 24,
                   kLayGroupCount = 28, kLayById = 40, kLayRemap = 48;
constexpr uint32_t kRecordStride = 124, kElemStride = 192, kGroupStride = 16;
// Class constants (the draws named in kRules).
constexpr int32_t kSubtitleEnd = 1266, kSubtitleRun = 12;               // sub_82A8D740 +1F8..+2E8, sub_82A8CD90
constexpr int32_t kListChild = 9;                                       // sub_82A85D88 +118
constexpr uint32_t kResultTable = 500, kResultStride = 132, kResultCell = 8;  // sub_82A653F8 +38C / +650 / +8F0
constexpr int32_t kResultCells = 3, kResults = 3;
constexpr uint32_t kElX = 4, kElY = 8, kElSx = 12, kElSy = 16, kElW = 20, kElH = 24, kElAnchor = 52, kElOffX = 120, kElOffY = 124,
                   kElRunSx = 132, kElRunSy = 136, kElItem = 140;
constexpr uint32_t kNodeChildCount = 76, kNodeX = 80, kNodeY = 84, kNodeSx = 92, kNodeSy = 96, kNodeChildren = 100, kNodeSkip = 104;
constexpr uint8_t kAnchorCentre = 4;
constexpr float kLayoutToScreen = 2.0f;

struct Rect {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
  bool Contains(float x, float y) const { return set && x >= x0 && x < x1 && y >= y0 && y < y1; }
};
struct Place {
  float x = 0, y = 0, sx = 1, sy = 1;
  bool ok = false;
};

// How a class finds row k's element.
enum class Kind { kConsecutive, kSubtitle, kTwoLevel, kResultTable };
struct Rule {
  uint32_t vtable;
  Kind kind;
  bool column;     // the selection is the column word (LEFT / RIGHT), not the row word
  int32_t base;    // the element ID of row / column 0 (kConsecutive, kSubtitle), the group of row 0 (kTwoLevel)
  const char* name;
};
// SYSTEM MENU: 3214 + k for k below O+52 (sub_82A4D268 +184..+27C). Subtitle editor: column c below the last = element 1254 + c
// (12 at most), the last column (M+40 - 1) = element 1266 (sub_82A8D740 +2C4..+2E8 records 1254 + [O+64]; sub_82A8CD90 = "on
// the last column" -> it records 1266). 12290 list: child 9 of group 24 + k of the group table (sub_823BE9A0), its index
// (sub_823BF868) recorded (sub_82A85D88 +118..+1D0). RESULT editor: cell j = k % 3 of result i = k / 3 (3 results) at
// [O + 500 + 132 i + 8 j] (sub_82A653F8: cells 500 / 508 / 516 in slot 0, their 504 / 512 / 520 companions in slot 1).
inline constexpr Rule kRules[] = {
    {0x82059C28, Kind::kConsecutive, false, 3214, "system menu"},
    {0x8205D9D8, Kind::kSubtitle, true, 1254, "subtitle editor"},
    {0x8205D160, Kind::kTwoLevel, false, 24, "12290 list"},
    {0x8205B008, Kind::kResultTable, false, 0, "result editor"},
};
inline const Rule* RuleOf(uint32_t vtable) {
  for (const Rule& r : kRules)
    if (r.vtable == vtable) return &r;
  return nullptr;
}
inline bool IsStoryVtable(uint32_t vt) { return vt >= kStoryVtLo && vt <= kStoryVtHi; }

// ---- the layout walk (M: W(addr) word, F(addr) float, B(addr) byte) ----
template <class M>
uint32_t Element(const M& m, uint32_t X, int32_t i) {
  const uint32_t arr = X ? m.W(X + kLayElems) : 0;
  if (!arr || (m.W(X + kLayById) && m.W(X + kLayRemap))) return 0;
  return i >= 0 && i < int32_t(m.W(X + kLayElemCount)) ? arr + kElemStride * uint32_t(i) : 0;
}
template <class M>
uint32_t Record(const M& m, uint32_t X, int32_t key) {
  const uint32_t arr = X ? m.W(X + kLayRecords) : 0;
  if (!arr) return 0;
  const int32_t n = int32_t(m.W(X + kLayRecordCount));
  if (m.W(X + kLayById)) {
    for (int32_t k = 0; k < n && k < 4096; ++k)
      if (int32_t(m.W(arr + kRecordStride * uint32_t(k))) == key) return arr + kRecordStride * uint32_t(k);
    return 0;
  }
  return key >= 0 && key < n ? arr + kRecordStride * uint32_t(key) : 0;
}
template <class M>
Place EnterNode(const M& m, Place c, uint32_t node) {
  if (!c.ok || !node || m.W(node + kNodeSkip)) return Place{};
  c.x += m.F(node + kNodeX), c.y += m.F(node + kNodeY);
  c.sx *= m.F(node + kNodeSx), c.sy *= m.F(node + kNodeSy);
  return c;
}
template <class M>
Place EnterGroup(const M& m, Place c, uint32_t e) {
  if (!c.ok || !e) return Place{};
  c.x += m.F(e + kElOffX) + m.F(e + kElX) * c.sx;
  c.y += m.F(e + kElOffY) + m.F(e + kElY) * c.sy;
  c.sx *= m.F(e + kElSx) * m.F(e + kElRunSx);
  c.sy *= m.F(e + kElSy) * m.F(e + kElRunSy);
  return EnterNode(m, c, m.W(e + kElItem));
}
// A centre-anchored picture's box in the 1280 x 720 screen (mouse_layout.h LeafBox).
template <class M>
Rect LeafBox(const M& m, const Place& c, uint32_t e) {
  Rect r;
  if (!c.ok || !e || m.B(e + kElAnchor) != kAnchorCentre) return r;
  const float x = c.x + m.F(e + kElOffX) + m.F(e + kElX) * c.sx;
  const float y = c.y + m.F(e + kElOffY) + m.F(e + kElY) * c.sy;
  const float w = m.F(e + kElW) * m.F(e + kElSx) * m.F(e + kElRunSx) * c.sx;
  const float h = m.F(e + kElH) * m.F(e + kElSy) * m.F(e + kElRunSy) * c.sy;
  if (!(w > 0 && h > 0 && w < 2048 && h < 2048 && std::isfinite(x) && std::isfinite(y))) return r;
  const float x0 = x - w / 2, y0 = y - h / 2;
  r.x0 = x0 * kLayoutToScreen, r.y0 = y0 * kLayoutToScreen;
  r.x1 = (x0 + w) * kLayoutToScreen, r.y1 = (y0 + h) * kLayoutToScreen;
  r.set = true;
  return r;
}
// The place of element e below the entered node `node` (c = the place after entering it): e is one of its children, or inside a child
// group's item node (depth 3 at most). Not ok when it is nowhere below.
template <class M>
Place PlaceOf(const M& m, const Place& c, uint32_t node, uint32_t e, int depth = 0) {
  const uint32_t kids = node ? m.W(node + kNodeChildren) : 0;
  const int32_t n = node ? int32_t(m.W(node + kNodeChildCount)) : 0;
  if (!c.ok || !kids || !e || n <= 0 || n > 512) return Place{};
  if (e >= kids && e < kids + kElemStride * uint32_t(n)) return c;
  if (depth >= 3) return Place{};
  for (int32_t j = 0; j < n; ++j) {
    const uint32_t g = kids + kElemStride * uint32_t(j), item = m.W(g + kElItem);
    if (!item) continue;
    const Place p = PlaceOf(m, EnterGroup(m, c, g), item, e, depth + 1);
    if (p.ok) return p;
  }
  return Place{};
}

// ---- row k's element ----
struct Elem {
  uint32_t ptr = 0;  // the layout element
  int32_t id = -1;   // its index in the element array (what the draw records at O+312)
};
// The element of group g's child c (sub_823BE9A0), 0 when out of range.
template <class M>
uint32_t GroupChild(const M& m, uint32_t X, int32_t g, int32_t c) {
  const uint32_t t = X ? m.W(X + kLayGroups) : 0;
  if (!t || g < 0 || g >= int32_t(m.W(X + kLayGroupCount)) || c < 0) return 0;
  const uint32_t rec = t + kGroupStride * uint32_t(g);
  return c < int32_t(m.W(rec)) && m.W(rec + 4) ? m.W(rec + 4) + kElemStride * uint32_t(c) : 0;
}
// An element's index (sub_823BF868), -1 when the layout remaps ids (not modelled) or it is not in the array.
template <class M>
int32_t IndexOf(const M& m, uint32_t X, uint32_t e) {
  const uint32_t arr = X ? m.W(X + kLayElems) : 0;
  if (!arr || !e || e < arr || m.W(X + kLayById) || (e - arr) % kElemStride) return -1;
  const uint32_t i = (e - arr) / kElemStride;
  return i < m.W(X + kLayElemCount) ? int32_t(i) : -1;
}
// Row (or column) k of n.
template <class M>
Elem ElementOf(const M& m, const Rule& rule, uint32_t O, uint32_t X, int32_t k, int32_t n) {
  Elem e;
  if (rule.kind == Kind::kConsecutive) {
    e.id = rule.base + k;
  } else if (rule.kind == Kind::kSubtitle) {
    e.id = k == n - 1 ? kSubtitleEnd : (k < kSubtitleRun ? rule.base + k : -1);
  } else if (rule.kind == Kind::kTwoLevel) {
    e.id = IndexOf(m, X, GroupChild(m, X, rule.base + k, kListChild));
  } else {
    const int32_t i = k / kResultCells, j = k % kResultCells;
    e.id = i < kResults ? int32_t(m.W(O + kResultTable + kResultStride * uint32_t(i) + kResultCell * uint32_t(j))) : -1;
  }
  e.ptr = e.id >= 0 ? Element(m, X, e.id) : 0;
  return e;
}
// The element the draw recorded as the highlighted one (the ID at O+312) is row `cur`'s element.
template <class M>
bool Explains(const M& m, uint32_t O, const Elem& cur) {
  return cur.ptr && cur.id >= 0 && m.W(O + kCursorElemOff) == uint32_t(cur.id);
}

struct Hit {
  int index = -1;  // the row (or column) under the point, -1 = none
  bool column = false;
  uint32_t count = 0;
  bool wrap = false;
};
// The row / column of story object O (mixin M = O + 28) under the 1280 x 720 point; none when its class has no rule, the rule does not
// explain the game's own highlight, or the point is outside every element.
template <class M>
Hit RowAt(const M& m, uint32_t O, float ux, float uy) {
  Hit h;
  const uint32_t mix = O + kMixinOff;
  const Rule* rule = RuleOf(m.W(mix));
  const uint32_t X = m.W(O + kLayoutOff);
  if (!rule || !X) return h;
  const uint32_t n = m.W(mix + (rule->column ? kCols : kRows)), curw = m.W(mix + (rule->column ? kCol : kRow));
  if (n == 0 || n > uint32_t(kMaxRows) || curw >= n || !m.W(mix + (rule->column ? kColsOn : kRowsOn))) return h;
  if (!Explains(m, O, ElementOf(m, *rule, O, X, int32_t(curw), int32_t(n)))) return h;
  const uint32_t node = Record(m, X, int32_t(m.W(O + kRecordOff)));  // the draw's own record (sub_82A1C248)
  const Place root = EnterNode(m, Place{0, 0, 1, 1, true}, node);
  for (uint32_t k = 0; k < n; ++k) {
    const Elem e = ElementOf(m, *rule, O, X, int32_t(k), int32_t(n));
    const Place p = PlaceOf(m, root, node, e.ptr);
    if (LeafBox(m, p, e.ptr).Contains(ux, uy)) {
      h.index = int(k), h.column = rule->column, h.count = n, h.wrap = m.W(mix + (rule->column ? kColWrap : kRowWrap)) != 0;
      return h;
    }
  }
  return h;
}

// ---- the step ----
// From the current row / column to `want`: the press bits for this tick (0 = none), `done` once there (a click presses A on arrival).
struct StepResult {
  uint32_t bits = 0;
  bool done = false;
  bool clear = false;  // StepAsk: the ask is spent or dropped (the game part clears the word only if it is still the one read)
};
inline StepResult Step(uint32_t cur, uint32_t want, uint32_t n, bool wrap, bool column, bool click) {
  StepResult r;
  if (n == 0 || want >= n || cur >= n) return r.done = true, r;
  if (cur == want) {
    r.done = true, r.bits = click ? kAccept : 0;
    return r;
  }
  const cas_row::RowPlan p = cas_row::PlanRow(cur, want, n, wrap);
  if (column)
    r.bits = p.dir == cas_row::kDown ? kRight : kLeft;
  else
    r.bits = p.dir == cas_row::kDown ? kDown : kUp;
  return r;
}

// The armed mixin's words at the game's fill (read on the game thread).
struct Words {
  uint32_t cur = 0, n = 0;
  bool wrap = false, column = false, on = false;
  uint32_t pad = 0;  // the press word before ours: the bits the game's fill put there from the pad this tick
};
// The step for ask `a` at the fill of mixin `m`: `held` = a script runs and the OS mouse armed `a` (mouse_script::StepHolds);
// `spent` = presses this ask already took.
inline StepResult StepAsk(const mouse_ask::Keyed& a, uint32_t m, const Words& w, bool held, uint32_t spent) {
  StepResult r;
  if (a.key != m || a.target < 0) return r.done = true, r;  // another mixin's ask (or none): not this one's to spend
  r.done = r.clear = true;
  if (held || w.pad || !w.on || spent >= kStepBudget) return r;  // dropped: a script runs / the pad took over / move off / stuck
  r = Step(w.cur, uint32_t(a.target), w.n, w.wrap, w.column, a.act != 0);
  if (r.done && r.bits) r.bits = a.act;
  r.clear = r.done;
  return r;
}
}  // namespace core

}  // namespace wwe2k14::mouse_story

#ifndef WWE_MOUSE_STORY_CORE_ONLY

#include <atomic>

#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "guest_read.h"
#include "input_script.h"  // g_mouse_user, g_input_script (a script runs)
#include "mouse_hit.h"     // Word / Float (the page-checked guest read)
#include "mouse_press.h"
#include "mouse_script_core.h"  // ArmedBy / StepHolds (who armed the ask)

namespace wwe2k14::mouse_story {

static_assert(core::kUp == mouse_press::kUp && core::kDown == mouse_press::kDown && core::kLeft == mouse_press::kLeft &&
                  core::kRight == mouse_press::kRight && core::kAccept == mouse_press::kAccept,
              "the press bits are mouse_press's");

struct GuestMem {
  uint32_t W(uint32_t a) const { return mouse_hit::Word(a); }
  float F(uint32_t a) const { return mouse_hit::Float(a); }
  uint8_t B(uint32_t a) const { return uint8_t(mouse_hit::Word(a & ~3u) >> (8 * (3 - (a & 3)))); }
};

constexpr uint64_t kLiveFrames = 4;  // the story mixin filled this recently = it has the input
static_assert(core::kPressWord == mouse_press::kPressWord, "the press word is mouse_press's");

struct State {
  std::atomic<uint32_t> live{0};  // the story mixin the game filled last for the mouse's pad
  std::atomic<uint64_t> frame{0};
  mouse_ask::KeyedCell ask;       // {key = the mixin, target = the row / column, act = the click's press (0 = a hover), source}
  // Game thread: the ask the step last saw and the presses it took for it (a new ask starts at 0).
  mouse_ask::Keyed stepping{};
  uint32_t steps = 0;
  std::atomic<uint32_t> hover_mixin{0};  // the last hovered (mixin, index): a move onto the same one aims nothing
  std::atomic<int> hover_index{-1};
};
inline State& S() {
  static State s;
  return s;
}

// Game thread, from mouse_press::OnFill (after the game's fill of `m` for pad `pad`, before its armed test).
inline void NoteFill(uint32_t m, uint32_t pad) {
  if (!m || pad != uint32_t(g_mouse_user.load(std::memory_order_relaxed))) return;
  if (!core::IsStoryVtable(mouse_hit::Word(m))) return;
  State& s = S();
  s.live = m;
  s.frame = g_guest_frame.load(std::memory_order_relaxed);
}
// The story mixin that has the input now, 0 when none.
inline uint32_t LiveMixin() {
  State& s = S();
  const uint32_t m = s.live.load();
  return m && g_guest_frame.load(std::memory_order_relaxed) <= s.frame.load() + kLiveFrames ? m : 0;
}

// Game thread (mouse_press::Step): one press toward the aimed row / column. The class is read again here (the object at the
// mixin's address may have changed since the aim): no rule = no step.
inline uint32_t StoryStep(uint32_t m, bool& done) {
  State& s = S();
  const mouse_ask::Keyed a = s.ask.Load();
  if (!(a == s.stepping)) s.stepping = a, s.steps = 0;
  const core::Rule* rule = core::RuleOf(mouse_hit::Word(m));
  core::Words w;
  w.column = rule && rule->column;
  w.cur = mouse_hit::Word(m + (w.column ? core::kCol : core::kRow));
  w.n = mouse_hit::Word(m + (w.column ? core::kCols : core::kRows));
  w.wrap = mouse_hit::Word(m + (w.column ? core::kColWrap : core::kRowWrap)) != 0;
  w.on = rule && mouse_hit::Word(m + (w.column ? core::kColsOn : core::kRowsOn)) != 0;
  w.pad = mouse_hit::Word(m + core::kPressWord);
  const core::StepResult r =
      core::StepAsk(a, m, w, mouse_script::StepHolds(g_input_script.Busy(), a.scripted()), s.steps);
  ++s.steps;
  if (r.clear) s.ask.ClearIf(a);
  done = r.done;
  return r.bits;
}

// UI thread: aim the live mixin m at row / column `index` (a click: then A). False when a pending click keeps the word (a hover
// never replaces it while its step can still spend it).
inline bool Aim(uint32_t m, int index, bool click) {
  State& s = S();
  const mouse_ask::Src src = mouse_script::ArmedBy();
  if (click) {
    s.ask.Click(mouse_ask::Keyed{m, index, uint16_t(mouse_press::kAccept)}, src);
  } else {
    const mouse_ask::Keyed cur = s.ask.Load();
    if (cur.act && !mouse_press::Live(cur.key)) s.ask.ClearIf(cur);  // a click whose step can no longer run: lapsed
    if (!s.ask.Aim(mouse_ask::Keyed{m, index, 0}, src)) return false;
  }
  mouse_press::Arm(m, &StoryStep);
  return true;
}

// UI thread: the pointer (1280 x 720 game space) moved. True when a story widget has the input and the pointer is on a row of it
// (the caller does not run its SmartMenu branches then); a move onto the row already aimed aims nothing.
inline bool OnMove(float ux, float uy) {
  const uint32_t m = LiveMixin();
  if (!m) return false;
  const core::Hit h = core::RowAt(GuestMem{}, m - core::kMixinOff, ux, uy);
  State& s = S();
  if (h.index < 0) {
    s.hover_index = -1;
    return false;
  }
  if (s.hover_mixin.load() == m && s.hover_index.load() == h.index) return true;
  if (Aim(m, h.index, false)) s.hover_mixin = m, s.hover_index = h.index;
  return true;
}
// UI thread: the left button went down at the point. True when it hit a row of the live story widget: move there, then A.
inline bool OnClick(float ux, float uy) {
  const uint32_t m = LiveMixin();
  if (!m) return false;
  const core::Hit h = core::RowAt(GuestMem{}, m - core::kMixinOff, ux, uy);
  if (h.index < 0) return false;
  State& s = S();
  s.hover_mixin = m, s.hover_index = h.index;
  return Aim(m, h.index, true);
}

}  // namespace wwe2k14::mouse_story

#endif  // WWE_MOUSE_STORY_CORE_ONLY
