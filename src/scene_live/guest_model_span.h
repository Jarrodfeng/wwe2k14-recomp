// The guest model reader's count checks against guest memory (S113 OURCAPS, docs\research\s113\OURCAPS.md). Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// Pure: the standard library only (the reader's same-folder rule, tools\scene\guest_model_unit.py L2).
//
// A model's part count ([m+372]) and its override-entry count are the game's own words: the model build stores the file's mesh count and allocates every per-part array for exactly
// that many parts (sub_82BDB460); the vertex buffers themselves are sized from each mesh record (sub_82BD7790). The game has no part cap. A count read from freed or reused memory is
// refused by the guest memory it names, never by a number of ours: the LAST entry of every array the reader walks for that count must be readable. This replaces the reader's
// 64-part and 64-override caps (guesses of ours, not the game's format).
#pragma once
#include <cstdint>

namespace rdr_scene::live::guest_model {

// One array the reader walks per entry: its guest address (0 = the model has none: every entry's own read of it fails and is counted, nothing to reach), the distance between
// entries and the bytes the reader reads from the last one (at most 8).
struct PartArray {
  uint32_t base = 0, step = 0, width = 0;
};

// The big-endian word at `a` through the reader's checked read `get(addr, n, dst)`; 0 when unreadable (an absent array).
template <class GetFn>
inline uint32_t ArrayBase(GetFn&& get, uint32_t a) {
  uint8_t b[4];
  if (!get(a, 4u, b)) return 0;
  return (uint32_t(b[0]) << 24) | (uint32_t(b[1]) << 16) | (uint32_t(b[2]) << 8) | b[3];
}

// True when count > 0 and, for every array with a base, the last entry [base + step * (count - 1), + width) lies below 4 GB and is readable through `get`.
template <class GetFn>
inline bool PartArraysReach(GetFn&& get, uint32_t count, const PartArray* arrays, uint32_t n_arrays) {
  if (count == 0) return false;
  for (uint32_t i = 0; i < n_arrays; ++i) {
    const PartArray& a = arrays[i];
    if (!a.base) continue;
    const uint64_t last = uint64_t(a.base) + uint64_t(a.step) * (count - 1u);
    uint8_t buf[8];
    if (a.width == 0 || a.width > sizeof buf || last + a.width > 0x100000000ull) return false;
    if (!get(uint32_t(last), a.width, buf)) return false;
  }
  return true;
}

}  // namespace rdr_scene::live::guest_model
