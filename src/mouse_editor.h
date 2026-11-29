// wwe2k14 - S111 MOUSEEDITOR: mouse click + hover-select for the editor pages of Superstar Threads (and the unit-26048 colour
// pages CAS shares): the row lists of the five Threads page classes, the COLOR PICKER's sliders, and its palette grid.
// Source: docs\research\s111\CREATEIN_THREADS.md (the probe note; claims C unless marked).
//
// Every Threads page (the five classes sub_83393D88 stores at sequence+80) is an editor page whose input mixin sits at page+28 and
// shares the tick / dispatch / move / per-pad fill (slots 1 / 3 / 4 / 8). Its row cursor is mixin+20 = page+48, its row count mixin+24
// = page+52. So the mouse enters through the existing fill post-hook (mouse_press.h OnFill): hover sends UP / DOWN into page+28 until
// page+48 is the row under the pointer (the game's own post-move re-highlights, Jarrod: hover MOVES the game's selection); a click
// sends A. While the colour page holds a sub-mode open (page+960 2-D field, +1520 preset strip, +1528 palette, +1544 third strip) the
// game holds the row itself, so the row step stands down.
//   The PALETTE grid (3 rows x 10 columns, cells = layout elements 526 + i) and the strips have their own bare input mixin at
// [page+1536] (vt 0x8200F5E8, filled by the same sub_823BD788): hover sends LEFT / RIGHT (UP / DOWN on the palette) into it until its
// column +36 / row +20 is the cell under the pointer (index = row x 10 + column); a click then waits until the page has copied that
// index (page+1024 palette, +1020 preset, +1028 third strip; sub_833D5AE0 / sub_833D3A30 / sub_833D3AB0) and sends A into page+28.
//   A SLIDER is a value, not a selection: a click sets slider k through the page's own setter slot 48 sub_833D1C20(page, k, value),
// called on the game thread from the same fill (OnFillGame, given the hook's ctx / base). The value is the inverse of the game's
// layout arithmetic (sub_833D1A28: a slider's bar is 122 layout units over max - min), clamped to page+1320+4k (min) .. page+1312+4k
// (max). Slider k = row - [page+1008] (rows [page+1008] .. [page+1012]); its bar is the element [page+1268+4k].
// NOT COVERED: the 2-D colour cursor (slot 46 sub_833B57C0; its colour path is known: the page's slot 79 sub_833B5248 writes the
// colour from the two axes and slider 0 every frame while no preset strip is open, but the field's rect is not modelled), the preset /
// third strips' cell rects (the probe names no element for them; the step logic is here, ChildBits, with no live rects, so a pointer
// over a strip does nothing), and the rows of the four other Threads page classes: their +948 is no row base (the list page ctor
// sub_833B2908 stores 0 there, the superstar page ctor sub_833B7950 an object pointer, the other two classes no writer), so no row
// rect is known for them and the mouse leaves them alone.
// [L] assumptions, each logged once in game: the child mixin at [page+1536] is ticked while its mode is open (it is registered as a
// task by its ctor sub_823BE530 -> sub_823BD1E0, like every mixin; its focus gate is not read); a slider's bar is centred on its
// element (LeafBox only models the centre anchor) with a full width of 122 layout units; the setter's value is an integer.
// Layout: the pure rules (this file with WWE_MOUSE_EDITOR_PURE defined: a host unit, tools\input_scripts\mouse_editor_unit.cpp) and
// the live reads / hooks (everything below the PURE section).
#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>

namespace wwe2k14::mouse_editor {

// ---------------------------------------------------------------- the pure rules (no guest memory but through `rd`)
// The press word's bits (mouse_press.h; repeated so a host unit needs no game header).
constexpr uint32_t kUpBit = 0x1, kDownBit = 0x2, kLeftBit = 0x4, kRightBit = 0x8, kAcceptBit = 0x10;

// Page / mixin offsets (CREATEIN_THREADS).
constexpr uint32_t kPageMixin = 28, kRowOfMixin = 20, kCountOfMixin = 24, kWrapOfMixin = 28;
constexpr uint32_t kPageRow = 48, kPageCount = 52;
constexpr uint32_t kPressWord = 56;  // the filled mixin's press word (mouse_press kPressWord): the game's fill wrote the player's bits
constexpr uint32_t kModeField = 960, kModePreset = 1520, kModePalette = 1528, kModeThird = 1544, kChildPtr = 1536;
constexpr uint32_t kPickPreset = 1020, kPickPalette = 1024, kPickThird = 1028;
constexpr uint32_t kSliderFirstRow = 1008, kSliderLastRow = 1012, kSliderBarElem = 1268, kSliderMax = 1312, kSliderMin = 1320;
constexpr uint32_t kChildRow = 20, kChildCol = 36, kChildCols = 40;
constexpr int kPaletteRows = 3, kPaletteCols = 10, kPaletteCells = 30, kFirstPaletteElement = 526, kMaxSliders = 5;
constexpr float kBarUnits = 122.0f, kLayoutToScreen = 2.0f;  // sub_833D1A28; mouse_layout.h kLayoutToScreen
// The page classes (vtable words at [page]).
constexpr uint32_t kColourThreads = 0x821BAB40, kColourCasA = 0x821C0E20, kColourCasB = 0x821C20A0;

enum class Open { kNone, kField, kPreset, kPalette, kThird };

struct Box {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
  bool Contains(float x, float y) const { return set && x >= x0 && x < x1 && y >= y0 && y < y1; }
};

inline bool IsColourClass(uint32_t vt) { return vt == kColourThreads || vt == kColourCasA || vt == kColourCasB; }

// The sub-mode the colour page holds open (kNone on any other class: those offsets mean other fields there).
template <class Rd>
Open OpenMode(Rd rd, uint32_t page) {
  if (!page || !IsColourClass(rd(page))) return Open::kNone;
  if (rd(page + kModeField)) return Open::kField;
  if (rd(page + kModePreset)) return Open::kPreset;
  if (rd(page + kModePalette)) return Open::kPalette;
  if (rd(page + kModeThird)) return Open::kThird;
  return Open::kNone;
}

// Palette index = row x 10 + column (sub_833D5AE0).
inline int PaletteIndex(int row, int col) { return row * kPaletteCols + col; }
// The first cell box containing the point, -1 when none (cells: 30 boxes, a palette's elements 526 + i).
inline int CellAt(const Box* cells, int n, float ux, float uy) {
  for (int i = 0; i < n; ++i)
    if (cells[i].Contains(ux, uy)) return i;
  return -1;
}
// A hover while a click's steps are still armed (on the page mixin or the palette's child) waits: the click wins, as on the menus'
// mouse_ask word (else the first pointer move after a click re-arms a hover and the click's A is never sent).
inline bool HoverWaits(bool click_aimed, bool page_live, bool child_live) { return click_aimed && (page_live || child_live); }
// A bar element's centre line (zero width) on the screen: BarRect widens it. LeafBox is not used for a bar because the bar's run
// scale +132 is (value - min) / (max - min) (sub_833D4690), so at the minimum its box has no width and LeafBox reports none.
inline Box CentreLine(float cx, float cy, float h) {
  Box b;
  if (!(h > 0 && h < 2048 && std::isfinite(cx) && std::isfinite(cy))) return b;
  b.x0 = b.x1 = cx * kLayoutToScreen, b.y0 = (cy - h / 2) * kLayoutToScreen, b.y1 = (cy + h / 2) * kLayoutToScreen, b.set = true;
  return b;
}

// The row step: the press that moves page+48 (mixin+20) toward `want`, A once there on a click. Stands down (0, not done) while the
// colour page holds a sub-mode open; done when the row is reached (and A sent) or cannot be (out of range). With the wrap word
// (mixin+28) set the shorter way round is taken.
template <class Rd>
uint32_t RowBits(Rd rd, uint32_t mixin, int want, bool click, bool& done) {
  if (rd(mixin + kPressWord)) {  // the player's own press in this tick wins: the walk (and its A) ends (S111 WIRE review)
    done = true;
    return 0;
  }
  const uint32_t page = mixin - kPageMixin;
  if (OpenMode(rd, page) != Open::kNone) return 0;
  const int cur = int(rd(mixin + kRowOfMixin)), n = int(rd(mixin + kCountOfMixin));
  if (want < 0 || want >= n) {
    done = true;
    return 0;
  }
  if (cur == want) {
    done = true;
    return click ? kAcceptBit : 0;
  }
  int d = want - cur;  // > 0: down
  if (rd(mixin + kWrapOfMixin) && n > 1) {
    const int down = (want - cur + n) % n, up = (cur - want + n) % n;
    d = down <= up ? down : -up;
  }
  return d > 0 ? kDownBit : kUpBit;
}

// The child mixin's step: LEFT / RIGHT until its column is the cell's, then (palette) UP / DOWN until its row is. `at` is set (and
// done) when it is on the cell; done also when the mode closed or the child is gone.
template <class Rd>
uint32_t ChildBits(Rd rd, uint32_t page, Open mode, int want, bool& at, bool& done) {
  const uint32_t child = rd(page + kChildPtr);
  if (!child || OpenMode(rd, page) != mode || rd(child + kPressWord)) {  // (the player pressed the child this tick: the pad wins)
    done = true;
    return 0;
  }
  const int cols = int(rd(child + kChildCols));
  const int wr = mode == Open::kPalette ? want / kPaletteCols : 0, wc = mode == Open::kPalette ? want % kPaletteCols : want;
  const int r = int(rd(child + kChildRow)), c = int(rd(child + kChildCol));
  if (wc < 0 || (cols > 0 && wc >= cols) || wr < 0 || wr >= (mode == Open::kPalette ? kPaletteRows : 1)) {
    done = true;
    return 0;
  }
  if (c != wc) return c < wc ? kRightBit : kLeftBit;
  if (r != wr) return r < wr ? kDownBit : kUpBit;
  at = done = true;
  return 0;
}

// A click on a cell: A into the page once the page has read the child's cell into its pick word (palette +1024, preset +1020, third
// +1028), so the A applies THIS cell. Done on the A, or when the mode closed.
template <class Rd>
uint32_t AcceptBits(Rd rd, uint32_t mixin, Open mode, int want, bool& done) {
  const uint32_t page = mixin - kPageMixin;
  if (OpenMode(rd, page) != mode || rd(mixin + kPressWord)) {  // (the player pressed this tick: no A)
    done = true;
    return 0;
  }
  const uint32_t pick = mode == Open::kPalette ? kPickPalette : mode == Open::kPreset ? kPickPreset : kPickThird;
  if (int(rd(page + pick)) != want) return 0;
  done = true;
  return kAcceptBit;
}

// Slider k of row `row` (rows [page+1008] .. [page+1012]), -1 when the row is no slider.
template <class Rd>
int SliderOfRow(Rd rd, uint32_t page, int row) {
  const int first = int(rd(page + kSliderFirstRow)), last = int(rd(page + kSliderLastRow));
  const int k = row - first;
  return k >= 0 && k <= last - first && k < kMaxSliders ? k : -1;
}

// The slider bar's hit rectangle: the bar element's box (its y range, its centre) widened to the full bar, 122 layout units.
inline Box BarRect(const Box& b) {
  Box r;
  if (!b.set) return r;
  const float cx = (b.x0 + b.x1) / 2, half = kBarUnits * kLayoutToScreen / 2;
  r.x0 = cx - half, r.x1 = cx + half, r.y0 = b.y0, r.y1 = b.y1, r.set = true;
  return r;
}
// The value under screen x on the bar `r` (BarRect): the inverse of sub_833D1A28's step (122 / (max - min) layout units per value),
// rounded to the nearest and clamped to [min, max].
inline int SliderValue(const Box& r, float ux, int vmin, int vmax) {
  if (!r.set || vmax <= vmin) return vmin;
  const float units = (ux - r.x0) / kLayoutToScreen;  // layout units from the bar's left edge
  const float step = kBarUnits / float(vmax - vmin);   // the game's page+1328+4k
  const float v = float(vmin) + units / step;
  const int i = int(std::floor(v + 0.5f));
  return i < vmin ? vmin : i > vmax ? vmax : i;
}

}  // namespace wwe2k14::mouse_editor

#ifndef WWE_MOUSE_EDITOR_PURE
// ---------------------------------------------------------------- the live part (guest reads, the armed steps, the game-thread setter)
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "frame_stats.h"
#include "guest_call.h"
#include "input_script.h"
#include "mouse_hit.h"
#include "mouse_layout.h"
#include "mouse_press.h"

REX_EXTERN(__imp__sub_833D1C20);

namespace wwe2k14::mouse_editor {

static_assert(kPressWord == mouse_press::kPressWord && kUpBit == mouse_press::kUp && kAcceptBit == mouse_press::kAccept);
constexpr uint32_t kSeqPtr = 0x839400F8, kSeqIdOffset = 48, kSeqVtable = 0x821B94BC, kSeqThreads = 77, kSeqPage = 80;
constexpr uint32_t kThreadsPages[] = {0x821BA660, 0x821BAF00, 0x821BAD68, 0x821BA998, kColourThreads};
constexpr uint32_t kPageLayout = 656, kPageRecord = 448;

inline uint32_t Rd(uint32_t a) { return mouse_hit::Word(a); }

// The open Threads page, 0 when the Threads sequence (id 77, vtable 0x821B94BC) has none of its five classes open.
inline uint32_t ThreadsPage() {
  const uint32_t holder = Rd(kSeqPtr), seq = holder ? Rd(holder) : 0;
  if (!seq || Rd(seq) != kSeqVtable || Rd(seq + kSeqIdOffset) != kSeqThreads) return 0;
  const uint32_t page = Rd(seq + kSeqPage), vt = page ? Rd(page) : 0;
  for (uint32_t k : kThreadsPages)
    if (vt == k) return page;
  return 0;
}

// The draw place an element is entered from: the record node's, or (an element in a child group) that group's.
inline mouse_layout::Place PlaceOf(uint32_t X, uint32_t rec, uint32_t e) {
  const mouse_layout::Place c = mouse_layout::EnterNode(mouse_layout::Root(), rec);
  const uint32_t kids = rec ? Rd(rec + mouse_layout::kNodeChildren) : 0;
  const uint32_t n = rec ? Rd(rec + mouse_layout::kNodeChildCount) : 0;
  (void)X;
  if (kids && e >= kids && e < kids + mouse_layout::kElemStride * n) return c;
  return mouse_layout::GroupHolding(c, rec, e);
}
inline Box BoxOfElement(uint32_t P, uint32_t e) {
  Box b;
  const uint32_t X = Rd(P + kPageLayout), rec = mouse_layout::Record(X, int32_t(Rd(P + kPageRecord)));
  if (!X || !rec || !e) return b;
  const mouse_hit::Rect r = mouse_layout::LeafBox(PlaceOf(X, rec, e), e);
  return Box{r.x0, r.y0, r.x1, r.y1, r.set};
}

// The one aim of the armed steps (UI thread writes, game thread reads).
struct Aim {
  std::atomic<uint32_t> page{0};
  std::atomic<int> want{-1};
  std::atomic<int> mode{0};
  std::atomic<bool> click{false};
};
inline Aim& A() {
  static Aim a;
  return a;
}

inline uint32_t RowStep(uint32_t m, bool& done) {
  return RowBits(Rd, m, A().want.load(), A().click.load(), done);
}
inline uint32_t AcceptStep(uint32_t m, bool& done) {
  return AcceptBits(Rd, m, Open(A().mode.load()), A().want.load(), done);
}
inline uint32_t ChildStep(uint32_t m, bool& done) {
  (void)m;
  const uint32_t page = A().page.load();
  bool at = false;
  const uint32_t bits = ChildBits(Rd, page, Open(A().mode.load()), A().want.load(), at, done);
  if (at && A().click.load()) mouse_press::Arm(page + kPageMixin, &AcceptStep);  // the page's A, once it holds this cell
  return bits;
}

inline void NoteOnce(bool& flag, const char* what, uint32_t page) {
  if (flag) return;
  flag = true;
  REXLOG_INFO("[wwe2k14][mouse] editor page {:08X}: {} [L]", page, what);
}

// Slider k's bar element [page+1268+4k] as its centre line (LeafBox's place and height arithmetic without its width; CentreLine).
inline Box BarBox(uint32_t P, int k) {
  const uint32_t X = Rd(P + kPageLayout), rec = mouse_layout::Record(X, int32_t(Rd(P + kPageRecord)));
  const uint32_t e = Rd(P + kSliderBarElem + 4 * uint32_t(k));
  if (!X || !rec || !e) return Box{};
  const mouse_layout::Place c = PlaceOf(X, rec, e);
  if (!c.ok || mouse_layout::Byte(e + mouse_layout::kElAnchor) != mouse_layout::kAnchorCentre) return Box{};
  using mouse_layout::Float;
  const float x = c.x + Float(e + mouse_layout::kElOffX) + Float(e + mouse_layout::kElX) * c.sx;
  const float y = c.y + Float(e + mouse_layout::kElOffY) + Float(e + mouse_layout::kElY) * c.sy;
  const float h = Float(e + mouse_layout::kElH) * Float(e + mouse_layout::kElSy) * Float(e + mouse_layout::kElRunSy) * c.sy;
  return CentreLine(x, y, h);
}

// The slider whose bar is under the point: k, the row it sits on, and its value there; false when none.
inline bool SliderAt(uint32_t P, float ux, float uy, int& k, int& row, int& value) {
  if (!IsColourClass(Rd(P))) return false;
  const int first = int(Rd(P + kSliderFirstRow)), last = int(Rd(P + kSliderLastRow));
  for (int i = 0; i <= last - first && i < kMaxSliders; ++i) {
    const Box bar = BarRect(BarBox(P, i));
    if (!bar.Contains(ux, uy)) continue;
    static bool said = false;
    NoteOnce(said, "slider bar = element [page+1268+4k] centred, 122 layout units wide; integer values", P);
    k = i, row = first + i;
    value = SliderValue(bar, ux, int(Rd(P + kSliderMin + 4 * uint32_t(i))), int(Rd(P + kSliderMax + 4 * uint32_t(i))));
    return true;
  }
  return false;
}
// The palette cell under the point while the palette mode is open, -1 when none.
inline int PaletteCellAt(uint32_t P, float ux, float uy) {
  const uint32_t X = Rd(P + kPageLayout);
  Box cells[kPaletteCells];
  for (int i = 0; i < kPaletteCells; ++i) cells[i] = BoxOfElement(P, mouse_layout::Element(X, kFirstPaletteElement + i));
  return CellAt(cells, kPaletteCells, ux, uy);
}

// A pending slider set (UI thread arms, the game thread's fill of the page mixin runs it once).
struct SetReq {
  std::atomic<uint32_t> page{0};
  std::atomic<int> k{0};
  std::atomic<int> value{0};
  std::atomic<uint64_t> stamp{0};
  std::atomic<bool> pending{false};
};
inline SetReq& S() {
  static SetReq s;
  return s;
}

// UI thread. `click` false = hover. Returns true when the point is on something of the editor (the caller stops there).
inline bool OnPage(uint32_t P, float ux, float uy, bool click) {
  if (!P) return false;
  const Open mode = OpenMode(Rd, P);
  Aim& a = A();
  if (!click && HoverWaits(a.click.load(), mouse_press::Live(P + kPageMixin), mouse_press::Live(Rd(P + kChildPtr)))) return true;
  if (mode == Open::kPalette && Rd(P + kChildPtr)) {
    const int cell = PaletteCellAt(P, ux, uy);
    if (cell < 0) return false;
    static bool said = false;
    NoteOnce(said, "the child mixin at [page+1536] is assumed ticked while its mode is open", P);
    a.page = P, a.want = cell, a.mode = int(mode), a.click = click;
    mouse_press::Arm(Rd(P + kChildPtr), &ChildStep);
    return true;
  }
  if (mode != Open::kNone) return false;  // the 2-D field (not covered), the strips (no rects), or nothing: the game holds the row
  int k = 0, row = -1, value = 0;
  const bool slider = SliderAt(P, ux, uy, k, row, value);  // the only rows with a known rect (the header's NOT COVERED)
  if (!slider || row < 0) return false;
  if (slider && click) {
    SetReq& s = S();
    s.page = P, s.k = k, s.value = value, s.stamp = g_guest_frame.load(std::memory_order_relaxed);
    s.pending = true;
  }
  a.page = P, a.want = row, a.mode = 0, a.click = click && !slider;  // a slider's click sets the value; the row only follows
  mouse_press::Arm(P + kPageMixin, &RowStep);
  return true;
}
inline bool OnMove(float ux, float uy) { return OnPage(ThreadsPage(), ux, uy, false); }
inline bool OnClick(float ux, float uy) { return OnPage(ThreadsPage(), ux, uy, true); }

// Game thread, after the fill of mixin `m` for pad `pad` (mouse_press.h's hook passes its ctx / base): the slider set, once.
inline void OnFillGame(uint32_t m, uint32_t pad, PPCContext& ctx, uint8_t* base) {
  SetReq& s = S();
  if (!s.pending.load(std::memory_order_acquire)) return;
  const uint32_t page = s.page.load();
  if (m != page + kPageMixin || pad != uint32_t(g_mouse_user.load(std::memory_order_relaxed))) return;
  if (g_guest_frame.load(std::memory_order_relaxed) > s.stamp.load() + mouse_press::kExpireFrames) {
    s.pending = false;  // armed long ago: never fires on a later visit
    return;
  }
  if (!s.pending.exchange(false)) return;
  // The page is still a colour page with no sub-mode open and k is still one of its sliders (a page freed and another class built
  // at the same address must not get this call: sub_833D1C20 is called directly, it is slot 48 of the colour classes only).
  const int k = s.k.load();
  if (!IsColourClass(Rd(page)) || OpenMode(Rd, page) != Open::kNone ||
      SliderOfRow(Rd, page, int(Rd(page + kSliderFirstRow)) + k) != k)
    return;
  scene_director::Caller call(ctx, base);
  call(__imp__sub_833D1C20, {page, uint64_t(uint32_t(k)), uint64_t(uint32_t(s.value.load()))});  // vslot 48: store + redraw
}

}  // namespace wwe2k14::mouse_editor
#endif  // WWE_MOUSE_EDITOR_PURE
