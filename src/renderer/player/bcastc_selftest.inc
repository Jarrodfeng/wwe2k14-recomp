// S112 BCASTCGPU: rplay --bcastc-selftest. The GPU transcode of BC1 / BC2 / BC3 levels to ASTC 4x4 (rdr_bc_astc.comp, recorded by ApplyUploads' RecordBcAstc) against the CPU
// encoder it replaces (src\renderer\bc_astc.h Convert), byte for byte, on this machine's GPU. Runs on any device with a compute queue (the PC samples BC itself, so the blocks go
// through Renderer::StageBcAstcForTest: the same staging, job table, dispatch and output buffer as an ASTC image's level, then copied into a host buffer instead of the image).
// The block set is the unit's (tools\bc\bc_astc_unit.cpp) class by class with its generators: BC1 4-colour, 3-colour, every endpoint pair per channel, punch-through (random,
// visible one colour, transparent set a 2-partition pattern, any other set), one colour (void extent), BC2 / BC3 one alpha, one colour with alpha varying, and both varying.
// Each class is one level (64 blocks a row, odd texel sizes, its last row partly MISSING from the source: those blocks must be transparent black), and every level goes in the SAME
// frame: one dispatch, a job table of all of them. Plus the unit's level case (37 x 21 BC3, 7 whole blocks staged and 5 bytes of the 8th). A second frame (review) stages two
// levels whose ASTC blocks together pass one dispatch's 64 MB: two rounds, each with its own job table, input / output pair and copy offsets (RecordBcAstc's split), every block a
// different one-colour block so a block read from the wrong place shows; then an empty frame (the slot's pairs trimmed). Prints PASS / FAIL lines; exit 0 only when every line passes.
// Planted twin `--bcastc-plant 1`: the shader writes the weights in reversed texel order (bc_astc.h's own plant 1); the class lines must FAIL (the one-colour class has no
// weights and passes), and the run exits 0 only when at least one comparison failed and every other line passed.
// S115 FASTTESTS-B: the default is the quick form (kRandom 2000 random blocks a class; every class, the exhaustive endpoint pairs and the level case kept: ~1 s on the PC).
// Its review measured what the 2000 reach (the CPU encoder on the same generator): every output block kind of the 20000 and all 243 trit / 125 quint table entries, but
// not every 2-partition seed word (775 of the 865 a block can take), so the partition class first takes every transparent set once (all 865 in both forms).
// `--bcastc-full` is the named heavy arm (20000 random blocks a class, and the second frame past one dispatch's 64 MB: 2 x 2.25 M blocks, ~72 MB of ASTC): only it checks
// RecordBcAstc's rounds (kBcaRoundBytes, a constant of bc_astc_gpu.inc: a frame under it never splits) and the slot's pairs trimmed after them. Run it when
// bc_astc_gpu.inc's round split / pair keeping or rdr_bc_astc.comp's addressing changes.
#include "../bc_astc.h"

bool g_bcastc_selftest = false;
int g_bcastc_plant = 0;
bool g_bcastc_full = false;   // S115 FASTTESTS-B: --bcastc-full, the heavy arm

static int BcAstcSelfTest(Renderer& renderer) {
  using rdr::Format;
  int fails = 0, compare_fails = 0;
  const auto say = [&](bool ok, const std::string& text) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", text.c_str()), fails += ok ? 0 : 1; return ok; };
  uint64_t rng = 0x9E3779B97F4A7C15ull;   // the unit's generator
  const auto rand32 = [&]() { rng ^= rng << 13, rng ^= rng >> 7, rng ^= rng << 17; return uint32_t(rng >> 16); };
  const auto put565 = [](uint8_t* b, uint32_t c0, uint32_t c1) { b[0] = uint8_t(c0), b[1] = uint8_t(c0 >> 8), b[2] = uint8_t(c1), b[3] = uint8_t(c1 >> 8); };
  const auto put_indices = [](uint8_t* b, const int idx[16]) {
    uint32_t v = 0;
    for (int p = 0; p < 16; ++p) v |= uint32_t(idx[p] & 3) << (2 * p);
    b[4] = uint8_t(v), b[5] = uint8_t(v >> 8), b[6] = uint8_t(v >> 16), b[7] = uint8_t(v >> 24);
  };
  const auto random_colour = [&](uint8_t* b, bool four, int max_index) {
    uint32_t c0 = rand32() & 0xFFFF, c1 = rand32() & 0xFFFF;
    if (c0 == c1) c1 ^= 1;
    if ((c0 > c1) != four) std::swap(c0, c1);
    put565(b, c0, c1);
    int idx[16];
    for (int p = 0; p < 16; ++p) idx[p] = int(rand32() % uint32_t(max_index + 1));
    put_indices(b, idx);
  };
  const auto random_bytes = [&](uint8_t* b, int n) { for (int i = 0; i < n; ++i) b[i] = uint8_t(rand32()); };
  const auto punch_block = [&](uint8_t* b, uint32_t mask, const int* visible, int nvisible) {
    uint32_t c0 = rand32() & 0xFFFF, c1 = rand32() & 0xFFFF;
    if (c0 > c1) std::swap(c0, c1);
    put565(b, c0, c1);
    int idx[16];
    for (int p = 0; p < 16; ++p) idx[p] = (mask >> p) & 1 ? 3 : visible[rand32() % uint32_t(nvisible)];
    put_indices(b, idx);
  };
  struct Level {
    std::string name;
    Format format;
    std::vector<uint8_t> src;   // whole blocks, row after row
    uint32_t w = 0, h = 0;
    size_t bytes = 0;           // what is staged (fewer than the level's blocks: the rest must be transparent black)
    BufferId out = kNoBuffer;
    uint8_t* mapped = nullptr;
  };
  std::vector<Level> levels;
  const auto add = [&](const std::string& name, Format f, std::vector<uint8_t> blocks) {
    Level l;
    l.name = name, l.format = f;
    const size_t bs = rdr::bc::BlockBytes(f), n = blocks.size() / bs, bw = 64, bh = (n + bw - 1) / bw + 1;   // one more row than the blocks fill: missing from the source
    l.w = uint32_t(bw * 4 - 3), l.h = uint32_t(bh * 4 - 1);   // odd sizes: the edge blocks cover the level's edge (the copy extent reaches it)
    l.src = std::move(blocks), l.bytes = l.src.size();
    levels.push_back(std::move(l));
  };
  const int kRandom = g_bcastc_full ? 20000 : 2000;
  {
    std::vector<uint8_t> four, three;
    uint8_t b[8];
    for (int k = 0; k < kRandom; ++k) random_colour(b, true, 3), four.insert(four.end(), b, b + 8);
    for (int k = 0; k < kRandom; ++k) random_colour(b, false, 2), three.insert(three.end(), b, b + 8);
    add("bc1.four", Format::BC1, std::move(four));
    add("bc1.three", Format::BC1, std::move(three));
  }
  {
    std::vector<uint8_t> s4, s3;
    const int four_idx[16] = {0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3}, three_idx[16] = {0, 1, 2, 0, 1, 2, 0, 1, 2, 0, 1, 2, 0, 1, 2, 1};
    for (int ch = 0; ch < 3; ++ch) {
      const int bits = ch == 1 ? 6 : 5, shift = ch == 0 ? 11 : ch == 1 ? 5 : 0;
      for (uint32_t x = 0; x < (1u << bits); ++x)
        for (uint32_t y = 0; y < (1u << bits); ++y) {
          const uint32_t other = rand32() & ~(((1u << bits) - 1) << shift) & 0xFFFF;
          const uint32_t c0 = (x << shift) | other, c1 = (y << shift) | (other ^ (rand32() & ~(((1u << bits) - 1) << shift) & 0xFFFF));
          uint8_t b[8];
          if (c0 != c1) put565(b, c0 > c1 ? c0 : c1, c0 > c1 ? c1 : c0), put_indices(b, four_idx), s4.insert(s4.end(), b, b + 8);
          put565(b, c0 < c1 ? c0 : c1, c0 < c1 ? c1 : c0), put_indices(b, three_idx), s3.insert(s3.end(), b, b + 8);
        }
    }
    add("bc1.pairs.four", Format::BC1, std::move(s4));
    add("bc1.pairs.three", Format::BC1, std::move(s3));
  }
  {
    std::vector<uint8_t> s;
    uint8_t b[8];
    for (int k = 0; k < kRandom; ++k) {
      random_colour(b, false, 3);
      int idx[16];
      for (int p = 0; p < 16; ++p) idx[p] = int(rand32() % 4);
      idx[rand32() % 16] = 3;
      bool any3 = false, other = false;
      for (int p = 0; p < 16; ++p) any3 = any3 || idx[p] == 3, other = other || idx[p] != 3;
      if (!any3 || !other) continue;
      put_indices(b, idx), s.insert(s.end(), b, b + 8);
    }
    add("bc1.punch", Format::BC1, std::move(s));
  }
  {
    std::vector<uint8_t> s;
    uint8_t b[8];
    for (int k = 0; k < kRandom; ++k) {
      const uint32_t mask = 1 + rand32() % 0xFFFE;
      const int v[1] = {int(rand32() % 3)};
      punch_block(b, mask, v, 1), s.insert(s.end(), b, b + 8);
    }
    add("bc1.punch.one_colour", Format::BC1, std::move(s));
  }
  {
    const std::vector<uint16_t>& seeds = rdr::bc::astc::detail::PartitionSeeds();
    std::vector<uint32_t> masks;
    for (uint32_t m = 1; m < 0xFFFF; ++m)
      if (seeds[m]) masks.push_back(m);
    std::vector<uint8_t> sp, so;
    uint8_t b[8];
    const int v3[3] = {0, 1, 2};
    // S115 FASTTESTS-B review: every 2-partition transparent set once first (each seed / partition word of the shader's table; 2000 random draws
    // alone left ~90 of the 865 a two-partition block can take unread), its visible texels 0, 1, 2 in turn so two of them differ (EmitTwoPartition,
    // never the one-colour form); then the random draws.
    for (const uint32_t m : masks) {
      uint32_t c0 = rand32() & 0xFFFF, c1 = rand32() & 0xFFFF;
      if (c0 == c1) c1 ^= 1;
      if (c0 > c1) std::swap(c0, c1);
      put565(b, c0, c1);
      int idx[16], next = 0;
      for (int p = 0; p < 16; ++p) idx[p] = (m >> p) & 1 ? 3 : next++ % 3;
      put_indices(b, idx), sp.insert(sp.end(), b, b + 8);
    }
    for (int k = 0; k < kRandom; ++k) punch_block(b, masks[rand32() % masks.size()], v3, 3), sp.insert(sp.end(), b, b + 8);
    for (int k = 0; k < kRandom; ++k) {
      uint32_t mask = 0;
      while (mask == 0 || mask == 0xFFFF || seeds[mask]) mask = rand32() & 0xFFFF;
      punch_block(b, mask, v3, 3), so.insert(so.end(), b, b + 8);
    }
    add("bc1.punch.partition (" + std::to_string(masks.size()) + " transparent sets)", Format::BC1, std::move(sp));
    add("bc1.punch.other", Format::BC1, std::move(so));
  }
  {
    std::vector<uint8_t> s1, s3;
    const int all3[16] = {3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3}, all0[16] = {};
    uint8_t b[8], b3[16];
    for (int k = 0; k < 2000; ++k) {
      put565(b, rand32() & 0xFFFF, rand32() & 0xFFFF), put_indices(b, all0), s1.insert(s1.end(), b, b + 8);
      put565(b, 0x1234, 0x5678), put_indices(b, all3), s1.insert(s1.end(), b, b + 8);
      b3[0] = b3[1] = uint8_t(rand32());
      std::memset(b3 + 2, 0, 6);
      put565(b3 + 8, rand32() & 0xFFFF, rand32() & 0xFFFF), put_indices(b3 + 8, all0), s3.insert(s3.end(), b3, b3 + 16);
    }
    add("constant.bc1", Format::BC1, std::move(s1));
    add("constant.bc3", Format::BC3, std::move(s3));
  }
  {
    std::vector<uint8_t> s2, s3;
    uint8_t b[16];
    for (int k = 0; k < kRandom; ++k) {
      const uint8_t nib = uint8_t(rand32() & 15);
      for (int i = 0; i < 8; ++i) b[i] = uint8_t(nib | nib << 4);
      random_bytes(b + 8, 8), s2.insert(s2.end(), b, b + 16);
      b[0] = uint8_t(rand32()), b[1] = uint8_t(rand32());
      const uint32_t sel = rand32() % 2;
      if (sel) b[1] = b[0];
      uint64_t bits = 0;
      for (int p = 0; p < 16; ++p) bits |= uint64_t(sel ? rand32() % 6 : 0) << (3 * p);
      for (int i = 0; i < 6; ++i) b[2 + i] = uint8_t(bits >> (8 * i));
      random_bytes(b + 8, 8), s3.insert(s3.end(), b, b + 16);
    }
    add("bc2.alpha_one", Format::BC2, std::move(s2));
    add("bc3.alpha_one", Format::BC3, std::move(s3));
  }
  {
    std::vector<uint8_t> s2, s3;
    uint8_t b[16];
    const int all0[16] = {};
    for (int k = 0; k < kRandom; ++k) {
      random_bytes(b, 8), put565(b + 8, rand32() & 0xFFFF, rand32() & 0xFFFF), put_indices(b + 8, all0), s2.insert(s2.end(), b, b + 16);
      random_bytes(b, 8), put565(b + 8, rand32() & 0xFFFF, rand32() & 0xFFFF), put_indices(b + 8, all0), s3.insert(s3.end(), b, b + 16);
    }
    add("bc2.colour_one", Format::BC2, std::move(s2));
    add("bc3.colour_one", Format::BC3, std::move(s3));
  }
  {
    std::vector<uint8_t> s2, s3;
    uint8_t b[16];
    for (int k = 0; k < kRandom; ++k) {
      random_bytes(b, 16), s2.insert(s2.end(), b, b + 16);
      random_bytes(b, 16), s3.insert(s3.end(), b, b + 16);
    }
    add("bc2.general", Format::BC2, std::move(s2));
    add("bc3.general", Format::BC3, std::move(s3));
  }
  {   // the unit's level case: 37 x 21 BC3 (10 x 6 blocks), 7 whole blocks staged and 5 bytes of the 8th
    Level l;
    l.name = "level (37x21 BC3, 7 blocks + 5 bytes staged)", l.format = Format::BC3, l.w = 37, l.h = 21;
    l.src.resize(size_t(10) * 6 * 16);
    random_bytes(l.src.data(), int(l.src.size()));
    l.bytes = 7 * 16 + 5;
    levels.push_back(std::move(l));
  }
  size_t blocks_total = 0;
  bool staged = true;
  for (Level& l : levels) {
    const size_t out_bytes = rdr::bc::astc::ConvertedBytes(l.w, l.h);
    l.out = renderer.CreateHostBuffer(out_bytes, &l.mapped);
    if (l.out == kNoBuffer || !l.mapped) { staged = false; continue; }
    std::memset(l.mapped, 0xA5, out_bytes);   // a block the GPU does not write shows
    staged = renderer.StageBcAstcForTest(l.format, l.src.data(), l.bytes, l.w, l.h, l.out, g_bcastc_plant) && staged;
    blocks_total += out_bytes / 16;
  }
  say(staged, "every level staged for the GPU transcode (" + std::to_string(levels.size()) + " levels, " + std::to_string(blocks_total) + " ASTC blocks)");
  FrameBuilder builder;
  builder.Begin(1);
  const Frame empty = builder.Finish();
  renderer.RenderFrame(empty, RenderMode::Full);   // ApplyUploads: the blocks into the slot's input buffer, ONE dispatch for every level, the blocks out to the host buffers
  renderer.WaitIdle();
  const uint32_t dispatched = renderer.LastFrameCounts().total.dispatches;
  say(dispatched == 1, "one dispatch for every level of the frame (" + std::to_string(dispatched) + ", expected 1)");
  const auto compare = [&](const Level& l) {
    const size_t out_bytes = rdr::bc::astc::ConvertedBytes(l.w, l.h);
    std::vector<uint8_t> want(out_bytes);
    rdr::bc::astc::Convert(l.format, l.src.data(), l.bytes, l.w, l.h, want.data());   // the reference (plant 0 always)
    size_t diff = 0, first = SIZE_MAX;
    for (size_t n = 0; n < out_bytes / 16; ++n)
      if (std::memcmp(want.data() + n * 16, l.mapped + n * 16, 16) != 0) ++diff, first = first == SIZE_MAX ? n : first;
    std::string where;
    if (first != SIZE_MAX) {
      char hex[80];
      const uint8_t* g = l.mapped + first * 16;
      const uint8_t* c = want.data() + first * 16;
      std::snprintf(hex, sizeof hex, "GPU %02x%02x%02x%02x.. CPU %02x%02x%02x%02x..", g[0], g[1], g[2], g[3], c[0], c[1], c[2], c[3]);
      where = "; first at block " + std::to_string(first) + ": " + hex;
    }
    const bool ok = say(diff == 0, l.name + " equals bc_astc.h Convert byte for byte (" + std::to_string(out_bytes / 16) + " blocks, " + std::to_string(diff) + " differ" + where + ")");
    compare_fails += ok ? 0 : 1;
  };
  for (const Level& l : levels)
    if (l.mapped) compare(l);
  if (!g_bcastc_full) std::printf("SKIP  the frame past one dispatch's 64 MB (RecordBcAstc's rounds): the heavy arm, --bcastc-full\n");
  else {   // S112 BCASTCGPU review: a frame past one dispatch's 64 MB (RecordBcAstc's rounds): two BC1 levels of 36 MB of ASTC blocks each, every block one colour (cheap for the CPU reference)
    levels.clear();
    const int all0[16] = {};
    for (int k = 0; k < 2; ++k) {
      std::vector<uint8_t> s(size_t(2250000) * 8);
      for (size_t n = 0; n < 2250000; ++n) put565(&s[n * 8], rand32() & 0xFFFF, rand32() & 0xFFFF), put_indices(&s[n * 8], all0);
      add("round." + std::to_string(k) + " (BC1, one colour a block, a frame of two dispatches)", Format::BC1, std::move(s));
    }
    bool big = true;
    for (Level& l : levels) {
      const size_t out_bytes = rdr::bc::astc::ConvertedBytes(l.w, l.h);
      l.out = renderer.CreateHostBuffer(out_bytes, &l.mapped);
      if (l.out == kNoBuffer || !l.mapped) { big = false; continue; }
      std::memset(l.mapped, 0xA5, out_bytes);
      big = renderer.StageBcAstcForTest(l.format, l.src.data(), l.bytes, l.w, l.h, l.out, g_bcastc_plant) && big;
    }
    say(big, "the two big levels staged");
    renderer.RenderFrame(empty, RenderMode::Full);
    renderer.WaitIdle();
    const uint32_t rounds = renderer.LastFrameCounts().total.dispatches;
    say(rounds == 2, "two dispatches for a frame past 64 MB of ASTC blocks (" + std::to_string(rounds) + ", expected 2)");
    for (const Level& l : levels)
      if (l.mapped) compare(l);
    for (int k = 0; k < 4; ++k) renderer.RenderFrame(empty, RenderMode::Full);   // frames without a BC level, one on every slot: each slot's pairs trimmed (RecordBcAstc)
    renderer.WaitIdle();
  }
  say(renderer.validation_errors() == 0, "no validation errors (" + std::to_string(renderer.validation_errors()) + ")");
  if (g_bcastc_plant == 1) {   // the twin: only comparison lines may fail, and one must
    const bool caught = compare_fails > 0 && fails == compare_fails;
    std::printf("[rplay][bcastc_selftest] plant 1 (weights in reversed texel order): %s (%d level(s) differ)\n", caught ? "PASS (caught by the comparisons)" : "FAIL (not caught)", compare_fails);
    return caught ? 0 : 1;
  }
  std::printf("[rplay][bcastc_selftest] %s\n", fails ? "FAIL" : "PASS");
  return fails ? 1 : 0;
}
