// S115 ASTCDEVCHECK (docs\research\s115\ASTCDEVCHECK.md): a reference decoder of ASTC 4x4 LDR blocks to UNORM16, written from the Khronos Data Format Specification's
// ASTC chapter (block mode, integer sequence encoding, colour / weight unquantisation, colour endpoint modes, partition hash, weight infill, void extent). The game's
// BC -> ASTC self-check (bc_astc_selfcheck.h, renderer_parts\bc_astc_selfcheck.inc) decodes the CPU encoder's blocks with it and compares the device's own decode of
// the same blocks: a texel the phone decodes otherwise shows there. tools\bc\bc_astc_unit.cpp holds it to Mesa's decoder (the units' independent reference) value for
// value on every block it makes and on random 128-bit blocks (every mode, legal or not).
// The illegal encodings of the spec give the error colour (UNORM16 0xFFFF, 0, 0xFFFF, 0xFFFF) and a non-zero return: a reserved block mode, a weight grid larger than
// the block, more than 64 weights, fewer than 24 or more than 96 weight bits, dual plane with 4 partitions, more than 18 colour endpoint values, too few bits left for
// them, an HDR endpoint mode or an HDR void extent (LDR profile), a void extent whose coordinates are not all ones and not min < max.
// Std only.
#pragma once
#include <cstdint>

namespace rdr::astc_ref {

enum Error : int {
  kOk = 0, kReservedMode, kGridTooBig, kTooManyWeights, kWeightBits, kDualFourPartitions, kEndpointCount, kEndpointBits, kHdrEndpoints, kHdrVoidExtent, kVoidExtentRange,
};

namespace detail {

struct Range {
  int trits, quints, bits;
};
inline int SequenceBits(Range r, int n) { return (n * 8 * r.trits + 4) / 5 + (n * 7 * r.quints + 2) / 3 + n * r.bits; }

// Bits of the block, LSB first; past either end reads 0.
inline uint32_t Bits(const uint8_t b[16], int pos, int n) {
  uint32_t v = 0;
  for (int i = 0; i < n; ++i) {
    const int at = pos + i;
    if (at >= 0 && at < 128) v |= uint32_t((b[at >> 3] >> (at & 7)) & 1) << i;
  }
  return v;
}

inline void Trits(uint32_t T, int t[5]) {
  int C;
  if (((T >> 2) & 7) == 7) {
    C = int(((T >> 5) & 7) << 2 | (T & 3)), t[4] = 2, t[3] = 2;
  } else {
    C = int(T & 0x1F);
    if (((T >> 5) & 3) == 3) t[4] = 2, t[3] = int((T >> 7) & 1);
    else t[4] = int((T >> 7) & 1), t[3] = int((T >> 5) & 3);
  }
  if ((C & 3) == 3) {
    t[2] = 2, t[1] = (C >> 4) & 1, t[0] = ((C >> 3) & 1) << 1 | ((C >> 2) & 1 & ~(C >> 3) & 1);
  } else if (((C >> 2) & 3) == 3) {
    t[2] = 2, t[1] = 2, t[0] = C & 3;
  } else {
    t[2] = (C >> 4) & 1, t[1] = (C >> 2) & 3, t[0] = ((C >> 1) & 1) << 1 | (C & 1 & ~(C >> 1) & 1);
  }
}

inline void Quints(uint32_t Q, int q[3]) {
  const int q0 = int(Q & 1), q3 = int((Q >> 3) & 1), q4 = int((Q >> 4) & 1);
  if (((Q >> 1) & 3) == 3 && ((Q >> 5) & 3) == 0) {
    q[2] = q0 << 2 | (q4 & ~q0 & 1) << 1 | (q3 & ~q0 & 1), q[1] = 4, q[0] = 4;
    return;
  }
  int C;
  if (((Q >> 1) & 3) == 3) q[2] = 4, C = int(((Q >> 3) & 3) << 3 | ((~Q >> 5) & 3) << 1 | (Q & 1));
  else q[2] = int((Q >> 5) & 3), C = int(Q & 0x1F);
  if ((C & 7) == 5) q[1] = 4, q[0] = (C >> 3) & 3;
  else q[1] = (C >> 3) & 3, q[0] = C & 7;
}

// `n` values of range `r` from `bit(i)` (i = 0, 1, ... of the sequence); bits past the sequence's length read 0.
template <class BitFn>
void Sequence(BitFn bit, Range r, int n, int* out) {
  const int total = SequenceBits(r, n);
  int at = 0;
  const auto read = [&](int k) {
    uint32_t v = 0;
    for (int i = 0; i < k; ++i, ++at)
      if (at < total) v |= uint32_t(bit(at)) << i;
    return v;
  };
  if (r.trits) {
    for (int i = 0; i < n; i += 5) {
      uint32_t m[5], T = 0;
      m[0] = read(r.bits), T |= read(2), m[1] = read(r.bits), T |= read(2) << 2, m[2] = read(r.bits), T |= read(1) << 4;
      m[3] = read(r.bits), T |= read(2) << 5, m[4] = read(r.bits), T |= read(1) << 7;
      int t[5];
      Trits(T, t);
      for (int k = 0; k < 5 && i + k < n; ++k) out[i + k] = t[k] << r.bits | int(m[k]);
    }
  } else if (r.quints) {
    for (int i = 0; i < n; i += 3) {
      uint32_t m[3], Q = 0;
      m[0] = read(r.bits), Q |= read(3), m[1] = read(r.bits), Q |= read(2) << 3, m[2] = read(r.bits), Q |= read(2) << 5;
      int q[3];
      Quints(Q, q);
      for (int k = 0; k < 3 && i + k < n; ++k) out[i + k] = q[k] << r.bits | int(m[k]);
    }
  } else {
    for (int i = 0; i < n; ++i) out[i] = int(read(r.bits));
  }
}

// The spec's colour unquantisation (0..255).
inline int Colour(Range r, int v) {
  if (!r.trits && !r.quints) {
    int out = 0;
    for (int shift = 8 - r.bits; shift > -r.bits; shift -= r.bits) out |= shift >= 0 ? v << shift : v >> -shift;
    return out & 0xFF;
  }
  const int A = (v & 1) ? 0x1FF : 0, D = v >> r.bits;
  int B = 0, C = 0;
  if (r.trits) {
    const int t = v >> 1;
    switch (r.bits) {
      case 1: C = 204; break;
      case 2: B = (t & 1) ? 0x116 : 0, C = 93; break;
      case 3: B = (t & 3) | (t & 3) << 2 | (t & 3) << 7, C = 44; break;
      case 4: B = (t & 7) | (t & 7) << 6, C = 22; break;
      case 5: B = (t & 15) >> 2 | (t & 15) << 5, C = 11; break;
      default: B = (t & 31) << 4 | (t >> 4 & 1), C = 5; break;
    }
  } else {
    const int t = v >> 1;
    switch (r.bits) {
      case 1: C = 113; break;
      case 2: B = (t & 1) ? 0x10C : 0, C = 54; break;
      case 3: B = (t & 3) >> 1 | (t & 3) << 1 | (t & 3) << 7, C = 26; break;
      case 4: B = (t & 7) >> 1 | (t & 7) << 6, C = 13; break;
      default: B = (t & 15) >> 3 | (t & 15) << 5, C = 6; break;   // "edcb0000e" (Mesa's CPU decoder reads bit 0 as 0 here; its own LUT builder sets it)
    }
  }
  const int T = (D * C + B) ^ A;
  return (A & 0x80) | (T >> 2 & 0x7F);
}

// The spec's weight unquantisation (0..64).
inline int Weight(Range r, int v) {
  int w;
  if (!r.trits && !r.quints) {
    switch (r.bits) {
      case 1: w = v ? 63 : 0; break;
      case 2: w = v | v << 2 | v << 4; break;
      case 3: w = v | v << 3; break;
      case 4: w = v >> 2 | v << 2; break;
      default: w = v >> 4 | v << 1; break;
    }
  } else if (!r.bits) {
    return r.trits ? v * 32 : v * 16;   // 0..64 already
  } else {
    const int A = (v & 1) ? 0x7F : 0, D = v >> r.bits, t = v >> 1;
    int B = 0, C;
    if (r.trits) {
      if (r.bits == 1) C = 50;
      else if (r.bits == 2) B = (t & 1) ? 0x45 : 0, C = 23;
      else B = (t & 3) | (t & 3) << 5, C = 11;
    } else {
      if (r.bits == 1) C = 28;
      else B = (t & 1) ? 0x42 : 0, C = 13;
    }
    const int T = (D * C + B) ^ A;
    w = (A & 0x20) | (T >> 2 & 0x1F);
  }
  return w > 32 ? w + 1 : w;
}

inline uint32_t Hash52(uint32_t p) {
  p ^= p >> 15, p -= p << 17, p += p << 7, p += p << 4, p ^= p >> 5, p += p << 16, p ^= p >> 7, p ^= p >> 3, p ^= p << 6, p ^= p >> 17;
  return p;
}
// The partition of texel (x, y) of a 4x4 block (fewer than 31 texels: the coordinates doubled; z = 0).
inline int Partition(int seed, int parts, int x, int y) {
  x <<= 1, y <<= 1;
  seed += (parts - 1) * 1024;
  const uint32_t rnum = Hash52(uint32_t(seed));
  int s[12];
  for (int k = 0; k < 8; ++k) s[k] = int((rnum >> (4 * k)) & 0xF);
  s[8] = int((rnum >> 18) & 0xF), s[9] = int((rnum >> 22) & 0xF), s[10] = int((rnum >> 26) & 0xF), s[11] = int(((rnum >> 30) | (rnum << 2)) & 0xF);
  for (int& v : s) v *= v;
  int sh1, sh2;
  if (seed & 1) sh1 = (seed & 2) ? 4 : 5, sh2 = parts == 3 ? 6 : 5;
  else sh1 = parts == 3 ? 6 : 5, sh2 = (seed & 2) ? 4 : 5;
  const int sh3 = (seed & 0x10) ? sh1 : sh2;
  for (int k = 0; k < 8; ++k) s[k] >>= (k & 1) ? sh2 : sh1;
  for (int k = 8; k < 12; ++k) s[k] >>= sh3;
  int a = (s[0] * x + s[1] * y + s[10] * 0 + int(rnum >> 14)) & 0x3F;
  int b = (s[2] * x + s[3] * y + s[11] * 0 + int(rnum >> 10)) & 0x3F;
  int c = (s[4] * x + s[5] * y + s[8] * 0 + int(rnum >> 6)) & 0x3F;
  int d = (s[6] * x + s[7] * y + s[9] * 0 + int(rnum >> 2)) & 0x3F;
  if (parts < 4) d = 0;
  if (parts < 3) c = 0;
  if (a >= b && a >= c && a >= d) return 0;
  if (b >= c && b >= d) return 1;
  return c >= d ? 2 : 3;
}

inline int Clamp255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
inline void BitTransferSigned(int& a, int& b) {
  b >>= 1, b |= a & 0x80, a >>= 1, a &= 0x3F;
  if (a & 0x20) a -= 0x40;
}

// One partition's endpoints (8-bit RGBA) from its values; false for an HDR mode.
inline bool Endpoints(int cem, const int* v, int e0[4], int e1[4]) {
  const auto set = [](int* e, int r, int g, int b, int a) { e[0] = r, e[1] = g, e[2] = b, e[3] = a; };
  const auto blue = [](int* e, int r, int g, int b, int a) { e[0] = (r + b) >> 1, e[1] = (g + b) >> 1, e[2] = b, e[3] = a; };
  int v0 = v[0], v1 = v[1], v2 = v[2], v3 = v[3], v4 = 0, v5 = 0, v6 = 0, v7 = 0;
  if (cem >= 8) v4 = v[4], v5 = v[5];
  if (cem >= 12) v6 = v[6], v7 = v[7];
  switch (cem) {
    case 0: set(e0, v0, v0, v0, 255), set(e1, v1, v1, v1, 255); return true;
    case 1: {
      const int L0 = (v0 >> 2) | (v1 & 0xC0), L1 = L0 + (v1 & 0x3F) > 255 ? 255 : L0 + (v1 & 0x3F);
      set(e0, L0, L0, L0, 255), set(e1, L1, L1, L1, 255);
      return true;
    }
    case 4: set(e0, v0, v0, v0, v2), set(e1, v1, v1, v1, v3); return true;
    case 5:
      BitTransferSigned(v1, v0), BitTransferSigned(v3, v2);
      set(e0, v0, v0, v0, v2), set(e1, Clamp255(v0 + v1), Clamp255(v0 + v1), Clamp255(v0 + v1), Clamp255(v2 + v3));
      return true;
    case 6: set(e0, v0 * v3 >> 8, v1 * v3 >> 8, v2 * v3 >> 8, 255), set(e1, v0, v1, v2, 255); return true;
    case 8:
    case 12: {
      const int a0 = cem == 12 ? v6 : 255, a1 = cem == 12 ? v7 : 255;
      if (v1 + v3 + v5 >= v0 + v2 + v4) set(e0, v0, v2, v4, a0), set(e1, v1, v3, v5, a1);
      else blue(e0, v1, v3, v5, a1), blue(e1, v0, v2, v4, a0);
      return true;
    }
    case 9:
    case 13: {
      BitTransferSigned(v1, v0), BitTransferSigned(v3, v2), BitTransferSigned(v5, v4);
      if (cem == 13) BitTransferSigned(v7, v6);
      else v6 = 255, v7 = 0;
      if (v1 + v3 + v5 >= 0) {
        set(e0, v0, v2, v4, v6), set(e1, Clamp255(v0 + v1), Clamp255(v2 + v3), Clamp255(v4 + v5), Clamp255(v6 + v7));
      } else {
        blue(e0, v0 + v1, v2 + v3, v4 + v5, v6 + v7);
        for (int c = 0; c < 4; ++c) e0[c] = Clamp255(e0[c]);
        blue(e1, v0, v2, v4, v6);
      }
      return true;
    }
    case 10: set(e0, v0 * v3 >> 8, v1 * v3 >> 8, v2 * v3 >> 8, v4), set(e1, v0, v1, v2, v5); return true;
    default: return false;   // 2, 3, 7, 11, 14, 15: HDR
  }
}

inline constexpr Range kColourRanges[] = {{1, 0, 1}, {0, 0, 3}, {0, 1, 1}, {1, 0, 2}, {0, 0, 4}, {0, 1, 2}, {1, 0, 3}, {0, 0, 5}, {0, 1, 3},
                                          {1, 0, 4}, {0, 0, 6}, {0, 1, 4}, {1, 0, 5}, {0, 0, 7}, {0, 1, 5}, {1, 0, 6}, {0, 0, 8}};   // 6 .. 256 levels, ascending

}  // namespace detail

// One block -> 16 texels x RGBA UNORM16 (row-major). Returns kOk, else the error (the texels then hold the error colour).
inline int Decode4x4(const uint8_t block[16], uint16_t out[16 * 4]) {
  using namespace detail;
  const auto fail = [&](int e) {
    for (int i = 0; i < 16; ++i) out[i * 4] = 0xFFFF, out[i * 4 + 1] = 0, out[i * 4 + 2] = 0xFFFF, out[i * 4 + 3] = 0xFFFF;
    return e;
  };
  const auto bits = [&](int pos, int n) { return int(Bits(block, pos, n)); };
  // The block mode.
  int R, H = bits(9, 1), D = bits(10, 1), gw, gh;
  if (bits(0, 2) != 0) {
    R = bits(0, 2) << 1 | bits(4, 1);
    const int a = bits(5, 2), b = bits(7, 2);
    switch (bits(2, 2)) {
      case 0: gw = b + 4, gh = a + 2; break;
      case 1: gw = b + 8, gh = a + 2; break;
      case 2: gw = a + 2, gh = b + 8; break;
      default:
        if (!(b & 2)) gw = a + 2, gh = b + 6;
        else gw = (b & 1) + 2, gh = a + 2;
        break;
    }
  } else {
    if (bits(6, 3) == 7) {
      if (bits(0, 9) != 0x1FC) return fail(kReservedMode);
      // The void extent: one colour.
      if (bits(9, 1)) return fail(kHdrVoidExtent);
      const int s0 = bits(12, 13), s1 = bits(25, 13), t0 = bits(38, 13), t1 = bits(51, 13);
      if (!(s0 == 0x1FFF && s1 == 0x1FFF && t0 == 0x1FFF && t1 == 0x1FFF) && (s0 >= s1 || t0 >= t1)) return fail(kVoidExtentRange);
      for (int i = 0; i < 16; ++i)
        for (int c = 0; c < 4; ++c) out[i * 4 + c] = uint16_t(bits(64 + 16 * c, 16));
      return kOk;
    }
    if (bits(0, 4) == 0) return fail(kReservedMode);
    R = bits(1, 3) | bits(4, 1);
    const int a = bits(5, 2);
    switch (bits(7, 2)) {
      case 0: gw = 12, gh = a + 2; break;
      case 1: gw = a + 2, gh = 12; break;
      case 3:
        if (bits(5, 1) == 0) gw = 6, gh = 10;
        else gw = 10, gh = 6;
        break;
      default: gw = a + 6, gh = bits(9, 2) + 6, D = 0, H = 0; break;
    }
  }
  static constexpr Range kWeightRanges[2][8] = {{{0, 0, 0}, {0, 0, 0}, {0, 0, 1}, {1, 0, 0}, {0, 0, 2}, {0, 1, 0}, {1, 0, 1}, {0, 0, 3}},
                                                {{0, 0, 0}, {0, 0, 0}, {0, 1, 1}, {1, 0, 2}, {0, 0, 4}, {0, 1, 2}, {1, 0, 3}, {0, 0, 5}}};
  const Range wr = kWeightRanges[H][R];
  if (gw > 4 || gh > 4) return fail(kGridTooBig);
  const int parts = bits(11, 2) + 1, planes = D + 1, nweights = gw * gh * planes;
  if (D && parts == 4) return fail(kDualFourPartitions);
  const int weight_bits = SequenceBits(wr, nweights);
  // The colour endpoint modes.
  int cem[4] = {}, extra_bits = 0, config = 17, seed = 0;
  if (parts == 1) {
    cem[0] = bits(13, 4);
  } else {
    seed = bits(13, 10), config = 29;
    const int field = bits(23, 6);
    if ((field & 3) == 0) {
      for (int p = 0; p < parts; ++p) cem[p] = field >> 2;
    } else {
      extra_bits = 3 * parts - 4;
      const int base = (field & 3) - 1, all = field >> 2 | bits(128 - weight_bits - extra_bits, extra_bits) << 4;
      for (int p = 0; p < parts; ++p) cem[p] = (base + (all >> p & 1)) << 2 | (all >> (parts + 2 * p) & 3);
    }
  }
  int nvalues = 0;
  for (int p = 0; p < parts; ++p) nvalues += ((cem[p] >> 2) + 1) * 2;
  const int remaining = 128 - config - extra_bits - (D ? 2 : 0) - weight_bits;
  if (remaining < (13 * nvalues + 4) / 5) return fail(kEndpointBits);
  if (nvalues > 18) return fail(kEndpointCount);
  if (nweights > 64) return fail(kTooManyWeights);
  if (weight_bits < 24 || weight_bits > 96) return fail(kWeightBits);
  Range cr = kColourRanges[0];
  for (const Range& r : kColourRanges)
    if (SequenceBits(r, nvalues) <= remaining) cr = r;
  int values[18] = {};
  Sequence([&](int i) { return bits(config + i, 1); }, cr, nvalues, values);
  for (int i = 0; i < nvalues; ++i) values[i] = Colour(cr, values[i]);
  int e0[4][4], e1[4][4];
  for (int p = 0, at = 0; p < parts; at += ((cem[p] >> 2) + 1) * 2, ++p)
    if (!Endpoints(cem[p], values + at, e0[p], e1[p])) return fail(kHdrEndpoints);
  const int ccs = D ? bits(128 - weight_bits - extra_bits - 2, 2) : -1;
  int wq[64] = {};
  Sequence([&](int i) { return bits(127 - i, 1); }, wr, nweights, wq);
  for (int i = 0; i < nweights; ++i) wq[i] = Weight(wr, wq[i]);
  // The weight infill (a grid as large as the block reads straight through) and the texels.
  const int Ds = (1024 + 2) / 3, Dt = (1024 + 2) / 3;
  for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 4; ++x) {
      const int gs = (Ds * x * (gw - 1) + 32) >> 6, gt = (Dt * y * (gh - 1) + 32) >> 6;
      const int js = gs >> 4, fs = gs & 0xF, jt = gt >> 4, ft = gt & 0xF;
      const int w11 = (fs * ft + 8) >> 4, w10 = ft - w11, w01 = fs - w11, w00 = 16 - fs - ft + w11;
      const int v0 = js + jt * gw;
      int w[2];
      for (int p = 0; p < planes; ++p) {
        const auto at = [&](int k) { return k < gw * gh ? wq[k * planes + p] : 0; };
        w[p] = (at(v0) * w00 + at(v0 + 1) * w01 + at(v0 + gw) * w10 + at(v0 + gw + 1) * w11 + 8) >> 4;
      }
      const int part = parts > 1 ? Partition(seed, parts, x, y) : 0;
      for (int c = 0; c < 4; ++c) {
        const int wc = (D && c == ccs) ? w[1] : w[0];
        const int c0 = e0[part][c] << 8 | e0[part][c], c1 = e1[part][c] << 8 | e1[part][c];
        out[(y * 4 + x) * 4 + c] = uint16_t((c0 * (64 - wc) + c1 * wc + 32) >> 6);
      }
    }
  return kOk;
}

}  // namespace rdr::astc_ref
