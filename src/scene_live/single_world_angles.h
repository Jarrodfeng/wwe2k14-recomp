// The world the game gives a crowd single whose seat byte e+25 is 128 or more (S112 ERFRONT, docs\research\s112\ERFRONT.md). Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// PURE: no game, SDK or renderer includes (crowd_latch_reader.h ReadSingles uses it; the crowd snapshot unit reaches it through that reader and checks it against its own oracle).
//
// The single people's draw sub_8276E7B0 takes this branch for the fans a concession-weapon match's seat text marks (w): the seat attribute table 0x835E4BF0 gives those
// seats 0xFF in the byte the seat parser sub_8250ECC0 copies to e+25. sub_82C334A8 -> sub_82C330D8 builds the rotation rows from the three angles at e+80 (e+84 is the yaw the
// update sub_8276E468 turns toward the nearest wrestler); the draw then stores row 3 from the manager's table matrix (the one the kind-2 world copies whole).
// AnglesRotation is sub_82C330D8's matrix, row-vector (v' = v x M), with the fused multiply-adds where the listing has them:
//   row 0 = (cy cz, cy sz, -sy, 0)
//   row 1 = (sx sy cz - cx sz, cx cz + sx sy sz, sx cy, 0)
//   row 2 = (cx sy cz + sx sz, cx sy sz - sx cz, cx cy, 0)
//   row 3 = (0, 0, 0, 1)
// The game's sine / cosine is its own series (sub_82C32590); std::sin / std::cos may differ from it by an ulp [L].
#pragma once
#include <cmath>

namespace rdr_scene::live::crowd::latch {

inline void AnglesRotation(const float a[3], float m[16]) {
  const float sx = std::sin(a[0]), sy = std::sin(a[1]), sz = std::sin(a[2]);
  const float cx = std::cos(a[0]), cy = std::cos(a[1]), cz = std::cos(a[2]);
  const float sxsy = sx * sy, cxsy = cx * sy;
  m[0] = cy * cz, m[1] = sz * cy, m[2] = -sy, m[3] = 0.f;
  m[4] = std::fma(cz, sxsy, -(sz * cx)), m[5] = std::fma(cz, cx, sz * sxsy), m[6] = cy * sx, m[7] = 0.f;
  m[8] = std::fma(sz, sx, cz * cxsy), m[9] = std::fma(sz, cxsy, -(cz * sx)), m[10] = cy * cx, m[11] = 0.f;
  m[12] = 0.f, m[13] = 0.f, m[14] = 0.f, m[15] = 1.f;
}

}  // namespace rdr_scene::live::crowd::latch
