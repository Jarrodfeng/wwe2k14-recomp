// S115 TECAAPAINT (docs\research\s115\TECAAPAINT.md): a created arena's paint and logos (src\assets\created_arena_paint.h), proved without a game.
//   A. planted bytes: the catalogue TGA read (palette B,G,R,A -> A,R,G,B, rows flipped), the four palette ranges, the gradient floor, the
//      brightness tint, the logo raster (centre, a 200 % scale's truncation, the category-2 turn), the lay-in rule, the level chain (2x2
//      averages, a DXT1 target opaque), and a whole Apply on a planted work blob (a category by name, the rope category untouched, the PRTS
//      skip of a missing part, a player logo into the B layer, the material alpha share taken from the painted picture).
//   B. the player's own files (game_data\extracted\pac\car, when present) with the frozen mirror's arena 200 and the TEST mirror userdata_caa2
//      (both read in place and compared before and after): ApplyFromSave paints and lays in every logo with no hole; level 0 of every painted
//      texture is written as a TGA under OUT to look at.
//   created_arena_paint_test BENCH_ROOT GAME_DIR|"" OUT      (B is skipped, loudly, when GAME_DIR is empty)
//   created_arena_paint_test --plant N                      (A only, with g_paint_plant = N: tools\tests\created_arena_paint_test.ps1 expects
//                                                            its named check to fail)
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "assets/created_arena_paint.h"

namespace fs = std::filesystem;
namespace cp = assets::car::paint;
using assets::Bytes;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}
static Bytes ReadBytes(const fs::path& f) {
  std::ifstream in(f, std::ios::binary);
  return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// A catalogue-style TGA: 8 bpp, a 256 x 32-bit palette in the file's B,G,R,A order, rows bottom-up as stored.
static Bytes Tga(uint16_t w, uint16_t h, const uint8_t (*bgra)[4], const std::vector<uint8_t>& rows_as_stored) {
  Bytes b(18, 0);
  b[1] = 1, b[2] = 1, b[5] = 0, b[6] = 1, b[7] = 32, b[12] = uint8_t(w), b[13] = uint8_t(w >> 8), b[14] = uint8_t(h), b[15] = uint8_t(h >> 8), b[16] = 8;
  for (int i = 0; i < 256; ++i) b.insert(b.end(), bgra[i], bgra[i] + 4);
  b.insert(b.end(), rows_as_stored.begin(), rows_as_stored.end());
  return b;
}
static assets::Texture Tex(const char* name, uint32_t w, uint32_t h, uint32_t mips, assets::TexFormat f = assets::TexFormat::kBC3) {
  assets::Texture t;
  t.name = name, t.width = w, t.height = h, t.mips = mips, t.format = f;
  t.data.assign(size_t(std::max(1u, w / 4)) * std::max(1u, h / 4) * 16, 0xAB);
  return t;
}
static int Find(const assets::Model& m, const char* name) {
  for (size_t i = 0; i < m.textures.size(); ++i)
    if (cp::Lower(m.textures[i].name) == name) return int(i);
  return -1;
}
// Level 0 of an RGBA8 texture as a 32-bit TGA (top-left origin) to look at.
static void WriteTga(const fs::path& f, const assets::Texture& t) {
  if (t.format != assets::TexFormat::kR8G8B8A8 || t.data.size() < size_t(t.width) * t.height * 4) return;
  Bytes b(18, 0);
  b[2] = 2, b[12] = uint8_t(t.width), b[13] = uint8_t(t.width >> 8), b[14] = uint8_t(t.height), b[15] = uint8_t(t.height >> 8), b[16] = 32, b[17] = 0x28;
  for (size_t i = 0; i < size_t(t.width) * t.height; ++i) {
    const uint8_t* p = &t.data[4 * i];
    b.push_back(p[2]), b.push_back(p[1]), b.push_back(p[0]), b.push_back(p[3]);
  }
  fs::create_directories(f.parent_path());
  std::ofstream(f, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}

static void PartA() {
  // ---- the catalogue TGA read
  static uint8_t pal[256][4];
  for (int i = 0; i < 256; ++i) pal[i][0] = uint8_t(i), pal[i][1] = uint8_t(i + 1), pal[i][2] = uint8_t(i + 2), pal[i][3] = 255;
  cp::Indexed ix;
  std::string why;
  const bool read = cp::FromCatalogueTga(Tga(2, 2, pal, {1, 2, 3, 4}), ix, why);
  Check(read && ix.w == 2 && ix.h == 2, "tga.reads_a_catalogue_picture " + why);
  Check(read && ix.pal[20] == 255 && ix.pal[21] == 7 && ix.pal[22] == 6 && ix.pal[23] == 5, "tga.palette_argb (file B,G,R,A -> A,R,G,B, sub_822A9E20)");
  Check(read && ix.idx == std::vector<uint8_t>({3, 4, 1, 2}), "tga.rows_flipped (sub_822A9EB8)");
  {
    // a 24-bit palette: the picture starts after its 768 bytes, and the paint still takes 1024 palette bytes from the header's end
    Bytes b24(18, 0);
    b24[1] = 1, b24[2] = 1, b24[6] = 1, b24[7] = 24, b24[12] = 2, b24[14] = 2, b24[16] = 8;
    for (int i = 0; i < 768; ++i) b24.push_back(uint8_t(i));
    for (uint8_t v : {9, 8, 7, 6}) b24.push_back(v);
    b24.resize(18 + 1024, 0);
    cp::Indexed i24;
    const bool r24 = cp::FromCatalogueTga(b24, i24, why);
    Check(r24 && i24.idx == std::vector<uint8_t>({7, 6, 9, 8}) && i24.pal[4 * 192] == 6 && i24.pal[4 * 192 + 3] == 9, "tga.24bit_palette_read_as_the_game_reads_it");
    Bytes bad = Tga(2, 2, pal, {1, 2, 3, 4});
    bad[16] = 16;
    Check(!cp::FromCatalogueTga(bad, ix, why), "tga.refuses_a_16bpp_picture");
  }

  // ---- the four ranges (sub_822B5370 / sub_8332D328)
  auto flat = [](uint8_t a, uint8_t r, uint8_t g, uint8_t b) {
    std::array<uint8_t, 1024> p;
    for (int i = 0; i < 256; ++i) p[size_t(4 * i)] = a, p[size_t(4 * i + 1)] = r, p[size_t(4 * i + 2)] = g, p[size_t(4 * i + 3)] = b;
    return p;
  };
  uint8_t desc[28] = {};
  {
    auto p = flat(255, 200, 100, 50);
    desc[2] = 9, desc[3] = 19, desc[4] = 0, desc[7] = 0;
    cp::Tint t;
    t.desc = desc;
    t.slot[0][0] = 255, t.slot[1][1] = 255;
    cp::RecolourCategory(p.data(), t);
    const bool s0 = p[0] == 255 && p[1] == 200 && p[2] == 0 && p[3] == 0 && p[36] == 255 && p[37] == 200 && p[38] == 0;
    const bool s1 = p[40] == 255 && p[41] == 0 && p[42] == 100 && p[43] == 0 && p[76] == 255 && p[77] == 0 && p[78] == 100;
    const bool rest = p[80] == 255 && p[81] == 200 && p[82] == 100 && p[83] == 50;
    Check(s0 && s1 && rest, "ranges.slots_are_index_ranges (0..9 slot 0, 10..19 slot 1, 20.. untouched; a 0 byte ends)");
  }
  {
    auto p = flat(255, 200, 100, 50);
    desc[2] = 255, desc[3] = 4, desc[4] = 0;
    cp::Tint t;
    t.desc = desc;
    t.slot[0][0] = 255, t.slot[0][1] = 255, t.slot[0][2] = 0, t.slot[1][0] = 0, t.slot[1][1] = 0, t.slot[1][2] = 255;
    cp::RecolourCategory(p.data(), t);
    Check(p[3] == 0 && p[1] == 0 && p[2] == 0 && p[4 * 5 + 1] == 200 && p[4 * 5 + 3] == 0, "ranges.after_255_restart_at_0");
  }
  {
    auto p = flat(0, 100, 100, 100);
    p[4] = 255;   // entry 1 opaque
    desc[2] = 255, desc[3] = 0, desc[7] = 1;
    cp::Tint t;
    t.desc = desc;
    const uint8_t c[3] = {200, 100, 50};
    std::memcpy(t.slot[0], c, 3), std::memcpy(t.first, c, 3);
    cp::RecolourCategory(p.data(), t);
    Check(p[0] == 255 && p[1] == 170 && p[2] == 85 && p[3] == 42, "gradient.clear_entries_take_085_floor (sub_822B48C0)");
    Check(p[4] == 255 && p[5] == 78 && p[6] == 39 && p[7] == 19, "gradient.opaque_entries_multiply");
    desc[7] = 0;
  }
  {
    auto p = flat(255, 200, 100, 0);
    const uint8_t c[3] = {255, 0, 0};
    cp::TintByBrightness(p.data(), c);
    Check(std::abs(int(p[1]) - 100) <= 1 && p[2] == 0 && p[3] == 0 && p[0] == 255, "brightness.no_record_tints_by_lightness (sub_822B4308)");
  }

  // ---- the raster (sub_822B6378)
  cp::Indexed d;
  d.w = d.h = 2, d.idx = {1, 2, 3, 4};
  for (int i = 0; i < 5; ++i) d.pal[size_t(4 * i)] = 255, d.pal[size_t(4 * i + 1)] = uint8_t(10 * i);
  cp::Record rec;
  rec.category = 0, rec.design = 0, rec.kind = 26;
  auto R = [](const Bytes& o, int x, int y, int W) { return int(o[size_t((y * W + x) * 4 + 1)]); };
  auto A = [](const Bytes& o, int x, int y, int W) { return int(o[size_t((y * W + x) * 4)]); };
  {
    const Bytes o = cp::Raster(rec, d, 4, 4);
    Check(R(o, 1, 1, 4) == 10 && R(o, 2, 1, 4) == 20 && R(o, 1, 2, 4) == 30 && R(o, 2, 2, 4) == 40 && A(o, 0, 0, 4) == 0 && A(o, 3, 3, 4) == 0, "raster.centred_unscaled");
  }
  {
    cp::Record r2 = rec;
    r2.sx = 200;
    const Bytes o = cp::Raster(r2, d, 4, 4);
    Check(R(o, 0, 2, 4) == 30 && R(o, 1, 2, 4) == 40 && R(o, 2, 2, 4) == 40 && R(o, 3, 2, 4) == 40, "raster.scale_200_truncates_toward_zero");
  }
  {
    cp::Record r3 = rec;
    r3.category = 2;
    const Bytes o = cp::Raster(r3, d, 4, 4);
    Check(R(o, 2, 1, 4) == 30, "raster.category2_turns_90");
  }

  // ---- the lay-in (sub_822B4E40)
  {
    Bytes dst = {255, 100, 100, 100, 50, 0, 0, 200};
    const Bytes src = {255, 10, 20, 30, 128, 200, 0, 0};
    cp::LayIn(dst, src, 2, false);
    Check(dst[0] == 255 && dst[1] == 10 && dst[3] == 30, "layin.opaque_copies");
    Check(dst[4] == 128 && dst[5] == 100 && dst[6] == 0 && dst[7] == 99, "layin.partial_blends_keeps_max_alpha");
  }

  // ---- the level chain (sub_822B5808 / sub_822D9ED8)
  {
    const Bytes buf = {255, 0, 0, 0, 255, 100, 0, 0, 10, 200, 0, 0, 255, 40, 0, 0};
    const Bytes c = cp::Chain(buf, 2, 2, 2, false);
    Check(c.size() == 20 && c[0] == 0 && c[4] == 100 && c[16] == 85 && c[11] == 10, "chain.box_average (RGBA8, level 1 = 2x2 byte average)");
    const Bytes o = cp::Chain(buf, 2, 2, 1, true);
    Check(o.size() == 16 && o[11] == 255, "chain.dxt1_opaque (threshold 0.0)");
  }

  // ---- a whole Apply on a planted work blob
  {
    Bytes w(assets::car::kWorkSize, 0);
    for (size_t i = 0; i < cp::kRecords; ++i) w[cp::kRecordsAt + cp::kRecordSize * i] = 255;
    uint8_t* r0 = &w[cp::kRecordsAt];   // record 0: a player logo (kind 26, design 0) on category 8 (a logo-layer category)
    r0[0] = 8, r0[1] = 0, r0[2] = 0, r0[3] = 0, r0[30] = cp::kPlayerLogoKind, r0[26] = 0, r0[27] = 100, r0[28] = 0, r0[29] = 100;
    w[cp::kLogoSizeAt] = 1;   // 128 x 128
    w[cp::kLogoPaletteAt + 4] = 255, w[cp::kLogoPaletteAt + 6] = 255;   // entry 1 = opaque green (A,R,G,B)
    std::memset(&w[cp::kLogoPlaneAt], 1, 128 * 128);
    w[cp::kColoursAt + 0] = 255;   // category 0's colour 0 = red
    Bytes texp(4 + 28, 0);
    texp[0] = 1, texp[4 + 2] = 255;   // one record: every palette entry is slot 0's
    Bytes prts0(48 * 2, 1);
    prts0[0] = 0;   // CAEN 0 has no mini-tron (category 16)
    static uint8_t white[256][4];
    for (auto& e : white) e[0] = e[1] = e[2] = e[3] = 255;
    const Bytes pic = Tga(4, 4, white, std::vector<uint8_t>(16, 7));
    cp::Sources s;
    s.texp = [&](int k) -> const Bytes* { return k <= 25 ? &texp : nullptr; };
    s.picture = [&](int, int, int, Bytes& out, std::string&) { out = pic; return true; };
    s.prts0 = &prts0;
    assets::Model m;
    m.textures = {Tex("rin_ep01", 4, 4, 3), Tex("ar_rop01", 4, 4, 1), Tex("caa_m_toronA", 4, 4, 1), Tex("rin_pos01", 4, 4, 1), Tex("design_01", 256, 256, 1)};
    assets::Material mt;
    mt.diffuse = 4, mt.diffuse_alpha_clear = 1.f;
    m.materials.push_back(mt);
    const cp::Report rep = cp::Apply(w, 0, s, m);
    for (const std::string& h : rep.holes) std::printf("     hole: %s\n", h.c_str());
    const assets::Texture& ep = m.textures[0];
    Check(ep.format == assets::TexFormat::kR8G8B8A8 && ep.mips == 3 && ep.data.size() == (16 + 4 + 1) * 4 && ep.data[0] == 255 && ep.data[1] == 0 && ep.data[3] == 255,
          "apply.category_by_name (rin_ep01: the white pattern times red, three levels)");
    Check(m.textures[1].format == assets::TexFormat::kBC3, "apply.rope_category_untouched (category 3 paints no picture)");
    Check(m.textures[2].format == assets::TexFormat::kBC3, "apply.prts_skips_missing_parts (category 16 off for a CAEN whose row byte 0 is 0)");
    const assets::Texture& b = m.textures[4];
    const bool b_logo = b.format == assets::TexFormat::kR8G8B8A8 && b.data.size() >= size_t(256) * 256 * 4 && b.data[(size_t(128) * 256 + 128) * 4 + 1] == 255 &&
                        b.data[(size_t(128) * 256 + 128) * 4 + 3] == 255 && b.data[3] == 0;
    Check(b_logo, "apply.logo_into_b (category 8's player logo in design_01, centred; the rest of B transparent)");
    Check(std::fabs(m.materials[0].diffuse_alpha_clear - 0.75f) < 0.01f, "apply.material_share_from_paint (design_01: 3/4 of B transparent)");
    Check(rep.logos == 1, "apply.one_logo_laid_in");
  }
}

static void PartB(const fs::path& bench, const fs::path& game, const fs::path& out) {
  const cp::Opener open = [&](const std::string& rel, assets::pac::Pac& p, std::string& why) {
    std::string r = rel;
    std::replace(r.begin(), r.end(), '\\', '/');
    Bytes b = ReadBytes(game / fs::path(r));
    if (b.empty()) return why = "missing " + (game / fs::path(r)).string(), false;
    return assets::pac::OpenBytes(std::move(b), rel, p, why);
  };
  struct Case {
    const char* mirror;
    int logos;
  };
  for (const Case c : {Case{"userdata_frozen", 2}, Case{"userdata_caa2", 5}}) {
    const fs::path root = bench / "out" / "bench" / c.mirror;
    const assets::car::CreatedArenas ca = assets::car::ReadCreatedArenas(root);
    if (ca.arenas.empty() || ca.arenas[0].car_file.empty()) {
      Check(std::string(c.mirror) != "userdata_frozen", std::string(c.mirror) + ": no created arena with a .car (skipped)");
      continue;
    }
    const assets::car::CreatedArena& a = ca.arenas[0];
    const Bytes before = ReadBytes(a.car_file);
    // The model: every name the paint writes, at the sizes CARG 0 / CAEN 0 / CASD 0 give the ones the saves' logos land on (create_an_arena.md).
    assets::Model m;
    for (int k = 0; k < cp::kCategories; ++k) {
      const char* n = cp::kNameA[k];
      if (!std::strcmp(n, "rin_ep01") || !std::strcmp(n, "rin_ep02")) m.textures.push_back(Tex(n, 1024, 256, 11));
      else if (!std::strcmp(n, "rin_mat00")) m.textures.push_back(Tex(n, 1024, 1024, 11));
      else if (!std::strcmp(n, "rin_pos01") || !std::strcmp(n, "rin_pos02")) m.textures.push_back(Tex(n, 256, 512, 10));
      else m.textures.push_back(Tex(n, 256, 256, 9));
      if (const char* b = cp::NameB(k)) m.textures.push_back(Tex(b, 256, 256, 9));
      if (const char* t = cp::NameThird(k)) if (Find(m, t) < 0) m.textures.push_back(Tex(t, 256, 256, 9, assets::TexFormat::kBC1));
    }
    const cp::Report rep = cp::ApplyFromSave(a.car_file, a.caen, open, m);
    std::printf("     %s arena %d CAEN %u: %s\n", c.mirror, a.arena_id, a.caen, rep.Summary().c_str());
    for (const std::string& h : rep.holes) std::printf("     hole: %s\n", h.c_str());
    Check(rep.holes.empty(), std::string(c.mirror) + ".no_holes");
    Check(rep.categories >= 20, std::string(c.mirror) + ".categories_painted (" + std::to_string(rep.categories) + ")");
    Check(rep.logos == c.logos, std::string(c.mirror) + ".logos_laid_in (" + std::to_string(rep.logos) + " of " + std::to_string(c.logos) + ")");
    const int ep = Find(m, "rin_ep01");
    Check(ep >= 0 && m.textures[size_t(ep)].format == assets::TexFormat::kR8G8B8A8 && m.textures[size_t(ep)].mips == 11, std::string(c.mirror) + ".apron_painted (RGBA8, 11 levels)");
    assets::Model m2;
    m2.textures = {Tex("rin_ep01", 1024, 256, 11)};
    for (const assets::Texture& t : m.textures)
      if (cp::Lower(t.name) != "rin_ep01") m2.textures.push_back(Tex(t.name.c_str(), t.width, t.height, 1));
    cp::ApplyFromSave(a.car_file, a.caen, open, m2);
    Check(ep >= 0 && m2.textures[0].data == m.textures[size_t(ep)].data, std::string(c.mirror) + ".deterministic (the apron twice, the same bytes)");
    Check(ReadBytes(a.car_file) == before, std::string(c.mirror) + ".save_unchanged (read-only)");
    for (const assets::Texture& t : m.textures)
      if (t.format == assets::TexFormat::kR8G8B8A8) WriteTga(out / c.mirror / (t.name + ".tga"), t);
  }
}

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  if (argc >= 3 && std::string(argv[1]) == "--plant") {
    cp::g_paint_plant = std::atoi(argv[2]);
    PartA();
    std::printf("%s: %d failed (plant %d)\n", g_fail ? "FAIL" : "PASS", g_fail, cp::g_paint_plant);
    return g_fail ? 1 : 0;
  }
  if (argc < 4) {
    std::printf("usage: created_arena_paint_test BENCH_ROOT GAME_DIR|\"\" OUT  |  created_arena_paint_test --plant N\n");
    return 2;
  }
  PartA();
  const fs::path game = argv[2];
  if (game.empty() || !fs::is_directory(game / "pac" / "car")) std::printf("skip B (no game folder: the real-file checks did not run)\n");
  else PartB(argv[1], game, argv[3]);
  std::printf("%s: %d failed\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
