// cas_values: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

#include <cstdint>

namespace wwe2k14::cas_values_rules {

// S114 CASHELD: the gauges of the two CAS value pages (layout [page + 656] = CASI, MnLayHD p22/7000). Row k's gauge is group
// first group + k: children L cap, centre, R cap (scrolltex _L / _C / _R) and the fill (beta) = elements cap_l + 4k .. cap_l + 3 + 4k.
// The fill runs from 3/4 of the L cap to 1/4 of the R cap (the file: caps 4 units wide at x 0 / end, fill from x 3, the R cap at
// fill end - 1) and the page scales it by value / scale (ATTRIBUTES sub_833F4090: value / 100; HIT POINT RATIO sub_833F32C0:
// value / 55), so the value under x is scale x (x - fill left) / fill width.
struct Gauges {
  uint32_t page_vt;  // the page class (the kRules row's page_vt)
  int rows;          // gauge rows 0 .. rows - 1
  int32_t cap_l;     // row 0's L cap element; row k's = cap_l + 4k, its R cap = cap_l + 2 + 4k
  int scale;         // the value at the fill's right end
};
inline constexpr Gauges kAttributes{0x821C0098, 14, 141, 100};  // groups 7..20 (slider_set3..16 = 2169 + k)
inline constexpr Gauges kHpRatio{0x821BFDE8, 4, 197, 55};       // groups 21..24 (slider_set17..20 = 2277 + k)
inline constexpr int32_t kGaugeStep = 4, kGaugeCapR = 2;

inline const Gauges* GaugesOf(uint32_t page_vt) {
  return page_vt == kAttributes.page_vt ? &kAttributes : page_vt == kHpRatio.page_vt ? &kHpRatio : nullptr;
}

// The value at x on a gauge whose caps were drawn at [l0, l1] / [r0, r1]: 0 at the fill's left end, `scale` at its right end,
// linear, rounded, clamped to 0 .. scale.
inline int GaugeValueAt(float x, float l0, float l1, float r0, float r1, int scale) {
  const float left = l0 + (l1 - l0) * 0.75f, right = r0 + (r1 - r0) * 0.25f;
  if (right <= left || scale <= 0) return 0;
  const float t = (x - left) / (right - left) * float(scale);
  if (t <= 0.f) return 0;
  const int v = int(t + 0.5f);
  return v > scale ? scale : v;
}

}  // namespace wwe2k14::cas_values_rules

// S114 CASREST: the constants / adapter of the rows CASREST adds (ABILITIES, SLIDER overlay, part edit page, option lists).
#include "cas_values_rest.h"
