// wwe2k14 - S113 LOGOSCALE (docs\research\s113\LOGOSCALE.md): the rule of the Create a Superstar logo / layer size, pure (no SDK
// includes; unit test tools\tests\logo_scale_test.cpp). The hooks are src\logo_scale.h.
//
// A layer's two size values (width, height) are ONE BYTE each in the 88-byte layer record (+17 / +18) and in the saved layer record.
// The game caps them at the upper bound of row 8 of its slider-range table (lo 0, hi 210), in four places: the two record setters, the
// placement copy sub_822D8A30 and the placement tool's per-frame step. The same row also turns a stored size into the drawn scale (value / 210 x 3.0, no clamp), so the
// table's 210 is the UNIT of the size (210 = 3.0x) as well as the cap. We keep the unit (every saved creation draws exactly as before) and
// move the cap to the field's own range: a byte, 255 (= 3.64x). Above 255 the byte would wrap to a tiny logo, so 255 is the real bound.
#pragma once

#include <cstdint>

namespace wwe2k14::logo_scale {

inline constexpr uint32_t kScaleRow = 8;              // the row of the game's slider-range table that holds the size (lo 0, hi 210)
inline constexpr uint32_t kRangeTable = 0x835DE958u;  // the table: 16-byte rows {int lo, int hi, float lo, float hi}
inline constexpr uint32_t kScaleRowLo = kRangeTable + 16u * kScaleRow;  // row 8's lo word
inline constexpr int32_t kFieldMax = 255;             // the stored size is one byte
inline constexpr uint32_t kOffWidth = 17, kOffHeight = 18;  // the two size bytes of the layer record

// S113 LOGOEDIT (docs\research\s113\LOGOEDIT.md): Create a Logo's transform step sub_833CDF50 bounds its two float stretch scales by
// row 8's float hi (3.0), fetched through sub_822D57B0. The scales are never stored (the result is baked into pixels) and the resampler
// divides by them with the output clipped to the canvas, so nothing above needs a bound: the hi handed to the step becomes +infinity
// (these bits). The step's own 0.05 floor stays (zero and below divide by zero / mirror the picture).
inline constexpr uint32_t kEditorScaleHiBits = 0x7F800000u;  // +infinity, IEEE single

// S113 LOGOMAP (docs\research\s113\LOGOMAP.md): Create an Arena's logo scale step sub_83382A18 bounds a logo's two percent scales by the
// cap sub_822AAF90 answers (200, or 100 for most stock / player logo kinds). The scales are u16 in the live and the saved record, the load
// copies them unclamped and the rasteriser divides by them over a target-sized picture, so the cap becomes the u16's own bound. The step's
// 25 % floor is its own constant and stays.
inline constexpr int32_t kArenaScaleMax = 65535;

// The size value kept: the game's lower bound (row 8's lo), the byte's range above. Equal to the game's own clamp for every value up
// to the game's cap (210); larger values are kept up to 255 instead of being cut to 210.
inline int32_t Clamp(int32_t v, int32_t lo) {
  if (v < lo) v = lo;
  if (v > kFieldMax) v = kFieldMax;
  return v;
}

}  // namespace wwe2k14::logo_scale
