// S112 lane BCASTC: the unit of the BC -> ASTC 4x4 conversion (src\renderer\bc_astc.h). Built and run by tools\bc\bc_astc_check.py, which links in
// an independent ASTC decoder (RefDecodeAstc4x4: Mesa's, from thirdparty\mesa, test only).
//   bc_astc_unit [--plant N]      N = 1: the weights in reversed texel order; N = 2: no exact punch-through form (the planted twins: the bars must FAIL)
// Every converted block is decoded by the reference decoder and compared with bc_decode.h's BC decode of the same block. Errors are in 8-bit levels:
// the decoder's UNORM16 value / 257 against the BC texel. Each class prints PASS / FAIL with its numbers; the last line is "N checks, M failed".
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/renderer/bc_astc.h"
#include "../../src/renderer/bc_astc_selfcheck.h"   // S115 ASTCDEVCHECK: the decoder arm (astc_decode.h against Mesa)

extern "C" int RefDecodeAstc4x4(const uint8_t* block, uint16_t* out);   // 16 texels x RGBA UNORM16, row-major; 0 = decoded, else the decoder's error

namespace {

int g_plant = 0, g_checks = 0, g_failed = 0;

// The lossy classes' bars in levels of 255 (docs\research\s112\BCASTC.md). One colour + varying alpha: the colour stays one value at the endpoint
// range's nearest level (48 levels: at most 3 off, rounded), the alpha is a single line through the block's 8 (BC3) or 16 (BC2) values (largest
// 17.6 / 17.8 in the first run: BC3's 6-value mode with its extra 0 and 255 is not a line). Both vary: the format's limit (two planes leave 4-5
// weight levels and 48-128 endpoint levels); random blocks are the worst case, barred by their RMS (first run: BC3 3.6 colour / 11.0 alpha,
// BC2 5.1 / 15.9).
constexpr int kColourOneRgbBar = 3;
constexpr double kColourOneAlphaBar = 19.0;
constexpr double kBc3GeneralRgbRms = 4.0, kBc3GeneralAlphaRms = 12.0, kBc2GeneralRgbRms = 5.5, kBc2GeneralAlphaRms = 17.0;

void Report(const std::string& name, bool ok, const std::string& evidence) {
  ++g_checks;
  if (!ok) ++g_failed;
  std::printf("%s  %s: %s\n", ok ? "PASS" : "FAIL", name.c_str(), evidence.c_str());
}

uint64_t g_rng = 0x9E3779B97F4A7C15ull;
uint32_t Rand() {
  g_rng ^= g_rng << 13, g_rng ^= g_rng >> 7, g_rng ^= g_rng << 17;
  return uint32_t(g_rng >> 16);
}

// The error statistics of one class. `visible` texels: BC alpha > 0 (the colour of an alpha-0 texel is counted apart).
struct Stats {
  int blocks = 0, bad_decodes = 0;
  double max_err[4] = {}, sum_sq[4] = {};
  int max_round[4] = {};
  long long n[4] = {};
  double hidden_rgb_max = 0;   // the colour error of texels whose BC alpha is 0
  void Add(const uint8_t bc[16][4], const uint16_t astc[16 * 4]) {
    for (int p = 0; p < 16; ++p)
      for (int c = 0; c < 4; ++c) {
        const double e = std::fabs(astc[p * 4 + c] / 257.0 - bc[p][c]);
        const int r = std::abs(int((astc[p * 4 + c] + 128) / 257) - int(bc[p][c]));
        if (c < 3 && bc[p][3] == 0) {
          hidden_rgb_max = e > hidden_rgb_max ? e : hidden_rgb_max;
          continue;
        }
        max_err[c] = e > max_err[c] ? e : max_err[c];
        max_round[c] = r > max_round[c] ? r : max_round[c];
        sum_sq[c] += e * e, ++n[c];
      }
  }
  int MaxRoundRgb() const { return std::max(max_round[0], std::max(max_round[1], max_round[2])); }
  double Rms(int c) const { return n[c] ? std::sqrt(sum_sq[c] / double(n[c])) : 0.0; }
  std::string Text() const {
    char buf[400];
    std::snprintf(buf, sizeof buf, "%d blocks, %d not decoded; max |err| R %.2f G %.2f B %.2f A %.2f (rounded %d %d %d %d), rms %.2f %.2f %.2f %.2f; alpha-0 texels' colour max %.1f",
                  blocks, bad_decodes, max_err[0], max_err[1], max_err[2], max_err[3], max_round[0], max_round[1], max_round[2], max_round[3], Rms(0), Rms(1), Rms(2), Rms(3),
                  hidden_rgb_max);
    return buf;
  }
};

// One BC block: the reference decode of its ASTC conversion against the BC decode.
void Check(rdr::Format f, const uint8_t* block, Stats& s) {
  uint8_t bc[16][4];
  rdr::bc::Decode(f, block, rdr::bc::BlockBytes(f), 4, 4, &bc[0][0]);
  uint8_t astc[16];
  rdr::bc::astc::detail::ConvertBlock(f, block, astc, g_plant);
  uint16_t out[16 * 4];
  ++s.blocks;
  if (RefDecodeAstc4x4(astc, out) != 0) {
    ++s.bad_decodes;
    return;
  }
  s.Add(bc, out);
}

void Put565(uint8_t* b, uint32_t c0, uint32_t c1) { b[0] = uint8_t(c0), b[1] = uint8_t(c0 >> 8), b[2] = uint8_t(c1), b[3] = uint8_t(c1 >> 8); }
void PutIndices(uint8_t* b, const int idx[16]) {
  uint32_t v = 0;
  for (int p = 0; p < 16; ++p) v |= uint32_t(idx[p] & 3) << (2 * p);
  b[4] = uint8_t(v), b[5] = uint8_t(v >> 8), b[6] = uint8_t(v >> 16), b[7] = uint8_t(v >> 24);
}
// A colour block: four = c0 > c1 (else c0 <= c1); `max_index` limits the indices (2 = no index 3).
void RandomColour(uint8_t* b, bool four, int max_index) {
  uint32_t c0 = Rand() & 0xFFFF, c1 = Rand() & 0xFFFF;
  if (c0 == c1) c1 ^= 1;
  if ((c0 > c1) != four) std::swap(c0, c1);
  Put565(b, c0, c1);
  int idx[16];
  for (int p = 0; p < 16; ++p) idx[p] = int(Rand() % uint32_t(max_index + 1));
  PutIndices(b, idx);
}
void RandomBytes(uint8_t* b, int n) {
  for (int i = 0; i < n; ++i) b[i] = uint8_t(Rand());
}

// The exact class bar: every visible channel within 1 level after the GPU's rounding, and every block decoded.
bool ExactBar(const Stats& s) { return s.bad_decodes == 0 && s.MaxRoundRgb() <= 1 && s.max_round[3] <= 1; }

// The 2-partition patterns of a 4x4 block, written here from the spec's partition hash (not the encoder's copy): mask bit i = texel i in partition 1.
uint32_t SpecHash52(uint32_t p) {
  p ^= p >> 15, p -= p << 17, p += p << 7, p += p << 4, p ^= p >> 5, p += p << 16, p ^= p >> 7, p ^= p >> 3, p ^= p << 6, p ^= p >> 17;
  return p;
}
uint32_t SpecPattern2(int seed) {
  uint32_t m = 0;
  for (int i = 0; i < 16; ++i) {
    const int x = (i & 3) << 1, y = (i >> 2) << 1, s = seed + 1024;
    const uint32_t rnum = SpecHash52(uint32_t(s));
    uint32_t q[4];
    for (int k = 0; k < 4; ++k) q[k] = ((rnum >> (4 * k)) & 0xF) * ((rnum >> (4 * k)) & 0xF);
    const int sh1 = (s & 1) ? ((s & 2) ? 4 : 5) : 5, sh2 = (s & 1) ? 5 : ((s & 2) ? 4 : 5);
    const uint32_t a = ((q[0] >> sh1) * x + (q[1] >> sh2) * y + (rnum >> 14)) & 0x3F, b = ((q[2] >> sh1) * x + (q[3] >> sh2) * y + (rnum >> 10)) & 0x3F;
    m |= uint32_t(a >= b ? 0 : 1) << i;
  }
  return m;
}
// A BC1 punch-through block: c0 <= c1, index 3 on the texels of `mask`, the others drawn from `visible` (indices 0-2).
void PunchBlock(uint8_t* b, uint32_t mask, const int* visible, int nvisible) {
  uint32_t c0 = Rand() & 0xFFFF, c1 = Rand() & 0xFFFF;
  if (c0 > c1) std::swap(c0, c1);
  Put565(b, c0, c1);
  int idx[16];
  for (int p = 0; p < 16; ++p) idx[p] = (mask >> p) & 1 ? 3 : visible[Rand() % uint32_t(nvisible)];
  PutIndices(b, idx);
}
// The punch-through exact bar: every transparent texel decodes to (0, 0, 0, 0) exactly (the BC decode), the visible texels within 1 level.
bool PunchExactBar(const Stats& s) { return s.bad_decodes == 0 && s.hidden_rgb_max == 0.0 && s.max_round[3] == 0 && s.MaxRoundRgb() <= 1; }

// S115 ASTCJAG: the game-data arm (--real FILE). bc_astc_check.py writes FILE in its scratch folder from the player's own fontHD.pac and menuHD.pac (never
// committed): "BCRT", then records of u32 format (1 BC1, 2 BC2, 3 BC3), u32 block count, char group[32], the blocks. A bar on EVERY block of a group, not an
// average: the block decodes; no visible texel is more than kRealMaxLevels from the BC decode; no texel the BC decode makes at least half opaque (alpha >= 128)
// decodes under 32 (a hole: the phone report of glyph pieces missing, "O" read as "C"). kRealMaxLevels sits just above the encoder's own worst on the player's
// files (44 levels over all 53 font sheets and 308 DXT5 menu textures, S115 ASTCREACH; 43 on this arm's set, S115 ASTCJAG): soft glyph edges where BC3's 8-level
// alpha ramp is not one ASTC line. Lossy there, never wrong.
constexpr int kRealMaxLevels = 48;

int RealArm(const std::string& path) {
  FILE* fp = std::fopen(path.c_str(), "rb");
  char magic[4] = {};
  if (!fp || std::fread(magic, 1, 4, fp) != 4 || std::memcmp(magic, "BCRT", 4) != 0) {
    std::printf("FAIL  real: cannot read %s\n", path.c_str());
    if (fp) std::fclose(fp);
    return 1;
  }
  struct Group {
    long blocks = 0, over = 0, holes = 0;
    int worst = 0;
    Stats s;
  };
  std::vector<std::pair<std::string, Group>> groups;
  for (;;) {
    uint32_t f = 0, k = 0;
    char name[33] = {};
    if (std::fread(&f, 4, 1, fp) != 1 || std::fread(&k, 4, 1, fp) != 1 || std::fread(name, 1, 32, fp) != 32 || f < 1 || f > 3) break;
    const rdr::Format fmt = f == 1 ? rdr::Format::BC1 : f == 2 ? rdr::Format::BC2 : rdr::Format::BC3;
    const size_t bs = rdr::bc::BlockBytes(fmt);
    std::vector<uint8_t> data(size_t(k) * bs);
    if (std::fread(data.data(), 1, data.size(), fp) != data.size()) break;
    size_t gi = 0;
    while (gi < groups.size() && groups[gi].first != name) ++gi;
    if (gi == groups.size()) groups.push_back({std::string(name), Group{}});
    Group& g = groups[gi].second;
    for (uint32_t i = 0; i < k; ++i) {
      const uint8_t* b = &data[size_t(i) * bs];
      uint8_t bc[16][4];
      rdr::bc::Decode(fmt, b, bs, 4, 4, &bc[0][0]);
      uint8_t astc[16];
      rdr::bc::astc::detail::ConvertBlock(fmt, b, astc, g_plant);
      uint16_t out[16 * 4];
      ++g.blocks, ++g.s.blocks;
      if (RefDecodeAstc4x4(astc, out) != 0) {
        ++g.s.bad_decodes;
        continue;
      }
      g.s.Add(bc, out);
      int worst = 0;
      bool hole = false;
      for (int p = 0; p < 16; ++p)
        for (int c = 0; c < 4; ++c) {
          if (c < 3 && bc[p][3] == 0) continue;
          worst = std::max(worst, std::abs(int((out[p * 4 + c] + 128) / 257) - int(bc[p][c])));
          hole = hole || (c == 3 && bc[p][3] >= 128 && (out[p * 4 + 3] + 128) / 257 < 32);
        }
      g.worst = std::max(g.worst, worst);
      if (worst > kRealMaxLevels) ++g.over;
      if (hole) ++g.holes;
    }
  }
  std::fclose(fp);
  long total = 0;
  for (const auto& [name, g] : groups) {
    total += g.blocks;
    char head[200];
    std::snprintf(head, sizeof head, "worst block %d levels (bar %d), %ld over the bar, %ld holes; ", g.worst, kRealMaxLevels, g.over, g.holes);
    Report("real." + name, g.s.bad_decodes == 0 && g.over == 0 && g.holes == 0, head + g.s.Text());
  }
  if (total == 0) Report("real", false, "no blocks read from " + path);
  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}

// S115 ASTCDEVCHECK: src\renderer\astc_decode.h (the device check's reference, compiled into the game) against Mesa's decoder, value for value.
//   decoder.ours    every block of bc_astc_selfcheck.h MakeSet and of random BC1 / BC2 / BC3 blocks through the encoder: equal everywhere, every block legal.
//   decoder.random  random 128-bit blocks (any mode, legal or not; half with a block mode whose grid fits 4x4, so most decode): equal outside the two places
//                   the spec and Mesa's CPU decoder part, counted apart: the 160-level colour range's bit 0 (Mesa's CPU decoder reads it as 0; its own LUT
//                   builder and the spec set it), and an HDR endpoint mode in one partition of several (the spec: the error colour for the block; Mesa: per partition).
bool UsesQuint5Colour(const uint8_t b[16]);
void DecoderArm() {
  namespace sc = rdr::bc::astc::selfcheck;
  const auto same = [](const uint8_t* blk, int& err) {
    uint16_t a[64], m[64];
    err = rdr::astc_ref::Decode4x4(blk, a);
    RefDecodeAstc4x4(blk, m);
    return std::memcmp(a, m, sizeof a) == 0;
  };
  size_t n = 0, diff = 0, illegal = 0;
  int err = 0;
  const sc::Set set = sc::MakeSet();
  for (size_t i = 0; i < set.blocks(); ++i, ++n) diff += !same(&set.cpu[i * 16], err), illegal += err != 0;
  for (int k = 0; k < 20000; ++k) {
    uint8_t b[16], o[16];
    RandomBytes(b, 16);
    for (rdr::Format f : {rdr::Format::BC1, rdr::Format::BC2, rdr::Format::BC3}) rdr::bc::astc::detail::ConvertBlock(f, b, o, 0), diff += !same(o, err), illegal += err != 0, ++n;
  }
  Report("decoder.ours", diff == 0 && illegal == 0, std::to_string(n) + " encoder blocks: " + std::to_string(diff) + " differ from Mesa, " + std::to_string(illegal) + " illegal");
  size_t rn = 0, rdiff = 0, quint5 = 0, hdr_part = 0, decoded = 0;
  for (int k = 0; k < 400000; ++k, ++rn) {
    uint8_t b[16];
    RandomBytes(b, 16);
    if (k & 1) {   // a block mode row whose grid fits 4x4: bits 0-1 non-zero, 2-3 = 0, B (7-8) = 0 -> 4 x (A + 2); or 2-3 = 3 with b & 2 -> ((b & 1) + 2) x (A + 2)
      const int a = int(Rand() % 3), wide = int(Rand() & 1);
      uint32_t mode = (1 + Rand() % 3) | uint32_t(a) << 5 | (Rand() & 1) << 4 | (Rand() & 3) << 9;
      if (wide) mode |= 3u << 2 | (2u | (Rand() & 1)) << 7;
      b[0] = uint8_t(mode), b[1] = uint8_t((b[1] & 0xF8) | (mode >> 8));
    }
    uint16_t m[64];
    const bool eq = same(b, err);
    decoded += err == 0 && RefDecodeAstc4x4(b, m) == 0;
    if (eq) continue;
    if (UsesQuint5Colour(b)) ++quint5;
    else if (err == rdr::astc_ref::kHdrEndpoints) ++hdr_part;
    else ++rdiff;
  }
  Report("decoder.random", rdiff == 0, std::to_string(rn) + " random blocks (" + std::to_string(decoded) + " legal): " + std::to_string(rdiff) + " differ from Mesa unexplained; apart: " +
                                         std::to_string(quint5) + " on the 160-level colour range (Mesa's CPU bit 0), " + std::to_string(hdr_part) + " with an HDR mode in one partition");
}

// Whether a block's colour endpoints take the 160-level range (quints, 5 bits). The spec picks the range from the header alone (the largest that fits the bits
// left), so the unit works it out here from the header fields, written apart from astc_decode.h.
bool UsesQuint5Colour(const uint8_t b[16]) {
  const auto bits = [&](int pos, int n) {
    int v = 0;
    for (int i = 0; i < n; ++i) v |= ((b[(pos + i) >> 3] >> ((pos + i) & 7)) & 1) << i;
    return v;
  };
  if (bits(0, 9) == 0x1FC) return false;
  int R, H = bits(9, 1), D = bits(10, 1), gw, gh;
  if (bits(0, 2)) {
    R = bits(0, 2) << 1 | bits(4, 1);
    const int a = bits(5, 2), bb = bits(7, 2), sel = bits(2, 2);
    gw = sel == 0 ? bb + 4 : sel == 1 ? bb + 8 : sel == 2 ? a + 2 : (bb & 2) ? (bb & 1) + 2 : a + 2;
    gh = sel == 0 || sel == 1 ? a + 2 : sel == 2 ? bb + 8 : (bb & 2) ? a + 2 : bb + 6;
  } else {
    if (bits(0, 4) == 0) return false;
    R = bits(1, 3) | bits(4, 1);
    const int a = bits(5, 2), sel = bits(7, 2);
    gw = sel == 0 ? 12 : sel == 1 ? a + 2 : sel == 3 ? (bits(5, 1) ? 10 : 6) : a + 6;
    gh = sel == 0 ? a + 2 : sel == 1 ? 12 : sel == 3 ? (bits(5, 1) ? 6 : 10) : bits(9, 2) + 6;
    if (sel == 2) D = 0, H = 0;
  }
  static const int kT[2][8] = {{0, 0, 0, 1, 0, 0, 1, 0}, {0, 0, 0, 1, 0, 0, 1, 0}}, kQ[2][8] = {{0, 0, 0, 0, 0, 1, 0, 0}, {0, 0, 1, 0, 0, 1, 0, 0}},
                   kB[2][8] = {{0, 0, 1, 0, 2, 0, 1, 3}, {0, 0, 1, 2, 4, 2, 3, 5}};
  const int parts = bits(11, 2) + 1, nw = gw * gh * (D + 1);
  const int wbits = (nw * 8 * kT[H][R] + 4) / 5 + (nw * 7 * kQ[H][R] + 2) / 3 + nw * kB[H][R];
  int cem[4] = {}, extra = 0, config = 17;
  if (parts == 1) cem[0] = bits(13, 4);
  else {
    config = 29;
    const int field = bits(23, 6);
    if ((field & 3) == 0) for (int p = 0; p < parts; ++p) cem[p] = field >> 2;
    else {
      extra = 3 * parts - 4;
      const int all = field >> 2 | bits(128 - wbits - extra, extra) << 4;
      for (int p = 0; p < parts; ++p) cem[p] = ((field & 3) - 1 + (all >> p & 1)) << 2 | (all >> (parts + 2 * p) & 3);
    }
  }
  int nv = 0;
  for (int p = 0; p < parts; ++p) nv += ((cem[p] >> 2) + 1) * 2;
  const int remaining = 128 - config - extra - (D ? 2 : 0) - wbits;
  static const int kR[17][3] = {{1, 0, 1}, {0, 0, 3}, {0, 1, 1}, {1, 0, 2}, {0, 0, 4}, {0, 1, 2}, {1, 0, 3}, {0, 0, 5}, {0, 1, 3}, {1, 0, 4}, {0, 0, 6}, {0, 1, 4}, {1, 0, 5}, {0, 0, 7}, {0, 1, 5}, {1, 0, 6}, {0, 0, 8}};
  int pick = -1;
  for (int i = 0; i < 17; ++i)
    if ((nv * 8 * kR[i][0] + 4) / 5 + (nv * 7 * kR[i][1] + 2) / 3 + nv * kR[i][2] <= remaining) pick = i;
  return pick == 14;   // quints with 5 bits (160 levels)
}

}  // namespace

int main(int argc, char** argv) {
  std::string real;
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) g_plant = std::atoi(argv[++i]);
    else if (std::string(argv[i]) == "--real" && i + 1 < argc) real = argv[++i];
  }
  if (!real.empty()) return RealArm(real);   // S115 ASTCJAG: the game-data arm alone
  const int kRandom = 20000;
  using rdr::Format;

  {  // BC1 4-colour (c0 > c1): exact class
    Stats s;
    uint8_t b[8];
    for (int k = 0; k < kRandom; ++k) RandomColour(b, true, 3), Check(Format::BC1, b, s);
    Report("bc1.four", ExactBar(s), s.Text());
  }
  {  // BC1 3-colour without a transparent texel: exact class
    Stats s;
    uint8_t b[8];
    for (int k = 0; k < kRandom; ++k) RandomColour(b, false, 2), Check(Format::BC1, b, s);
    Report("bc1.three", ExactBar(s), s.Text());
  }
  {  // every endpoint pair of each channel (the others fixed), all four indices present, both modes
    Stats s4, s3;
    const int four_idx[16] = {0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3}, three_idx[16] = {0, 1, 2, 0, 1, 2, 0, 1, 2, 0, 1, 2, 0, 1, 2, 1};
    for (int ch = 0; ch < 3; ++ch) {
      const int bits = ch == 1 ? 6 : 5, shift = ch == 0 ? 11 : ch == 1 ? 5 : 0;
      for (uint32_t x = 0; x < (1u << bits); ++x)
        for (uint32_t y = 0; y < (1u << bits); ++y) {
          const uint32_t other = Rand() & ~(((1u << bits) - 1) << shift) & 0xFFFF;
          uint32_t c0 = (x << shift) | other, c1 = (y << shift) | (other ^ (Rand() & ~(((1u << bits) - 1) << shift) & 0xFFFF));
          uint8_t b[8];
          if (c0 != c1) {
            Put565(b, c0 > c1 ? c0 : c1, c0 > c1 ? c1 : c0), PutIndices(b, four_idx), Check(Format::BC1, b, s4);
          }
          Put565(b, c0 < c1 ? c0 : c1, c0 < c1 ? c1 : c0), PutIndices(b, three_idx), Check(Format::BC1, b, s3);
        }
    }
    Report("bc1.pairs.four", ExactBar(s4), s4.Text());
    Report("bc1.pairs.three", ExactBar(s3), s3.Text());
  }
  {  // BC1 punch-through: c0 <= c1 with index 3 (transparent black) beside other indices. Alpha exact; visible colour within 1 level.
    Stats s;
    uint8_t b[8];
    for (int k = 0; k < kRandom; ++k) {
      RandomColour(b, false, 3);
      int idx[16];
      for (int p = 0; p < 16; ++p) idx[p] = int(Rand() % 4);
      idx[Rand() % 16] = 3;
      bool any3 = false, other = false;
      for (int p = 0; p < 16; ++p) any3 = any3 || idx[p] == 3, other = other || idx[p] != 3;
      if (!any3 || !other) continue;
      PutIndices(b, idx), Check(Format::BC1, b, s);
    }
    Report("bc1.punch", s.bad_decodes == 0 && s.max_round[3] == 0 && s.MaxRoundRgb() <= 1, s.Text());
  }
  {  // BC1 punch-through, the visible texels one colour (any transparent set): exact, transparent texels (0, 0, 0, 0)
    Stats s;
    uint8_t b[8];
    for (int k = 0; k < kRandom; ++k) {
      const uint32_t mask = 1 + Rand() % 0xFFFE;   // not empty, not all 16
      const int v[1] = {int(Rand() % 3)};
      PunchBlock(b, mask, v, 1), Check(Format::BC1, b, s);
    }
    Report("bc1.punch.one_colour", PunchExactBar(s) && s.MaxRoundRgb() == 0, s.Text());
  }
  {  // BC1 punch-through whose transparent set is a 2-partition pattern (either partition), visible texels of 2-3 colours: transparent exact
    std::vector<uint32_t> masks;
    std::vector<bool> seen(65536, false);
    for (int seed = 0; seed < 1024; ++seed) {
      const uint32_t m = SpecPattern2(seed);
      if (m == 0 || m == 0xFFFF) continue;
      for (const uint32_t x : {m, m ^ 0xFFFFu})
        if (!seen[x]) seen[x] = true, masks.push_back(x);
    }
    Stats s;
    uint8_t b[8];
    const int v3[3] = {0, 1, 2};
    for (int k = 0; k < kRandom; ++k) PunchBlock(b, masks[Rand() % masks.size()], v3, 3), Check(Format::BC1, b, s);
    Report("bc1.punch.partition", PunchExactBar(s), std::to_string(masks.size()) + " transparent sets; " + s.Text());
    // Any other transparent set (no 2-partition form): visible texels within 1 level and alpha exact; a transparent texel's colour is the point of
    // the block's colour line nearest black (reported, not barred: one partition cannot hold black beside two other colours).
    Stats so;
    for (int k = 0; k < kRandom; ++k) {
      uint32_t mask = 0;
      while (mask == 0 || mask == 0xFFFF || seen[mask]) mask = Rand() & 0xFFFF;
      PunchBlock(b, mask, v3, 3), Check(Format::BC1, b, so);
    }
    Report("bc1.punch.other", so.bad_decodes == 0 && so.max_round[3] == 0 && so.MaxRoundRgb() <= 1, so.Text());
    // Information (no bar): how many straight-edge transparent sets (a line through the block) have the 2-partition form.
    std::vector<bool> edge(65536, false);
    int edges = 0, covered = 0;
    for (int deg = 0; deg < 360; ++deg)
      for (int off = -60; off <= 60; ++off) {
        const double ca = std::cos(deg * 3.14159265358979 / 180.0), sa = std::sin(deg * 3.14159265358979 / 180.0);
        uint32_t m = 0;
        for (int p = 0; p < 16; ++p) m |= uint32_t(ca * ((p & 3) - 1.5) + sa * ((p >> 2) - 1.5) > off * 0.05 + 1e-6) << p;
        if (m == 0 || m == 0xFFFF || edge[m]) continue;
        edge[m] = true, ++edges, covered += seen[m] ? 1 : 0;
      }
    std::printf("info  bc1.punch.coverage: %zu of 65534 transparent sets have the 2-partition form; straight-edge sets: %d of %d\n", masks.size(), covered, edges);
  }
  {  // one-colour blocks (void extent): exact, including all-transparent BC1
    Stats s;
    uint8_t b[16];
    const int all3[16] = {3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3}, all0[16] = {};
    for (int k = 0; k < 2000; ++k) {
      Put565(b, Rand() & 0xFFFF, Rand() & 0xFFFF), PutIndices(b, all0), Check(Format::BC1, b, s);
      Put565(b, 0x1234, 0x5678), PutIndices(b, all3), Check(Format::BC1, b, s);
      uint8_t b3[16];
      b3[0] = b3[1] = uint8_t(Rand());
      std::memset(b3 + 2, 0, 6);
      Put565(b3 + 8, Rand() & 0xFFFF, Rand() & 0xFFFF), PutIndices(b3 + 8, all0), Check(Format::BC3, b3, s);
    }
    double worst = 0;
    for (int c = 0; c < 4; ++c) worst = std::max(worst, s.max_err[c]);
    Report("constant", s.bad_decodes == 0 && worst < 0.01, s.Text());
  }
  {  // BC2 / BC3 with one alpha over the block: exact class (the colour block is always 4-colour there)
    Stats s2, s3;
    uint8_t b[16];
    for (int k = 0; k < kRandom; ++k) {
      const uint8_t nib = uint8_t(Rand() & 15);
      for (int i = 0; i < 8; ++i) b[i] = uint8_t(nib | nib << 4);
      RandomBytes(b + 8, 8), Check(Format::BC2, b, s2);
      b[0] = uint8_t(Rand()), b[1] = uint8_t(Rand());
      const uint32_t sel = Rand() % 2;   // all texels index 0, or (a0 <= a1 mode) indices 0-5 over equal endpoints
      if (sel) b[1] = b[0];
      uint64_t bits = 0;
      for (int p = 0; p < 16; ++p) bits |= uint64_t(sel ? Rand() % 6 : 0) << (3 * p);
      for (int i = 0; i < 6; ++i) b[2 + i] = uint8_t(bits >> (8 * i));
      RandomBytes(b + 8, 8), Check(Format::BC3, b, s3);
    }
    Report("bc2.alpha_one", ExactBar(s2), s2.Text());
    Report("bc3.alpha_one", ExactBar(s3), s3.Text());
  }
  {  // one colour, alpha varies: one plane driven by alpha
    Stats s2, s3;
    uint8_t b[16];
    const int all0[16] = {};
    for (int k = 0; k < kRandom; ++k) {
      RandomBytes(b, 8), Put565(b + 8, Rand() & 0xFFFF, Rand() & 0xFFFF), PutIndices(b + 8, all0), Check(Format::BC2, b, s2);
      RandomBytes(b, 8), Put565(b + 8, Rand() & 0xFFFF, Rand() & 0xFFFF), PutIndices(b + 8, all0), Check(Format::BC3, b, s3);
    }
    Report("bc2.colour_one", s2.bad_decodes == 0 && s2.MaxRoundRgb() <= kColourOneRgbBar && s2.max_err[3] <= kColourOneAlphaBar, s2.Text());
    Report("bc3.colour_one", s3.bad_decodes == 0 && s3.MaxRoundRgb() <= kColourOneRgbBar && s3.max_err[3] <= kColourOneAlphaBar, s3.Text());
  }
  {  // colour and alpha both vary: two planes. Lossy; random blocks are the worst case (independent full-range alpha ramps).
    Stats s2, s3;
    uint8_t b[16];
    for (int k = 0; k < kRandom; ++k) {
      RandomBytes(b, 16), Check(Format::BC2, b, s2);
      RandomBytes(b, 16), Check(Format::BC3, b, s3);
    }
    const auto rgb_rms = [](const Stats& s) { return std::max(s.Rms(0), std::max(s.Rms(1), s.Rms(2))); };
    Report("bc2.general", s2.bad_decodes == 0 && rgb_rms(s2) <= kBc2GeneralRgbRms && s2.Rms(3) <= kBc2GeneralAlphaRms, s2.Text());
    Report("bc3.general", s3.bad_decodes == 0 && rgb_rms(s3) <= kBc3GeneralRgbRms && s3.Rms(3) <= kBc3GeneralAlphaRms, s3.Text());
  }
  {  // a level: block layout, edge blocks, and a short source (missing blocks transparent black, returns false)
    const uint32_t w = 37, h = 21, bw = 10, bh = 6;
    std::vector<uint8_t> src(size_t(bw) * bh * 16), dst(rdr::bc::astc::ConvertedBytes(w, h)), want(size_t(w) * h * 4);
    for (auto& v : src) v = uint8_t(Rand());
    const bool complete = rdr::bc::astc::Convert(Format::BC3, src.data(), src.size(), w, h, dst.data(), g_plant);
    bool same = complete && dst.size() == size_t(bw) * bh * 16;
    for (uint32_t n = 0; same && n < bw * bh; ++n) {
      uint8_t one[16];
      rdr::bc::astc::detail::ConvertBlock(Format::BC3, src.data() + n * 16, one, g_plant);
      same = std::memcmp(one, dst.data() + n * 16, 16) == 0;
    }
    std::vector<uint8_t> shortdst(dst.size(), 0xAA);
    const size_t have = 7;
    const bool short_complete = rdr::bc::astc::Convert(Format::BC3, src.data(), have * 16 + 5, w, h, shortdst.data(), g_plant);
    bool zero = !short_complete;
    for (size_t n = have; zero && n < size_t(bw) * bh; ++n) {
      uint16_t out[64];
      zero = RefDecodeAstc4x4(shortdst.data() + n * 16, out) == 0;
      for (int i = 0; zero && i < 64; ++i) zero = out[i] == 0;
    }
    Report("level", same && zero, std::string("37x21 BC3: ") + (same ? "every block where it belongs" : "a block out of place") + "; short source: " +
                                      (zero ? "returns false, the missing blocks decode to transparent black" : "WRONG"));
  }
  if (g_plant == 0) DecoderArm();   // S115 ASTCDEVCHECK
  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
