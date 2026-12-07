// S112 lane BCASTC (docs\research\s112\BCASTC.md): BC1 / BC2 / BC3 blocks re-encoded as ASTC 4x4 (LDR, UNORM) on the CPU at upload, for a device
// that cannot sample BC but samples ASTC (Mali, Xclipse, Adreno 6xx, PowerVR: docs\research\gpu_matrix_s93.md). 8 bits a texel in GPU memory and
// texture reads, where the RGBA8 decode (bc_decode.h) costs 32. Our own encoder, written from the block layout of the Khronos Data Format
// Specification (ASTC chapter: block mode, integer sequence encoding, colour endpoint mode 12, void extent). The unit tools\bc\bc_astc_check.py decodes
// every block it makes with an independent decoder (Mesa's ASTC decoder, MIT, read from thirdparty\mesa by the test only, never built into the game)
// and compares it with bc_decode.h's BC decode.
//
// The target of every block is bc_decode.h's 16 decoded texels (the GPU's BC decode up to its 565 rounding). Per block:
//   * one colour (alpha included): a void-extent block, exact.
//   * alpha the same in all 16 texels (every BC1 block without a transparent texel, most BC2 / BC3 blocks): one plane, CEM 12 (RGBA direct),
//     8-bit endpoints = the BC colour endpoints, weights = the BC indices: 4-colour blocks 2-bit weights (0, 21, 43, 64 of 64), BC1 3-colour blocks
//     3-level weights (0, 32, 64). Each endpoint channel then moves by up to one level where that lowers its largest error (ASTC's 1/3 points are
//     21/64 and 43/64). Within 1 level of the BC decode after the GPU's rounding (the unit's bar).
//   * alpha varies over one colour: one plane driven by alpha: 8-level weights + 192-level endpoints, or 16-level + 48-level (BC2's 16 alpha levels),
//     the smaller squared error; the colour stays one value.
//   * colour and alpha both vary (BC3 soft alpha, BC2): two planes (colour; alpha as plane 2), CEM 12, the best by squared error of
//     3-level weights + 128-level endpoints, 4-level + 48-level, 5-level + 16-level. Lossy: ASTC spends 19 of its 128 bits on the header, BC3 none.
//   The colour of a texel whose BC alpha is 0 is not traded against visible texels (it still gets the nearest colour its block can give).
//   * BC1 punch-through (index 3 = transparent black beside visible texels), first the exact forms (EmitPunch): the BC decode gives such a texel
//     (0, 0, 0, 0) and bilinear filtering mixes that colour into a cut-out's edge, so it is carried exactly where one ASTC 4x4 block can. Visible texels
//     of one colour: one partition from (0, 0, 0, 0) to (c, 255). A transparent set that is one of the 2-partition patterns (PartitionSeeds): that
//     partition CEM 4 at 0, the other CEM 8 through the BC colours. Any other: two planes, the BC indices as the colour weights (visible texels within
//     1 level), a transparent texel at the point of the block's colour line nearest black.
// Every fit evaluates the block's DISTINCT texels once each, weighted by how many texels share them (Distinct): a BC block has at most 4 colours.
// S115 ASTCDEVCHECK (docs\research\s115\ASTCDEVCHECK.md): the ONE encoder again (the GPU copy, rdr_bc_astc.comp, is removed). Every block mode it makes is a legal
// LDR encoding of the spec (the note's item 0, table by mode). It runs off the render thread on the renderer's encode pool, in block ranges (ConvertRange), and its
// output is kept for good in the player's ASTC cache (astc_cache.h), keyed by kOutputVersion below. Made faster with the same output bytes (Refine / TotalError from
// per-level sums, ChooseWeights' values once per level, whole-word bit puts): ~1.7x on the player's arena and wrestler textures.
// Std only (the unit includes this file, bc_decode.h and api.h only).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "bc_decode.h"

namespace rdr::bc::astc {

inline bool Convertible(Format f) { return f == Format::BC1 || f == Format::BC2 || f == Format::BC3; }

// S115 ASTCDEVCHECK: the encoder's OUTPUT version, the ASTC cache's key (astc_cache.h: a player's cached levels stay valid across app updates while it stands).
// Bumped ONLY when this file's output bytes change, and then together with kOutputGolden: tools\bc\astc_cache_unit.cpp encodes bc_astc_selfcheck.h MakeSet and
// fails while the FNV-64 of its blocks differs from kOutputGolden, so an output change cannot land without the bump, and a speed-up that keeps the bytes keeps
// every player's cache.
inline constexpr uint32_t kOutputVersion = 1;
inline constexpr uint64_t kOutputGolden = 0xc2a8da7cb41d3184ull;   // the original S112 encoder's output too (the S115 speed-up kept every byte)
inline size_t ConvertedBytes(uint32_t w, uint32_t h) { return size_t((w + 3) / 4) * ((h + 3) / 4) * 16; }

namespace detail {

// An integer-sequence range: (3 if trits, 5 if quints, else 1) << bits levels.
struct Range {
  uint8_t trits, quints, bits;
};
constexpr Range kW3{1, 0, 0}, kW4{0, 0, 2}, kW5{0, 1, 0}, kW8{0, 0, 3}, kW16{0, 0, 4};   // weight ranges used
enum EndpointRange { kE16, kE48, kE128, kE192, kE256, kEndpointRanges };
constexpr Range kEndpointRange[kEndpointRanges] = {{0, 0, 4}, {1, 0, 4}, {0, 0, 7}, {1, 0, 6}, {0, 0, 8}};

inline int Levels(Range r) { return (r.trits ? 3 : r.quints ? 5 : 1) << r.bits; }
inline int SequenceBits(Range r, int n) { return (n * 8 * r.trits + 4) / 5 + (n * 7 * r.quints + 2) / 3 + n * r.bits; }

// A weight's value (0..64) from its encoded level, for the ranges above (the spec's weight unquantisation).
inline int WeightValue(Range r, int v) {
  if (r.trits && !r.bits) return v * 32;
  if (r.quints && !r.bits) return v * 16;
  int w = 0;
  if (r.bits == 2) w = v | v << 2 | v << 4;
  else if (r.bits == 3) w = v | v << 3;
  else if (r.bits == 4) w = v >> 2 | v << 2;
  return w > 32 ? w + 1 : w;
}

// An endpoint's value (0..255) from its encoded level, for the ranges above (the spec's colour unquantisation: bit replication, or the trit form).
inline int EndpointValue(Range r, int v) {
  if (!r.trits && !r.quints) {
    int shift = 8 - r.bits, out = v << shift;
    while (shift > 0) {
      shift -= r.bits;
      out |= shift >= 0 ? v << shift : v >> -shift;
    }
    return out & 255;
  }
  const int a = (v & 1) ? 0x1FF : 0, d = v >> r.bits;
  int b, c;
  if (r.bits == 4) {
    const int t = (v >> 1) & 7;
    b = t | t << 6, c = 22;
  } else {  // 6 bits
    b = ((v & 0x3E) << 3) | ((v >> 5) & 1), c = 5;
  }
  const int t = (d * c + b) ^ a;
  return (a & 0x80) | (t >> 2);
}

// The levels of an endpoint range in ascending value: value by encoded level, the encoded level at each rank, and the rank nearest to each 0..255.
struct EndpointTable {
  int levels = 0;
  uint8_t value[256] = {}, at_rank[256] = {}, nearest[256] = {};
};
inline const EndpointTable& Endpoints(int which) {
  static const auto tables = [] {
    struct All {
      EndpointTable t[kEndpointRanges];
    } all;
    for (int e = 0; e < kEndpointRanges; ++e) {
      EndpointTable& t = all.t[e];
      t.levels = Levels(kEndpointRange[e]);
      for (int v = 0; v < t.levels; ++v) t.value[v] = uint8_t(EndpointValue(kEndpointRange[e], v)), t.at_rank[v] = uint8_t(v);
      for (int i = 1; i < t.levels; ++i)  // insertion sort of the levels by value
        for (int j = i; j > 0 && t.value[t.at_rank[j - 1]] > t.value[t.at_rank[j]]; --j) {
          const uint8_t s = t.at_rank[j];
          t.at_rank[j] = t.at_rank[j - 1], t.at_rank[j - 1] = s;
        }
      for (int x = 0; x < 256; ++x) {
        int best = 0;
        for (int k = 1; k < t.levels; ++k) {
          const int d = t.value[t.at_rank[k]] - x, db = t.value[t.at_rank[best]] - x;
          if (d * d < db * db) best = k;
        }
        t.nearest[x] = uint8_t(best);
      }
    }
    return all;
  }();
  return tables.t[which];
}

// The spec's trit block (8 bits -> 5 trits) and quint block (7 bits -> 3 quints) decodes; the encoder inverts them.
inline void TritsOf(int T, int t[5]) {
  int C;
  if (((T >> 2) & 7) == 7) {
    C = (((T >> 5) & 7) << 2) | (T & 3), t[4] = 2, t[3] = 2;
  } else {
    C = T & 0x1F;
    if (((T >> 5) & 3) == 3) t[4] = 2, t[3] = (T >> 7) & 1;
    else t[4] = (T >> 7) & 1, t[3] = (T >> 5) & 3;
  }
  if ((C & 3) == 3) {
    const int c3 = (C >> 3) & 1;
    t[2] = 2, t[1] = (C >> 4) & 1, t[0] = (c3 << 1) | (((C >> 2) & 1) & (c3 ^ 1));
  } else if (((C >> 2) & 3) == 3) {
    t[2] = 2, t[1] = 2, t[0] = C & 3;
  } else {
    const int c1 = (C >> 1) & 1;
    t[2] = (C >> 4) & 1, t[1] = (C >> 2) & 3, t[0] = (c1 << 1) | ((C & 1) & (c1 ^ 1));
  }
}
inline void QuintsOf(int Q, int q[3]) {
  const int q0b = Q & 1, q3b = (Q >> 3) & 1, q4b = (Q >> 4) & 1;
  if (((Q >> 1) & 3) == 3 && ((Q >> 5) & 3) == 0) {
    q[2] = (q0b << 2) | ((q4b & (q0b ^ 1)) << 1) | (q3b & (q0b ^ 1)), q[1] = 4, q[0] = 4;
    return;
  }
  int C;
  if (((Q >> 1) & 3) == 3) q[2] = 4, C = (((Q >> 3) & 3) << 3) | ((((Q >> 6) & 1) ^ 1) << 2) | ((((Q >> 5) & 1) ^ 1) << 1) | q0b;
  else q[2] = (Q >> 5) & 3, C = Q & 0x1F;
  if ((C & 7) == 5) q[1] = 4, q[0] = (C >> 3) & 3;
  else q[1] = (C >> 3) & 3, q[0] = C & 7;
}
struct IseTables {
  uint8_t trit[243] = {}, quint[125] = {};   // the smallest block value for each trit / quint combination (trailing zeros then leave the dropped bits 0)
};
inline const IseTables& Ise() {
  static const IseTables tables = [] {
    IseTables x;
    bool seen_t[243] = {}, seen_q[125] = {};
    for (int T = 0; T < 256; ++T) {
      int t[5];
      TritsOf(T, t);
      const int k = t[0] + 3 * t[1] + 9 * t[2] + 27 * t[3] + 81 * t[4];
      if (k < 243 && !seen_t[k]) seen_t[k] = true, x.trit[k] = uint8_t(T);
    }
    for (int Q = 0; Q < 128; ++Q) {
      int q[3];
      QuintsOf(Q, q);
      const int k = q[0] + 5 * q[1] + 25 * q[2];
      if (k < 125 && !seen_q[k]) seen_q[k] = true, x.quint[k] = uint8_t(Q);
    }
    return x;
  }();
  return tables;
}

// S115 ASTCDEVCHECK: whole-word puts (the same bits as the old bit-by-bit loop: the low n bits of value ORed in at pos; n <= 32, pos + n <= 128).
struct Bits128 {
  uint64_t w[2] = {0, 0};
  void Put(int pos, uint32_t value, int n) {
    if (n <= 0) return;
    const uint64_t v = uint64_t(value) & ((uint64_t(1) << n) - 1);
    const int at = pos & 63, word = pos >> 6;
    w[word] |= v << at;
    if (at + n > 64) w[word + 1] |= v >> (64 - at);
  }
  int Get(int pos) const { return int((w[pos >> 6] >> (pos & 63)) & 1); }
  // The first `n` bits of `src` ORed in from bit `pos` (pos + n <= 128).
  void PutBits(int pos, const Bits128& src, int n) {
    uint64_t lo = src.w[0], hi = src.w[1];
    if (n < 64) lo &= (uint64_t(1) << n) - 1, hi = 0;
    else if (n < 128) hi &= (uint64_t(1) << (n - 64)) - 1;
    if (pos >= 64) w[1] |= lo << (pos - 64);
    else if (pos > 0) w[0] |= lo << pos, w[1] |= (hi << pos) | (lo >> (64 - pos));
    else w[0] |= lo, w[1] |= hi;
  }
};
inline uint64_t Reverse64(uint64_t v) {
  v = ((v >> 1) & 0x5555555555555555ull) | ((v & 0x5555555555555555ull) << 1);
  v = ((v >> 2) & 0x3333333333333333ull) | ((v & 0x3333333333333333ull) << 2);
  v = ((v >> 4) & 0x0F0F0F0F0F0F0F0Full) | ((v & 0x0F0F0F0F0F0F0F0Full) << 4);
  v = ((v >> 8) & 0x00FF00FF00FF00FFull) | ((v & 0x00FF00FF00FF00FFull) << 8);
  v = ((v >> 16) & 0x0000FFFF0000FFFFull) | ((v & 0x0000FFFF0000FFFFull) << 16);
  return (v >> 32) | (v << 32);
}

// `n` encoded values of range `r` as an integer sequence, written from bit `pos` of `out` upward; returns the bits written. The last trit / quint
// block is cut to the sequence's length (its padding values are 0, so the cut bits are 0).
inline int PutSequence(Bits128& out, int pos, Range r, const uint8_t* v, int n) {
  const int total = SequenceBits(r, n);
  Bits128 tmp;
  int at = 0;
  const uint32_t mask = (1u << r.bits) - 1;
  const auto put = [&](uint32_t value, int bits) { tmp.Put(at, value, bits), at += bits; };
  if (r.trits) {
    for (int i = 0; i < n; i += 5) {
      uint32_t m[5] = {};
      int t[5] = {};
      for (int k = 0; k < 5 && i + k < n; ++k) m[k] = v[i + k] & mask, t[k] = v[i + k] >> r.bits;
      const uint32_t T = Ise().trit[t[0] + 3 * t[1] + 9 * t[2] + 27 * t[3] + 81 * t[4]];
      put(m[0], r.bits), put(T & 3, 2), put(m[1], r.bits), put((T >> 2) & 3, 2), put(m[2], r.bits), put((T >> 4) & 1, 1), put(m[3], r.bits), put((T >> 5) & 3, 2),
          put(m[4], r.bits), put(T >> 7, 1);
    }
  } else if (r.quints) {
    for (int i = 0; i < n; i += 3) {
      uint32_t m[3] = {};
      int q[3] = {};
      for (int k = 0; k < 3 && i + k < n; ++k) m[k] = v[i + k] & mask, q[k] = v[i + k] >> r.bits;
      const uint32_t Q = Ise().quint[q[0] + 5 * q[1] + 25 * q[2]];
      put(m[0], r.bits), put(Q & 7, 3), put(m[1], r.bits), put((Q >> 3) & 3, 2), put(m[2], r.bits), put(Q >> 5, 2);
    }
  } else {
    for (int i = 0; i < n; ++i) put(v[i], r.bits);
  }
  out.PutBits(pos, tmp, total);
  return total;
}

inline void Store(const Bits128& b, uint8_t out[16]) {
  for (int i = 0; i < 16; ++i) out[i] = uint8_t(b.w[i >> 3] >> (8 * (i & 7)));
}

// A one-colour block (void extent, LDR, no extent coordinates): each channel c * 257 of 65535, i.e. exactly c of 255.
inline void EmitConstant(const uint8_t c[4], uint8_t out[16]) {
  Bits128 b;
  b.w[0] = 0xFFFFFFFFFFFFFDFCull;   // bits 0-8 = 1 1111 1100 (void extent), bit 9 = 0 (LDR), bits 10-11 = 1, coordinates all ones
  b.w[1] = uint64_t(c[0] * 257u) | uint64_t(c[1] * 257u) << 16 | uint64_t(c[2] * 257u) << 32 | uint64_t(c[3] * 257u) << 48;
  Store(b, out);
}

// The decoder's UNORM16 value of a channel: endpoints e0, e1 (0..255, expanded to 16 bits as e * 257), weight w (0..64).
inline int Lerp16(int e0, int e1, int w) { return (e0 * 257 * (64 - w) + e1 * 257 * w + 32) >> 6; }

// The block's distinct texels: target RGBA (and forced weight level, when the weights are given), how many of the 16 texels share each, and each
// texel's distinct index. Every error below is a sum over distinct texels times their count: the same numbers as over all 16, in a quarter of the
// work for a BC block (at most 4 colours, times the alpha values).
struct Texels {
  int n = 0;
  uint8_t px[16][4] = {};
  uint8_t count[16] = {}, forced[16] = {}, of[16] = {};
};
inline void Distinct(const uint8_t px[16][4], const uint8_t* forced, Texels& t) {
  t.n = 0;
  for (int i = 0; i < 16; ++i) {
    int k = 0;
    while (k < t.n && !(std::memcmp(t.px[k], px[i], 4) == 0 && (!forced || t.forced[k] == forced[i]))) ++k;
    if (k == t.n) std::memcpy(t.px[k], px[i], 4), t.forced[k] = forced ? forced[i] : 0, t.count[k] = 0, ++t.n;
    ++t.count[k], t.of[i] = uint8_t(k);
  }
}

// One single-partition CEM 12 block being fitted. Channel c's endpoints are ranks lo[c] / hi[c] of the endpoint table; plane(c) is 0, or 1 for
// alpha in a two-plane block. lvl[p][k] = distinct texel k's encoded weight level on plane p; wval[l] = level l's weight (0..64).
struct Fit {
  bool dual = false;
  Range wr{};
  int er = kE256;
  int lo[4] = {}, hi[4] = {};
  uint8_t lvl[2][16] = {};
  uint8_t wval[16] = {};
  int64_t error = 0;
};
inline void SetRanges(Fit& f, bool dual, Range wr, int er) {
  f.dual = dual, f.wr = wr, f.er = er;
  for (int l = 0; l < Levels(wr); ++l) f.wval[l] = uint8_t(WeightValue(wr, l));
}

inline int Plane(const Fit& f, int c) { return f.dual && c == 3 ? 1 : 0; }
// How much a channel's error counts: the colour of a texel whose target alpha is 0 counts nothing (not traded against visible texels).
inline int Counts(const Texels& t, int k, int c) { return c < 3 && t.px[k][3] == 0 ? 0 : 1; }

// A channel's counted squared error; `minimax`: the largest error first, then the squared error (one key: largest << 40 + squared, both fit).
inline int64_t ChannelError(const Fit& f, const Texels& t, int c, int lo_rank, int hi_rank, bool minimax) {
  const EndpointTable& e = Endpoints(f.er);
  const int e0 = e.value[e.at_rank[lo_rank]], e1 = e.value[e.at_rank[hi_rank]], p = Plane(f, c);
  int64_t sum = 0, most = 0;
  for (int k = 0; k < t.n; ++k) {
    if (!Counts(t, k, c)) continue;
    const int64_t d = Lerp16(e0, e1, f.wval[f.lvl[p][k]]) - t.px[k][c] * 257;
    sum += d * d * t.count[k], most = d * d > most * most ? (d < 0 ? -d : d) : most;
  }
  return minimax ? (most << 40) + sum : sum;
}

// Each texel's weight level per plane: the level nearest its target over the plane's channels (every channel counts here). S115 ASTCDEVCHECK: each level's decoded value
// per channel is made once (levels x 4), not once per texel; the sums and the choice are the same integers as before.
inline void ChooseWeights(Fit& f, const Texels& t) {
  const EndpointTable& e = Endpoints(f.er);
  const int levels = Levels(f.wr);
  int value[16][4];
  for (int c = 0; c < 4; ++c) {
    const int e0 = e.value[e.at_rank[f.lo[c]]], e1 = e.value[e.at_rank[f.hi[c]]];
    for (int l = 0; l < levels; ++l) value[l][c] = Lerp16(e0, e1, f.wval[l]);
  }
  for (int p = 0; p <= int(f.dual); ++p) {
    const int c0 = p ? 3 : 0, c1 = f.dual && !p ? 3 : 4;   // the plane's channels (Plane): one plane all four; two planes colour, then alpha
    for (int k = 0; k < t.n; ++k) {
      int target[4];
      for (int c = 0; c < 4; ++c) target[c] = t.px[k][c] * 257;
      int64_t best = -1;
      for (int l = 0; l < levels; ++l) {
        int64_t sum = 0;
        for (int c = c0; c < c1; ++c) {
          const int64_t d = value[l][c] - target[c];
          sum += d * d;
        }
        if (best < 0 || sum < best) best = sum, f.lvl[p][k] = uint8_t(l);
      }
    }
  }
}

// Each endpoint channel (the first `channels`) moves by up to one rank (both ends) where that lowers its counted error (`minimax`: the largest
// first); the weights stay. A channel whose counted targets are all one value moves both ends together (it stays one value).
// S115 ASTCDEVCHECK: Refine's channel error from per-level sums. The counted texels of one weight level share the decoded value L, so their squared error is
// N L^2 - 2 L S + Q (N texels, S the sum of their targets, Q the sum of the targets squared, each times its count) and their largest error is at the level's smallest
// or largest target: the same integers as ChannelError's texel loop (exact int64 arithmetic), for `levels` steps a candidate instead of one per distinct texel.
struct LevelSums {
  int levels = 0;
  int64_t n[16] = {}, s[16] = {}, q[16] = {};
  int lo[16] = {}, hi[16] = {};
};
inline void SumLevels(const Fit& f, const Texels& t, int c, LevelSums& a) {
  const int p = Plane(f, c);
  a.levels = Levels(f.wr);
  for (int l = 0; l < a.levels; ++l) a.n[l] = a.s[l] = a.q[l] = 0, a.lo[l] = 1 << 30, a.hi[l] = -1;
  for (int k = 0; k < t.n; ++k) {
    if (!Counts(t, k, c)) continue;
    const int l = f.lvl[p][k], v = t.px[k][c] * 257;
    a.n[l] += t.count[k], a.s[l] += int64_t(v) * t.count[k], a.q[l] += int64_t(v) * v * t.count[k];
    a.lo[l] = v < a.lo[l] ? v : a.lo[l], a.hi[l] = v > a.hi[l] ? v : a.hi[l];
  }
}
inline int64_t LevelError(const Fit& f, const LevelSums& a, int lo_rank, int hi_rank, bool minimax) {
  const EndpointTable& e = Endpoints(f.er);
  const int e0 = e.value[e.at_rank[lo_rank]], e1 = e.value[e.at_rank[hi_rank]];
  int64_t sum = 0, most = 0;
  for (int l = 0; l < a.levels; ++l) {
    if (!a.n[l]) continue;
    const int64_t L = Lerp16(e0, e1, f.wval[l]);
    sum += a.n[l] * L * L - 2 * L * a.s[l] + a.q[l];
    const int64_t d0 = L - a.lo[l], d1 = a.hi[l] - L, d = (d0 < 0 ? -d0 : d0) > (d1 < 0 ? -d1 : d1) ? (d0 < 0 ? -d0 : d0) : (d1 < 0 ? -d1 : d1);
    most = d > most ? d : most;
  }
  return minimax ? (most << 40) + sum : sum;
}

inline void Refine(Fit& f, const Texels& t, bool minimax, int channels = 4) {
  const int top = Endpoints(f.er).levels - 1;
  LevelSums a;
  for (int c = 0; c < channels; ++c) {
    bool flat = f.lo[c] == f.hi[c];
    for (int k = 0, first = -1; flat && k < t.n; ++k) {
      if (!Counts(t, k, c)) continue;
      if (first < 0) first = t.px[k][c];
      flat = t.px[k][c] == first;
    }
    SumLevels(f, t, c, a);
    int best_lo = f.lo[c], best_hi = f.hi[c];
    int64_t best = LevelError(f, a, best_lo, best_hi, minimax);
    for (int dl = -1; dl <= 1; ++dl)
      for (int dh = -1; dh <= 1; ++dh) {
        const int l = f.lo[c] + dl, h = f.hi[c] + dh;
        if ((!dl && !dh) || (flat && dl != dh) || l < 0 || h < 0 || l > top || h > top) continue;
        const int64_t e = LevelError(f, a, l, h, minimax);
        if (e < best) best = e, best_lo = l, best_hi = h;
      }
    f.lo[c] = best_lo, f.hi[c] = best_hi;
  }
}

inline int64_t TotalError(const Fit& f, const Texels& t) {
  int64_t sum = 0;
  LevelSums a;
  for (int c = 0; c < 4; ++c) SumLevels(f, t, c, a), sum += LevelError(f, a, f.lo[c], f.hi[c], false);
  return sum;
}

// Fits a block from starting endpoints lo / hi (0..255 per channel). `forced` (single plane) keeps the distinct texels' given weights instead of
// choosing them, and its endpoints are refined for the smallest largest error (the exact class's bar is per texel).
inline Fit FitBlock(const Texels& t, bool dual, Range wr, int er, const int lo[4], const int hi[4], bool forced) {
  Fit f;
  SetRanges(f, dual, wr, er);
  const EndpointTable& e = Endpoints(er);
  for (int c = 0; c < 4; ++c) f.lo[c] = e.nearest[lo[c]], f.hi[c] = e.nearest[hi[c]];
  if (forced) std::memcpy(f.lvl[0], t.forced, 16);
  else ChooseWeights(f, t);
  Refine(f, t, forced);
  if (!forced) ChooseWeights(f, t);
  f.error = TotalError(f, t);
  return f;
}

// The block mode's 11 bits: a 4x4 weight grid (the layout row "D H B B A A R0 0 0 R2 R1" with A = 2, B = 0), weight range R / H, D = two planes.
inline uint32_t BlockMode(const Fit& f) {
  int R = 4, H = 0;
  if (f.wr.trits) R = 3;
  else if (f.wr.quints) R = 5;
  else if (f.wr.bits == 3) R = 7;
  else if (f.wr.bits == 4) R = 4, H = 1;
  return (f.dual ? 1u << 10 : 0u) | uint32_t(H) << 9 | 2u << 5 | uint32_t(R & 1) << 4 | uint32_t(R >> 1);
}

// The decoder swaps the endpoints (and blue-contracts them) when the second's R + G + B is below the first's (CEM 8 and 12): order them so it never
// does. All the weight ranges used are symmetric (level L-1-l weighs 64 - w), so the swap with every weight mirrored decodes the same values.
inline void OrderEndpoints(Fit& f) {
  const EndpointTable& t = Endpoints(f.er);
  int s0 = 0, s1 = 0;
  for (int c = 0; c < 3; ++c) s0 += t.value[t.at_rank[f.lo[c]]], s1 += t.value[t.at_rank[f.hi[c]]];
  if (s1 >= s0) return;
  for (int c = 0; c < 4; ++c) {
    const int s = f.lo[c];
    f.lo[c] = f.hi[c], f.hi[c] = s;
  }
  const int levels = Levels(f.wr);
  for (int p = 0; p < 2; ++p)
    for (int k = 0; k < 16; ++k) f.lvl[p][k] = uint8_t(levels - 1 - f.lvl[p][k]);
}

// The weights from bit 127 downward (texel order, a two-plane block interleaved per texel); returns the bits they take.
// plant 1 (the unit's planted twin): the weights in reversed texel order.
inline int PutWeights(Bits128& b, const Fit& f, const Texels& t, int plant) {
  uint8_t wt[32];
  const int planes = f.dual ? 2 : 1;
  for (int i = 0; i < 16; ++i) {
    const int texel = plant == 1 ? 15 - i : i;
    for (int p = 0; p < planes; ++p) wt[i * planes + p] = f.lvl[p][t.of[texel]];
  }
  Bits128 w;
  const int wbits = PutSequence(w, 0, f.wr, wt, 16 * planes);
  b.w[0] |= Reverse64(w.w[1]), b.w[1] |= Reverse64(w.w[0]);   // bit i of the sequence at bit 127 - i (the sequence's bits past wbits are 0)
  return wbits;
}

// The block's bits: the block mode; one partition; CEM 12 at bits 13-16; the 8 endpoint values (R0 R1 G0 G1 B0 B1 A0 A1) from bit 17; the weights;
// a two-plane block's colour component selector (3 = alpha) just below the weights.
inline void Emit(Fit f, const Texels& t, uint8_t out[16], int plant) {
  OrderEndpoints(f);
  const EndpointTable& e = Endpoints(f.er);
  Bits128 b;
  b.Put(0, BlockMode(f), 11);
  b.Put(13, 12, 4);
  uint8_t ep[8];
  for (int c = 0; c < 4; ++c) ep[2 * c] = e.at_rank[f.lo[c]], ep[2 * c + 1] = e.at_rank[f.hi[c]];
  PutSequence(b, 17, kEndpointRange[f.er], ep, 8);
  const int wbits = PutWeights(b, f, t, plant);
  if (f.dual) b.Put(128 - wbits - 2, 3, 2);
  Store(b, out);
}

// The spec's 2-partition pattern of a 4x4 block (the partition hash; z = 0, a small block's coordinates doubled): texel (x, y)'s partition, 0 or 1.
inline uint32_t Hash52(uint32_t p) {
  p ^= p >> 15, p -= p << 17, p += p << 7, p += p << 4, p ^= p >> 5, p += p << 16, p ^= p >> 7, p ^= p >> 3, p ^= p << 6, p ^= p >> 17;
  return p;
}
inline int Partition2(int seed, int x, int y) {
  x <<= 1, y <<= 1;
  const uint32_t rnum = Hash52(uint32_t(seed + 1024));
  const int sh1 = (seed & 1) ? ((seed & 2) ? 4 : 5) : 5, sh2 = (seed & 1) ? 5 : ((seed & 2) ? 4 : 5);
  const auto sq = [&](int shift) { const uint32_t s = (rnum >> shift) & 0xF; return s * s; };
  const uint32_t a = ((sq(0) >> sh1) * x + (sq(4) >> sh2) * y + (rnum >> 14)) & 0x3F, b = ((sq(8) >> sh1) * x + (sq(12) >> sh2) * y + (rnum >> 10)) & 0x3F;
  return a >= b ? 0 : 1;
}
// By 16-bit texel mask (bit i = texel i): 0 when no 2-partition pattern is that set, else 0x8000 | partition << 10 | seed, the seed whose
// partition `partition` is exactly the set. Built once.
inline const std::vector<uint16_t>& PartitionSeeds() {
  static const std::vector<uint16_t> table = [] {
    std::vector<uint16_t> t(65536, 0);
    for (int seed = 0; seed < 1024; ++seed) {
      uint32_t m = 0;
      for (int i = 0; i < 16; ++i) m |= uint32_t(Partition2(seed, i & 3, i >> 2)) << i;
      if (m == 0 || m == 0xFFFF) continue;
      if (!t[m]) t[m] = uint16_t(0x8000 | 1 << 10 | seed);
      if (!t[m ^ 0xFFFF]) t[m ^ 0xFFFF] = uint16_t(0x8000 | seed);
    }
    return t;
  }();
  return table;
}

// A 2-partition block: partition `clear` CEM 4 (luminance + alpha) with all four values 0, i.e. (0, 0, 0, 0) at every weight; the other CEM 8
// (RGB direct, alpha 255) from f's colour endpoints. Bits: block mode; partitions - 1 = 1 at 11-12; the seed at 13-22; the CEM field at 23-28 =
// base class 1 (selector 2), one C bit per partition (CEM 8 = class 2: C = 1), M0 = 0; M1 (2 bits just below the weights) = 0, both CEMs being the
// first of their class; the 10 endpoint values (CEM 4: L0 L1 A0 A1; CEM 8: R0 R1 G0 G1 B0 B1) by partition from bit 29; the weights.
inline void EmitTwoPartition(Fit f, const Texels& t, int seed, int clear, uint8_t out[16], int plant) {
  OrderEndpoints(f);
  const EndpointTable& e = Endpoints(f.er);
  Bits128 b;
  b.Put(0, BlockMode(f), 11);
  b.Put(11, 1, 2);
  b.Put(13, uint32_t(seed), 10);
  b.Put(23, 2, 2);
  b.Put(25 + (1 - clear), 1, 1);
  uint8_t ep[10];
  int n = 0;
  for (int p = 0; p < 2; ++p) {
    if (p == clear) {
      for (int k = 0; k < 4; ++k) ep[n++] = e.at_rank[e.nearest[0]];
    } else {
      for (int c = 0; c < 3; ++c) ep[n++] = e.at_rank[f.lo[c]], ep[n++] = e.at_rank[f.hi[c]];
    }
  }
  PutSequence(b, 29, kEndpointRange[f.er], ep, 10);
  PutWeights(b, f, t, plant);
  Store(b, out);
}

// A BC1 punch-through block (index 3 = (0, 0, 0, 0) beside visible texels). The exact forms first:
//   * the visible texels one colour c: one partition, CEM 12, 3-level weights, 8-bit endpoints (0, 0, 0, 0) and (c, 255): exact.
//   * the transparent set a 2-partition pattern: EmitTwoPartition, the visible partition's weights the BC indices (3-level: 0, 32, 64 of 64) and its
//     128-level endpoints refined from the BC colours for the smallest largest error (within 1 level).
// 3-level weights are the fewest a 4x4 grid allows (a block's weights take at least 24 bits; 2-level would take 16).
// Else two planes: colour weights the BC indices, the same 128-level endpoints refined the same way (within 1 level); alpha 0 / 255 exact on plane
// 2; a transparent texel's colour the point of the line nearest black (one partition cannot hold black and two other colours unless all three
// are on one line). plant 2 (the unit's planted twin): the exact forms are skipped.
inline void EmitPunch(const uint8_t px[16][4], const uint8_t pal[16][4], uint32_t idx, uint8_t out[16], int plant) {
  uint32_t mask = 0;
  int first = -1;
  bool one = true;
  for (int p = 0; p < 16; ++p) {
    if (px[p][3] == 0) {
      mask |= 1u << p;
      continue;
    }
    if (first < 0) first = p;
    one = one && std::memcmp(px[p], px[first], 3) == 0;
  }
  Texels t;
  if (one && plant != 2) {
    Distinct(px, nullptr, t);
    Fit f;
    SetRanges(f, false, kW3, kE256);
    const EndpointTable& e = Endpoints(kE256);
    for (int c = 0; c < 4; ++c) f.lo[c] = e.nearest[0], f.hi[c] = e.nearest[c < 3 ? px[first][c] : 255];
    for (int k = 0; k < t.n; ++k) f.lvl[0][k] = t.px[k][3] ? 2 : 0;
    return Emit(f, t, out, plant);
  }
  static constexpr uint8_t kThree[4] = {0, 2, 1, 0};   // BC 3-colour indices 0, 1, 2 -> weights 0, 64, 32; index 3 (transparent) set below
  uint8_t forced[16];
  for (int p = 0; p < 16; ++p) forced[p] = kThree[(idx >> (2 * p)) & 3];
  Distinct(px, forced, t);
  const uint16_t seed = plant != 2 ? PartitionSeeds()[mask] : 0;
  Fit f;
  SetRanges(f, !seed, kW3, kE128);
  const EndpointTable& e = Endpoints(kE128);
  for (int c = 0; c < 3; ++c) f.lo[c] = e.nearest[pal[0][c]], f.hi[c] = e.nearest[pal[1][c]];
  f.lo[3] = e.nearest[0], f.hi[3] = e.nearest[255];
  std::memcpy(f.lvl[0], t.forced, 16);
  for (int k = 0; k < t.n; ++k) f.lvl[1][k] = t.px[k][3] ? 2 : 0;
  Refine(f, t, true, 3);   // the colour of a transparent texel counts nothing (Counts): only the visible texels
  if (seed) return EmitTwoPartition(f, t, seed & 0x3FF, (seed >> 10) & 1, out, plant);
  for (int k = 0; k < t.n; ++k) {   // two planes: a transparent texel's colour weight, the level nearest black
    if (t.px[k][3]) continue;
    int64_t best = -1;
    for (int l = 0; l < 3; ++l) {
      int64_t sum = 0;
      for (int c = 0; c < 3; ++c) {
        const int64_t d = Lerp16(e.value[e.at_rank[f.lo[c]]], e.value[e.at_rank[f.hi[c]]], f.wval[l]);
        sum += d * d;
      }
      if (best < 0 || sum < best) best = sum, f.lvl[0][k] = uint8_t(l);
    }
  }
  Emit(f, t, out, plant);
}

// One BC block (8 bytes BC1, 16 BC2 / BC3) -> one ASTC 4x4 block.
inline void ConvertBlock(Format f, const uint8_t* b, uint8_t out[16], int plant) {
  uint8_t px[16][4] = {};
  const uint8_t* cb = f == Format::BC1 ? b : b + 8;
  bc::detail::Colour(cb, f == Format::BC1, px);
  if (f == Format::BC2) {
    for (int p = 0; p < 16; ++p) px[p][3] = uint8_t(((b[p / 2] >> (4 * (p & 1))) & 15) * 17);
  } else if (f == Format::BC3) {
    uint8_t a[16];
    bc::detail::Ramp(b, a);
    for (int p = 0; p < 16; ++p) px[p][3] = a[p];
  }
  bool alpha_one = true, colour_one = true;
  for (int p = 1; p < 16; ++p) {
    alpha_one = alpha_one && px[p][3] == px[0][3];
    colour_one = colour_one && px[p][0] == px[0][0] && px[p][1] == px[0][1] && px[p][2] == px[0][2];
  }
  if (alpha_one && colour_one) return EmitConstant(px[0], out);
  // The palette: the colour block decoded with texels 0-3 set to indices 0-3.
  uint8_t pal[16][4] = {};
  const uint8_t probe[8] = {cb[0], cb[1], cb[2], cb[3], 0xE4, 0, 0, 0};
  bc::detail::Colour(probe, f == Format::BC1, pal);
  const bool three = f == Format::BC1 && uint32_t(cb[0] | cb[1] << 8) <= uint32_t(cb[2] | cb[3] << 8);
  const uint32_t idx = uint32_t(cb[4] | cb[5] << 8 | cb[6] << 16 | uint32_t(cb[7]) << 24);
  Texels t;
  if (alpha_one) {
    // The BC indices as the weights: 4-colour 0, 1, 2, 3 -> 0, 64, 21, 43 of 64; 3-colour 0, 1, 2 -> 0, 64, 32 (index 3 is not in such a block).
    static constexpr uint8_t kFour[4] = {0, 3, 1, 2}, kThree[4] = {0, 2, 1, 2};
    uint8_t forced[16];
    for (int p = 0; p < 16; ++p) forced[p] = (three ? kThree : kFour)[(idx >> (2 * p)) & 3];
    Distinct(px, forced, t);
    const int lo[4] = {pal[0][0], pal[0][1], pal[0][2], px[0][3]}, hi[4] = {pal[1][0], pal[1][1], pal[1][2], px[0][3]};
    return Emit(FitBlock(t, false, three ? kW3 : kW4, kE256, lo, hi, true), t, out, plant);
  }
  // Alpha varies in a BC1 block only through index 3 of a 3-colour block: the punch-through texels (0, 0, 0, 0).
  if (f == Format::BC1) return EmitPunch(px, pal, idx, out, plant);
  Distinct(px, nullptr, t);
  int amin = 255, amax = 0;
  for (int p = 0; p < 16; ++p) amin = px[p][3] < amin ? px[p][3] : amin, amax = px[p][3] > amax ? px[p][3] : amax;
  Fit best;
  bool have = false;
  const auto consider = [&](const Fit& c) {
    if (!have || c.error < best.error) best = c, have = true;
  };
  if (colour_one) {
    const int lo[4] = {px[0][0], px[0][1], px[0][2], amin}, hi[4] = {px[0][0], px[0][1], px[0][2], amax};
    consider(FitBlock(t, false, kW8, kE192, lo, hi, false));
    consider(FitBlock(t, false, kW16, kE48, lo, hi, false));
  } else {
    const int lo[4] = {pal[0][0], pal[0][1], pal[0][2], amin}, hi[4] = {pal[1][0], pal[1][1], pal[1][2], amax};
    consider(FitBlock(t, true, kW3, kE128, lo, hi, false));
    consider(FitBlock(t, true, kW4, kE48, lo, hi, false));
    consider(FitBlock(t, true, kW5, kE16, lo, hi, false));
  }
  Emit(best, t, out, plant);
}

}  // namespace detail

// S115 ASTCDEVCHECK: blocks [first, first + count) of a level (the encode pool's range); dst = the level's block `first`. A block the source lacks becomes
// transparent black.
inline void ConvertRange(Format f, const uint8_t* src, size_t src_bytes, size_t first, size_t count, uint8_t* dst, int plant = 0) {
  const size_t bs = rdr::bc::BlockBytes(f), have = src_bytes / bs;
  static constexpr uint8_t kClear[4] = {0, 0, 0, 0};
  for (size_t n = first; n < first + count; ++n) {
    uint8_t block[16];
    if (n < have) detail::ConvertBlock(f, src + n * bs, block, plant);
    else detail::EmitConstant(kClear, block);
    std::memcpy(dst + (n - first) * 16, block, 16);
  }
}

// Converts one level (width x height texels; tightly packed BC blocks in `src`, `src_bytes` long) into ASTC 4x4 blocks in `dst` (ConvertedBytes
// long; written once, never read: it may be write-combined staging memory). A block the source lacks becomes transparent black: returns false then.
inline bool Convert(Format f, const uint8_t* src, size_t src_bytes, uint32_t w, uint32_t h, uint8_t* dst, int plant = 0) {
  const size_t blocks = size_t((w + 3) / 4) * ((h + 3) / 4);
  ConvertRange(f, src, src_bytes, 0, blocks, dst, plant);
  return src_bytes / rdr::bc::BlockBytes(f) >= blocks;
}

// S115 ASTCDEVCHECK review: what a level shows while the encode pool makes it (renderer_parts\astc_encode.inc AstcLevel, a cache miss): each block as ONE colour, the
// mean of its 16 texels as bc_decode.h decodes them (the colour weighted by alpha, so a cut-out's transparent texels do not darken its edge; alpha the plain mean), in a
// void-extent block: the texture at a quarter of its resolution, never a hole. A block the encoder makes one colour gets the very bytes Convert gives it (the mean of
// one value is that value). A block the source lacks: transparent black, as Convert. ~16 texel reads a block, on the caller (as the RGBA8 path's whole decode was).
inline void PreviewRange(Format f, const uint8_t* src, size_t src_bytes, size_t first, size_t count, uint8_t* dst) {
  const size_t bs = rdr::bc::BlockBytes(f), have = src_bytes / bs;
  for (size_t n = first; n < first + count; ++n) {
    uint8_t mean[4] = {0, 0, 0, 0};
    if (n < have) {
      const uint8_t* b = src + n * bs;
      uint8_t px[16][4] = {};
      bc::detail::Colour(f == Format::BC1 ? b : b + 8, f == Format::BC1, px);
      if (f == Format::BC2) {
        for (int p = 0; p < 16; ++p) px[p][3] = uint8_t(((b[p / 2] >> (4 * (p & 1))) & 15) * 17);
      } else if (f == Format::BC3) {
        uint8_t a[16];
        bc::detail::Ramp(b, a);
        for (int p = 0; p < 16; ++p) px[p][3] = a[p];
      }
      uint32_t sa = 0, sw[3] = {0, 0, 0}, s[3] = {0, 0, 0};
      for (int p = 0; p < 16; ++p) {
        const uint32_t a = px[p][3];
        sa += a;
        for (int c = 0; c < 3; ++c) sw[c] += a * px[p][c], s[c] += px[p][c];
      }
      for (int c = 0; c < 3; ++c) mean[c] = uint8_t(sa ? (sw[c] + sa / 2) / sa : (s[c] + 8) / 16);
      mean[3] = uint8_t((sa + 8) / 16);
    }
    detail::EmitConstant(mean, dst + (n - first) * 16);
  }
}

}  // namespace rdr::bc::astc
