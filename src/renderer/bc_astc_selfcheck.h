// S115 ASTCDEVCHECK (docs\research\s115\ASTCDEVCHECK.md): the device's own ASTC 4x4 decode checked once per run, the parts that need no GPU (std only; the unit
// tools\bc\astc_cache_unit.cpp runs them on the PC). A device that samples ASTC but not BC (Mali, Xclipse, Adreno 6xx) runs it at Renderer::Create, before any
// texture (renderer_parts\astc_encode.inc AstcDecodeCheck): a FIXED set of BC blocks generated here (never game data) is encoded by bc_astc.h, copied into an ASTC
// image, blitted to RGBA8 by the device and read back; every texel is compared with the reference decode of the same block (astc_decode.h). One log line says
// what it found, per block mode of the encoder. It changes nothing: the encoder's every mode is a legal LDR encoding (item 0 of the note), so a device that
// decodes one otherwise is a device fault to name, with the block that shows it.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "astc_decode.h"
#include "bc_astc.h"

namespace rdr::bc::astc::selfcheck {

// The block modes bc_astc.h makes (BlockMode / Emit / EmitTwoPartition / EmitConstant); kModes = none of them.
enum Mode : int { kVoidExtent, kOneW4, kOneW3, kOneW8, kOneW16, kDualW3, kDualW4, kDualW5, kPartition2, kModes };

inline const char* ModeName(int m) {
  static const char* const kNames[kModes + 1] = {"void", "one.w4.e256", "one.w3.e256", "one.w8.e192", "one.w16.e48", "dual.w3.e128", "dual.w4.e48", "dual.w5.e16", "part2.w3.e128", "other"};
  return m >= 0 && m < kModes ? kNames[m] : kNames[kModes];
}

// A block's mode from its bytes.
inline int ModeOf(const uint8_t b[16]) {
  const auto bits = [&](int pos, int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; ++i) v |= uint32_t((b[(pos + i) >> 3] >> ((pos + i) & 7)) & 1) << i;
    return int(v);
  };
  if (bits(0, 9) == 0x1FC) return bits(9, 1) == 0 ? kVoidExtent : kModes;
  if (bits(0, 2) == 0 || bits(2, 2) != 0 || bits(5, 2) != 2 || bits(7, 2) != 0) return kModes;   // the 4x4 weight grid row "D H B B A A R0 0 0 R2 R1", A = 2, B = 0
  const int R = bits(0, 2) << 1 | bits(4, 1), H = bits(9, 1), D = bits(10, 1), parts = bits(11, 2) + 1;
  if (parts == 2) return !D && !H && R == 3 && (bits(23, 6) & 3) == 2 && bits(27, 2) == 0 ? kPartition2 : kModes;
  if (parts != 1 || bits(13, 4) != 12) return kModes;
  if (!D) return H ? (R == 4 ? kOneW16 : kModes) : R == 4 ? kOneW4 : R == 3 ? kOneW3 : R == 7 ? kOneW8 : kModes;
  return H ? kModes : R == 3 ? kDualW3 : R == 4 ? kDualW4 : R == 5 ? kDualW5 : kModes;
}

// ---- the fixed block set: every class of the encoder (the unit's classes, plus white glyph edges like the font sheets'), from a fixed seed, one level per BC
// format, kRowBlocks blocks a row. Also the encoder's golden set (astc_cache_unit: the hash of its blocks is bc_astc.h kOutputGolden). ----
struct Level {
  Format format = Format::BC1;
  uint32_t w = 256, h = 0;
  std::vector<uint8_t> blocks;   // whole BC blocks, row after row
};
struct Set {
  std::vector<Level> levels;
  std::vector<uint8_t> cpu;   // the encoder's ASTC blocks of every level, in order
  size_t blocks() const { return cpu.size() / 16; }
};
constexpr uint32_t kRowBlocks = 64;

inline Set MakeSet(int per_class = 256) {
  Set s;
  uint64_t rng = 0x9E3779B97F4A7C15ull;
  const auto rand32 = [&]() { rng ^= rng << 13, rng ^= rng >> 7, rng ^= rng << 17; return uint32_t(rng >> 16); };
  const auto put565 = [](uint8_t* b, uint32_t c0, uint32_t c1) { b[0] = uint8_t(c0), b[1] = uint8_t(c0 >> 8), b[2] = uint8_t(c1), b[3] = uint8_t(c1 >> 8); };
  const auto put_indices = [](uint8_t* b, uint32_t v) { b[4] = uint8_t(v), b[5] = uint8_t(v >> 8), b[6] = uint8_t(v >> 16), b[7] = uint8_t(v >> 24); };
  const auto colour = [&](uint8_t* b, bool four, int max_index) {   // c0 > c1 = four colours (else three and punch-through)
    uint32_t c0 = rand32() & 0xFFFF, c1 = rand32() & 0xFFFF;
    if (c0 == c1) c1 ^= 1;
    if ((c0 > c1) != four) std::swap(c0, c1);
    put565(b, c0, c1);
    uint32_t v = 0;
    for (int p = 0; p < 16; ++p) v |= (rand32() % uint32_t(max_index + 1)) << (2 * p);
    put_indices(b, v);
  };
  const auto punch = [&](uint8_t* b, uint32_t mask, bool one) {   // index 3 (transparent) on `mask`, the rest 0-2 (or 0 only)
    uint32_t c0 = rand32() & 0xFFFF, c1 = rand32() & 0xFFFF;
    if (c0 > c1) std::swap(c0, c1);
    put565(b, c0, c1);
    uint32_t v = 0;
    for (int p = 0; p < 16; ++p) v |= ((mask >> p) & 1 ? 3u : one ? 0u : rand32() % 3u) << (2 * p);
    put_indices(b, v);
  };
  const auto alpha3 = [&](uint8_t* b, int a0, int a1, bool flat) {   // BC3's alpha half: two endpoints and 16 3-bit indices (flat: all 0)
    b[0] = uint8_t(a0), b[1] = uint8_t(a1);
    uint64_t v = 0;
    for (int p = 0; p < 16 && !flat; ++p) v |= uint64_t(rand32() & 7) << (3 * p);
    for (int i = 0; i < 6; ++i) b[2 + i] = uint8_t(v >> (8 * i));
  };
  std::vector<uint32_t> seeded;   // the texel masks a 2-partition pattern takes (the exact punch-through partition form)
  for (uint32_t m = 1; m < 0xFFFF; ++m)
    if (detail::PartitionSeeds()[m]) seeded.push_back(m);
  const auto level = [&](Format f, int classes, auto make) {
    Level l;
    l.format = f;
    const size_t bs = BlockBytes(f);
    l.blocks.resize(size_t(classes) * size_t(per_class) * bs);
    for (int c = 0; c < classes; ++c)
      for (int k = 0; k < per_class; ++k) make(c, k, &l.blocks[(size_t(c) * size_t(per_class) + size_t(k)) * bs]);
    const size_t n = l.blocks.size() / bs;
    l.h = uint32_t((n + kRowBlocks - 1) / kRowBlocks) * 4;
    s.levels.push_back(std::move(l));
  };
  level(Format::BC1, 6, [&](int c, int k, uint8_t* b) {
    uint32_t mask = rand32() & 0xFFFF;
    if (mask == 0 || mask == 0xFFFF) mask = 0x00F0;
    switch (c) {
      case 0: colour(b, true, 3); break;                                                     // four colours
      case 1: colour(b, false, 2); break;                                                    // three colours
      case 2: punch(b, mask, false); break;                                                  // punch-through, any transparent set
      case 3: punch(b, mask, true); break;                                                   // punch-through, the visible texels one colour
      case 4: punch(b, seeded.empty() ? mask : seeded[(size_t(k) * 7919u) % seeded.size()], false); break;   // the transparent set a 2-partition pattern
      default: {                                                                             // one colour
        const uint32_t c0 = rand32() & 0xFFFF;
        put565(b, c0, c0), put_indices(b, 0);
        break;
      }
    }
  });
  level(Format::BC2, 3, [&](int c, int, uint8_t* b) {
    if (c == 2) {   // both vary
      for (int i = 0; i < 16; ++i) b[i] = uint8_t(rand32());
      return;
    }
    const uint32_t nib = rand32() & 15;
    for (int i = 0; i < 8; ++i) b[i] = c == 0 ? uint8_t(nib | nib << 4) : uint8_t(rand32());   // alpha one value / alpha varies
    colour(b + 8, true, 3);
    if (c == 1) put_indices(b + 8, 0);   // the colour one value
  });
  level(Format::BC3, 5, [&](int c, int, uint8_t* b) {
    const int a0 = int(rand32() & 255), a1 = int(rand32() & 255);
    switch (c) {
      case 0: alpha3(b, a0, a0, true), colour(b + 8, true, 3); break;                                    // alpha one value
      case 1: alpha3(b, a0, a1, false), colour(b + 8, true, 3), put_indices(b + 8, 0); break;           // one colour, alpha varies
      case 2: alpha3(b, a0, a1, false), put565(b + 8, 0xFFFF, 0xFFFF), put_indices(b + 8, 0); break;   // a white glyph's edge (the font sheets)
      case 3: for (int i = 0; i < 16; ++i) b[i] = uint8_t(rand32()); break;                              // both vary
      default: alpha3(b, a0, a0, true), colour(b + 8, true, 3), put_indices(b + 8, 0); break;           // one colour (void extent)
    }
  });
  for (const Level& l : s.levels) {
    const size_t at = s.cpu.size();
    s.cpu.resize(at + ConvertedBytes(l.w, l.h));
    Convert(l.format, l.blocks.data(), l.blocks.size(), l.w, l.h, s.cpu.data() + at);
  }
  return s;
}

// FNV-1a over bytes (the golden's hash; never a security hash).
inline uint64_t Fnv64(const uint8_t* p, size_t n) {
  uint64_t h = 1469598103934665603ull;
  for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
  return h;
}

// ---- the device decode against the reference ----
constexpr int kDecodeLevels = 1;   // the device's RGBA8 against the reference's UNORM16 rounded: the blit's float -> UNORM8 (an FP16 decode can round one level the other way)

struct Tally {
  uint32_t blocks = 0, decode_bad = 0;
  int worst = 0;   // the largest difference in levels
};
struct Check {
  std::string not_run;   // empty: the device's decode was read back and compared
  Tally mode[kModes + 1];
  uint32_t blocks = 0, decode_bad = 0;
  int worst = 0, worst_mode = -1;
  std::string first;     // the first block decoded otherwise (our generated block: no game data)
};

inline std::string Hex(const uint8_t* b, size_t n) {
  std::string s;
  char h[3];
  for (size_t i = 0; i < n; ++i) std::snprintf(h, sizeof h, "%02x", b[i]), s += h;
  return s;
}

// The RGBA8 image the device check reads back: block n at column n % kRowBlocks, row n / kRowBlocks; `rgba` is (kRowBlocks * 4) texels wide.
inline void CompareDecode(Check& c, const Set& s, const uint8_t* rgba) {
  const size_t pitch = size_t(kRowBlocks) * 4 * 4;
  for (size_t n = 0; n < s.blocks(); ++n) {
    uint16_t ref[16 * 4];
    astc_ref::Decode4x4(&s.cpu[n * 16], ref);
    int worst = 0, at = 0;
    for (int p = 0; p < 16; ++p)
      for (int ch = 0; ch < 4; ++ch) {
        const size_t x = (n % kRowBlocks) * 4 + size_t(p & 3), y = (n / kRowBlocks) * 4 + size_t(p >> 2);
        const int want = int((uint32_t(ref[p * 4 + ch]) * 255u + 32767u) / 65535u), got = rgba[y * pitch + x * 4 + size_t(ch)];
        const int d = got > want ? got - want : want - got;
        if (d > worst) worst = d, at = p * 4 + ch;
      }
    const int m = ModeOf(&s.cpu[n * 16]);
    ++c.mode[m].blocks, ++c.blocks;
    if (worst > c.mode[m].worst) c.mode[m].worst = worst;
    if (worst > c.worst) c.worst = worst, c.worst_mode = m;
    if (worst <= kDecodeLevels) continue;
    ++c.mode[m].decode_bad, ++c.decode_bad;
    if (c.first.empty()) {
      const size_t x = (n % kRowBlocks) * 4 + size_t((at / 4) & 3), y = (n / kRowBlocks) * 4 + size_t((at / 4) >> 2);
      c.first = "block " + std::to_string(n) + " (" + ModeName(m) + ") texel " + std::to_string(at / 4) + " channel " + std::to_string(at % 4) + ": device " +
                std::to_string(rgba[y * pitch + x * 4 + size_t(at % 4)]) + " reference " + std::to_string((uint32_t(ref[at]) * 255u + 32767u) / 65535u) + "; ASTC " +
                Hex(&s.cpu[n * 16], 16);
    }
  }
}

// The one line the problem report's facts block carries (src\launcher\report_facts.inc, row "[rdr][astc-selfcheck]").
inline std::string Line(const Check& c) {
  std::string s = "[rdr][astc-selfcheck] ";
  if (!c.not_run.empty()) return s + "device decode not checked (" + c.not_run + ")";
  s += "device decode " + std::to_string(c.blocks - c.decode_bad) + "/" + std::to_string(c.blocks) + " blocks within " + std::to_string(kDecodeLevels) + " level of the reference (worst " +
       std::to_string(c.worst) + " levels";
  if (c.worst > kDecodeLevels) s += std::string(", mode ") + ModeName(c.worst_mode);
  s += "); modes decoded otherwise:";
  bool any = false;
  for (int m = 0; m <= kModes; ++m)
    if (c.mode[m].decode_bad) s += std::string(" ") + ModeName(m) + " " + std::to_string(c.mode[m].decode_bad) + "/" + std::to_string(c.mode[m].blocks), any = true;
  return s + (any ? "" : " none");
}

// The device check's plant (RendererOptions::astc_check_plant 1; a +dev phone build proves the line on the device): the device's decode of the first
// dual.w5.e16 block (else one.w16.e48) off by 40 in texel 0's alpha. Returns the mode planted, or kModes when the set has neither.
inline int PlantDecode(const Set& s, uint8_t* rgba) {
  for (int want : {int(kDualW5), int(kOneW16)})
    for (size_t n = 0; n < s.blocks(); ++n) {
      if (ModeOf(&s.cpu[n * 16]) != want) continue;
      const size_t pitch = size_t(kRowBlocks) * 16, at = (n / kRowBlocks) * 4 * pitch + (n % kRowBlocks) * 16 + 3;
      rgba[at] = uint8_t(rgba[at] + 40);
      return want;
    }
  return kModes;
}

}  // namespace rdr::bc::astc::selfcheck
