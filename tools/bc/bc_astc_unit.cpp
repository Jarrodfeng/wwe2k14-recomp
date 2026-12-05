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

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) g_plant = std::atoi(argv[++i]);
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
  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
