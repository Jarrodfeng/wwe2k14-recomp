// S103 B2 / S111 CAALOGO2: the share of a texture's top-mip texels whose alpha is below 255. Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// Pure: std + asset_model.h only (no pac.h, so no stb_image.h): the loader (jboy.h LoadJboy) and the created arena's paint bind (scene_live\car_paint.h Apply) share it.
// Moved unchanged out of jboy.h (S111 CAALOGO2): car_paint.h recomputes the share on the game's painted picture, and it is included where stb_image.h is not.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "asset_model.h"

namespace assets {

// S103 B2: the share (0..1) of a texture's top-mip texels whose alpha is below 255 (0 = alpha-free: BC1 without punch-through, or an alpha channel that is all 255). BC1 counts its 1-bit
// punch-through (colour0 <= colour1, index 3). Used for ONE decision (front_end.cpp): an arena part whose output alpha includes this texture's alpha (Variant::out_alpha 2) is tested + blended like the
// game's arena class when the share is > 0; an alpha-free one is not (the game's test + blend is then a no-op: a 360 habit, CLAUDE.md rule 6).
inline float AlphaClearShare(const Texture& t) {
  const size_t px = size_t(std::max(t.width, 1u)) * std::max(t.height, 1u);
  size_t below = 0, n = 0;
  if (t.format == TexFormat::kBC1 || t.format == TexFormat::kBC2 || t.format == TexFormat::kBC3) {
    const size_t blocks = size_t((std::max(t.width, 1u) + 3) / 4) * ((std::max(t.height, 1u) + 3) / 4);
    const size_t bs = t.format == TexFormat::kBC1 ? 8 : 16;
    if (blocks == 0 || t.data.size() < blocks * bs) return 0.f;
    n = blocks * 16;
    for (size_t b = 0; b < blocks; ++b) {
      const uint8_t* q = &t.data[b * bs];
      if (t.format == TexFormat::kBC1) {
        const unsigned c0 = q[0] | (q[1] << 8), c1 = q[2] | (q[3] << 8);
        if (c0 <= c1) {
          const uint32_t idx = q[4] | (q[5] << 8) | (q[6] << 16) | (uint32_t(q[7]) << 24);
          for (int i = 0; i < 16; ++i) below += ((idx >> (2 * i)) & 3) == 3;
        }
      } else if (t.format == TexFormat::kBC2) {
        for (int i = 0; i < 16; ++i) below += ((q[i / 2] >> (4 * (i & 1))) & 15) != 15;
      } else {
        const unsigned a0 = q[0], a1 = q[1];
        uint64_t bits = 0;
        for (int i = 0; i < 6; ++i) bits |= uint64_t(q[2 + i]) << (8 * i);
        for (int i = 0; i < 16; ++i) {
          const unsigned ix = unsigned((bits >> (3 * i)) & 7);
          unsigned v;
          if (ix == 0) v = a0;
          else if (ix == 1) v = a1;
          else if (a0 > a1) v = ((8 - ix) * a0 + (ix - 1) * a1) / 7;
          else if (ix == 6) v = 0;
          else if (ix == 7) v = 255;
          else v = ((6 - ix) * a0 + (ix - 1) * a1) / 5;
          below += v < 255;
        }
      }
    }
  } else if (t.format == TexFormat::kB8G8R8A8 || t.format == TexFormat::kR8G8B8A8) {
    if (t.data.size() < px * 4) return 0.f;
    n = px;
    for (size_t i = 0; i < px; ++i) below += t.data[i * 4 + 3] != 255;
  } else if (t.format == TexFormat::kB4G4R4A4) {
    if (t.data.size() < px * 2) return 0.f;
    n = px;
    for (size_t i = 0; i < px; ++i) below += (t.data[i * 2 + 1] >> 4) != 15;
  }
  return n ? float(double(below) / double(n)) : 0.f;
}

}  // namespace assets
