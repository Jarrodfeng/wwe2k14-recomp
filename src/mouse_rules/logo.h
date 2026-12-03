// logo: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once
#include "../mouse_colour_field.h"  // S114 PAINTPICK: the picker's value-field model (pure)
// S114 MS_LOGO (docs\research\s114\MS_LOGO.md): Create a Logo's slot grid. The canvas (painting, zoom / pan) is parked for its own session.
namespace wwe2k14::mouse_logo {
// The grid object (ctor sub_833CF878): its mixin at +28 (vt 0x821BCB20), row +48 of 2, column +64 of 5, both wrap; a column wrap
// turns the page (post-move sub_833D08A0), so the row uses edge_paging. P = [grid + 308] is the paint page; its layout [P + 44] is
// /MLYE/PTLI, where cell k = row x 5 + col is the frame element 9 + k (wideuse001 _01.._10; the grid draw sub_833A7360 colours it).
inline constexpr uint32_t kGridVtable = 0x821BCBF8, kGridMixinOff = 28, kGridPaintPage = 308, kPaintLayout = 44;
inline constexpr int32_t kGridFirst = 9, kGridRowStep = 5, kGridColStep = 1;
// S114 PAINTMENUS (docs\research\s114\PAINTMENUS.md): the Paint Tool's menus the core drives as plain rows. Both hold the paint
// page P = obj_get_word8([0x839BFC8C]) or its layout themselves; PTLI is [P + 44].
// SELECT CANVAS SIZE (ctor sub_833CC6C8): mixin +28, row +48 of 2 (wraps), P at +288. Its slot 16 (sub_833CC858) hands the row to
// sub_833A4D80 (P + 15896) and the draw sub_833A6758 highlights label 117 + row; the row bands are 115 / 116 (record 180).
inline constexpr uint32_t kSizeVtable = 0x821BC688, kSizeMixinOff = 28, kSizePaintPage = 288;
inline constexpr int32_t kSizeFirst = 117, kSizeBandFirst = 115;
// The text tool's font picker (ctor sub_833CC980): mixin +44, row +64 of 4, column +80 of 5 (both wrap), layout [P + 44] at +308;
// its slot 1 (sub_833CD5F0) highlights element 288 + 5 x row + col.
inline constexpr uint32_t kFontVtable = 0x821BC81C, kFontMixinOff = 44, kFontLayout = 308;
inline constexpr int32_t kFontFirst = 288, kFontRowStep = 5, kFontColStep = 1;
// S114 MOUSECORE3 (docs\research\s114\MOUSECORE3.md, the rows of PAINTMENUS): two Paint Tool menus whose objects hold no pointer
// to the paint page P = [[0x839BFC8C] + 8] (obj_get_word8 of the paint manager): their cells are elements of PTLI [P + 44], read
// through Cells::layout_global + layout_via.
namespace mr = ::wwe2k14::mouse_mixin_page_rules;
inline constexpr uint32_t kPaintMgr = 0x839BFC8C, kPaintMgrPage = 8;
// The tools panel (ctor sub_833C97C8, vt 0x821BC1D0, mixin +28): rows +48 of 4, columns +64 of 3, both wrap. Its per-frame slot 16
// (sub_833C9970) makes the tool {0..8, 9, 9, 9}[3 row + col] and puts the column back while the row is 3 (ACCEPT); the draw
// sub_833A5D18 highlights table 0x821B9D34[tool]: tools 0..8 = PTLI 150 + tool, 9 = 149 (ACCEPT).
inline constexpr uint32_t kToolsVtable = 0x821BC1D0, kToolsMixinOff = 28;
inline constexpr int32_t kToolsFirst = 150, kToolsRowStep = 3, kToolsColStep = 1, kToolsAcceptRow = 3, kToolsAccept = 149;
inline int ToolsElement(mr::Reader, const mr::Rule&, uint32_t, int col, int row) {
  return row < kToolsAcceptRow ? kToolsFirst + kToolsRowStep * row + kToolsColStep * col : kToolsAccept;
}
// ACCEPT is every column of row 3 and the game holds the column there: its target column is the cursor's own (no column walk).
inline int ToolsTarget(mr::Reader rd, const mr::Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (!col_axis) return row;
  return row == kToolsAcceptRow ? int(int32_t(rd(obj + mr::kMCol))) : col;
}
inline constexpr mr::Adapter kToolsAdapter{.target = &ToolsTarget, .element = &ToolsElement};
// The walk leaves the ACCEPT row before it moves the column (row_first).
inline constexpr mr::Cells kToolsCells{.layout_off = kPaintLayout, .first = kToolsFirst, .row_step = kToolsRowStep,
                                       .col_step = kToolsColStep, .settled = true, .layout_via = kPaintMgrPage,
                                       .layout_global = kPaintMgr, .row_first = true};
// The LT side menu (ctor sub_833CF378, vt 0x821BCA48, itself the mixin): 6 wrapping rows; the draw sub_833A61F0 colours PTLI
// 205 + P+15900 (the row, set by the activate sub_833A4E10) in the paint state P+15676 == 5.
inline constexpr uint32_t kSideVtable = 0x821BCA48;
inline constexpr int32_t kSideFirst = 205;
inline constexpr mr::Cells kSideCells{.layout_off = kPaintLayout, .first = kSideFirst, .row_step = 1, .col_step = 0, .settled = true,
                                      .layout_via = kPaintMgrPage, .layout_global = kPaintMgr};
// S114 PAINTPICK (docs\research\s114\PAINTPICK.md): the Paint Tool's hue / saturation picker. The paint colour object
// C = [[0x839BFC8C] + 20] (class 0x821BA400, itself an input mixin) holds hue +256, saturation +260 and value +264 (0..255).
// While its input word +216 is 2 its per-frame sub_833AA900 steps hue / saturation from the left stick (sub_833AA2B0: plain
// stores, clamped 0..255), the value from the held UP / DOWN bits (sub_833AA4F0: a store, then the square's texture rebuilt by
// sub_833A9DD0), and hands the colour to the paint page every frame (sub_833AA148 -> P+15768 / +15772); the draw sub_833A2DA0
// (paint state P+15676 == 3) places the cursor PTLI 183 / 184 at x = H / 255 x 132 - 66, y = S / 255 x 56 - 37 (layout units,
// times the context scale). The pointer's place over that travel is the value: src\mouse_colour_field.h's model.
namespace cf = ::wwe2k14::mouse_colour_field;
inline constexpr uint32_t kColourVtable = 0x821BA400, kColourMgr = 20, kColourInput = 216, kColourInputOn = 2;
inline constexpr uint32_t kColourHue = 256, kColourSat = 260, kColourVal = 264, kColourTexture = 0x833A9DD0;
inline constexpr uint32_t kPaintState = 15676, kPaintStatePicker = 3, kPaintHue = 15768, kPaintSat = 15772;
inline constexpr int32_t kPickerCursor = 183, kPickerMax = 255, kPickerWheelStep = 8;
inline constexpr float kPickerStepX = 132.0f / 255.0f, kPickerBaseX = -66.0f, kPickerStepY = 56.0f / 255.0f, kPickerBaseY = -37.0f;
inline constexpr float kPickerMargin = 2.0f;  // layout units past the cursor's travel that still take a click (the frame is 136 x 60)
// The travel: its origin (layout units: the cursor's centre where the draw's place is 0) and the context scale.
struct PickerGeo {
  float ox = 0, oy = 0, sx = 1, sy = 1;
  bool ok = false;
};
inline cf::Axis PickerAxis(bool y, float scale) {
  return y ? cf::Axis{kPickerStepY * scale, kPickerBaseY * scale, 0, kPickerMax}
           : cf::Axis{kPickerStepX * scale, kPickerBaseX * scale, 0, kPickerMax};
}
// From the cursor's drawn box (screen), its own layout size (+20 x +12 x +132 / +24 x +16 x +136; the context scale is the drawn
// size over it, 0 = unknown: scale 1) and the hue / saturation it was drawn with.
inline PickerGeo PickerGeoFrom(float x0, float y0, float x1, float y1, float lw, float lh, int32_t h, int32_t s) {
  PickerGeo g;
  if (!(x1 > x0 && y1 > y0) || !std::isfinite(x0 + y0 + x1 + y1)) return g;
  const float sx = lw > 0 ? (x1 - x0) / (lw * cf::kLayoutToScreen) : 1.0f;
  const float sy = lh > 0 ? (y1 - y0) / (lh * cf::kLayoutToScreen) : 1.0f;
  if (!(sx > 0 && sy > 0 && std::isfinite(sx) && std::isfinite(sy))) return g;
  g.sx = sx, g.sy = sy;
  g.ox = (x0 + x1) * 0.5f / cf::kLayoutToScreen - cf::Offset(PickerAxis(false, sx), h);
  g.oy = (y0 + y1) * 0.5f / cf::kLayoutToScreen - cf::Offset(PickerAxis(true, sy), s);
  g.ok = true;
  return g;
}
// The hue / saturation under the screen point (ux, uy); false off the travel and its margin unless `clamp` (a drag keeps the
// edge value past it).
inline bool PickerValuesAt(const PickerGeo& g, float ux, float uy, bool clamp, int32_t& h, int32_t& s) {
  if (!g.ok) return false;
  const cf::Axis ax = PickerAxis(false, g.sx), ay = PickerAxis(true, g.sy);
  const cf::Box b = cf::FieldBox(ax, ay, g.ox, g.oy);
  if (!b.set) return false;
  const float mx = kPickerMargin * g.sx * cf::kLayoutToScreen, my = kPickerMargin * g.sy * cf::kLayoutToScreen;
  if (!clamp && (ux < b.x0 - mx || ux > b.x1 + mx || uy < b.y0 - my || uy > b.y1 + my)) return false;
  bool okx = false, oky = false;
  h = cf::ValueAt(ax, ux / cf::kLayoutToScreen - g.ox, okx);
  s = cf::ValueAt(ay, uy / cf::kLayoutToScreen - g.oy, oky);
  return okx && oky;
}
// The value +264 after `detents` wheel notches (+ = down, towards the player: darker), held to 0..255.
inline int32_t PickerValueAfterWheel(int32_t v, int detents) {
  const int64_t n = int64_t(v) - int64_t(detents) * kPickerWheelStep;
  return int32_t(n < 0 ? 0 : n > kPickerMax ? kPickerMax : n);
}
}  // namespace wwe2k14::mouse_logo
