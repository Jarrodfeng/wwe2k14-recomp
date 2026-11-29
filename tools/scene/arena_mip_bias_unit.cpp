// arena_mip_bias_unit: the offline proof of S111 lane LMBIAS (docs\research\s111\LMBIAS.md): the diffuse mip bias (g_f4MipmapBias, PS c248.x) ours gives a stage slot's parts
// (src\assets\arena_mip_bias.h: the 50010 MipmapBiasData rows, the shape key of the JBOY's second name table, the record's own parameter, the byte-24 gate). 0 game runs; every
// fixture is synthetic bytes of our own (nothing from the game).
//   arena_mip_bias_unit [--plant old|no_gate]   a plant must make a check FAIL (exit 1)
//     old      ours before LMBIAS: no part takes a bias (Apply not called)
//     no_gate  the arena's gate read as off: the table's rows are never applied
// Build: pwsh -NoProfile -File tools\scene\build_arena_mip_bias_unit.ps1
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/assets/arena_mip_bias.h"

using namespace assets;
namespace mb = assets::arena_mip_bias;

static int g_fail = 0;
static std::string g_plant;
static void Check(bool ok, const std::string& what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}
static bool Near(float a, float b) { return std::fabs(a - b) < 1e-6f; }

static void PutBe32(Bytes& b, size_t o, uint32_t v) {
  b[o] = uint8_t(v >> 24), b[o + 1] = uint8_t(v >> 16), b[o + 2] = uint8_t(v >> 8), b[o + 3] = uint8_t(v);
}
static void PutName(Bytes& b, size_t o, const char* s) { std::memcpy(b.data() + o, s, std::strlen(s)); }
static uint32_t FloatBits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

// A JBOY of our own: 3 mesh records; record 0 names g_f4MipmapBias (stored 0.25) and sampDiffusePrm -> texture 1; record 1 names only sampDiffusePrm -> texture 0;
// record 2 names g_f4MipmapBias and no diffuse sampler (index 0). Texture names "tex_a", "tex_b"; the second name table holds `shape` (count `shapes`).
static Bytes Jboy(const char* shape, uint32_t shapes) {
  const size_t mtab = 0x40, nrec = 3, plist = mtab + 0xB8 * nrec, params = plist + 4 * 8, ttab = params + 24 * 8, stab = ttab + 32, size = stab + 32;
  Bytes body(size, 0);
  PutBe32(body, 0x04, uint32_t(size));
  PutBe32(body, 0x10, uint32_t(nrec));
  PutBe32(body, 0x14, uint32_t(mtab));
  PutBe32(body, 0x1C, 2);
  PutBe32(body, 0x24, uint32_t(ttab));
  PutBe32(body, 0x28, uint32_t(stab));
  PutBe32(body, 0x2C, shapes);
  PutName(body, ttab, "tex_a");
  PutName(body, ttab + 16, "tex_b");
  PutName(body, stab, shape);
  size_t pn = 0;
  auto param = [&](const char* name, uint32_t kind, uint32_t value) {
    const size_t po = params + 24 * pn++;
    PutName(body, po, name);
    PutBe32(body, po + 16, kind << 16 | 4);
    PutBe32(body, po + 20, value);
    return uint32_t(po);
  };
  const uint32_t p_bias = param("g_f4MipmapBias", 0x0D, FloatBits(0.25f)), p_samp1 = param("sampDiffusePrm", 0x0F, 1), p_samp0 = param("sampDiffusePrm", 0x0F, 0);
  const uint32_t p_bias2 = param("g_f4MipmapBias", 0x0D, FloatBits(0.f));
  const uint32_t lists[3][2] = {{p_samp1, p_bias}, {p_samp0, 0}, {p_bias2, 0}};
  const uint32_t counts[3] = {2, 1, 1};
  for (size_t r = 0; r < nrec; ++r) {
    const size_t rec = mtab + 0xB8 * r, pl = plist + 8 * r;
    PutBe32(body, rec + 0x94, counts[r]);
    PutBe32(body, rec + 0x98, uint32_t(pl));
    for (uint32_t k = 0; k < counts[r]; ++k) PutBe32(body, pl + 4 * k, lists[r][k]);
  }
  Bytes blob(8, 0);
  std::memcpy(blob.data(), "JBOY", 4);
  PutBe32(blob, 4, uint32_t(size));
  blob.insert(blob.end(), body.begin(), body.end());
  return blob;
}

// A model whose meshes are the blob's records, one material each.
static Model ModelOf(size_t n) {
  Model m;
  for (size_t k = 0; k < n; ++k) {
    Mesh me;
    me.material = int(k), me.src_record = int(k);
    m.meshes.push_back(me);
    m.materials.push_back(Material{});
  }
  return m;
}

// A 50010 text in the files' layout (a byte order mark, tabs, CR CR LF, a level block, then the bias block with a PS3 element after each bias): our own names.
static const char kTable[] =
    "\xEF\xBB\xBF<MipmapData NumOfData=\"1\">\t<MipmapDataAttribute>\t<TextureName>tex_a</TextureName>\r\r\n\t<MipmapLevel>2</MipmapLevel>\r\r\n</MipmapDataAttribute>\r\r\n</MipmapData>\r\r\n"
    "<MipmapBiasData NumOfData=\"6\">\t"
    "<MipmapBiasDataAttribute>\t<ShapeName>s_pair</ShapeName>\r\r\n\t<TextureName>tex_b</TextureName>\r\r\n\t<MipmapBias>-120</MipmapBias>\r\r\n\t<MipmapBiasPS3>-90</MipmapBiasPS3>\r\r\n</MipmapBiasDataAttribute>\r\r\n"
    "\t<MipmapBiasDataAttribute>\t<ShapeName>s_pair</ShapeName>\r\r\n\t<MipmapBias>-50</MipmapBias>\r\r\n\t<MipmapBiasPS3>-40</MipmapBiasPS3>\r\r\n</MipmapBiasDataAttribute>\r\r\n"
    "\t<MipmapBiasDataAttribute>\t<ShapeName>s_whole</ShapeName>\r\r\n\t<MipmapBias>-230</MipmapBias>\r\r\n\t<MipmapBiasPS3>-150</MipmapBiasPS3>\r\r\n</MipmapBiasDataAttribute>\r\r\n"
    "\t<MipmapBiasDataAttribute>\t<ShapeName>s_long_shape_name_x</ShapeName>\r\r\n\t<MipmapBias>-100</MipmapBias>\r\r\n</MipmapBiasDataAttribute>\r\r\n"
    "</MipmapBiasData>\r\r\n";

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  const std::vector<mb::Row> rows = mb::ParseRows(reinterpret_cast<const uint8_t*>(kTable), sizeof kTable - 1);
  Check(rows.size() == 6, "parse.count: NumOfData rows are allocated (6), the unfilled ones empty");
  Check(rows.size() >= 4 && rows[0].shape == "s_pair" && rows[0].texture == "tex_b" && Near(rows[0].bias, -1.2f), "parse.pair: shape, texture, -120 x 0.01 (the PS3 element after it is not read)");
  Check(rows.size() >= 4 && rows[1].texture.empty() && Near(rows[1].bias, -0.5f), "parse.shape_only: no TextureName = an empty texture key");
  Check(rows.size() >= 4 && rows[3].shape == "s_long_shape_na", "parse.key15: a key keeps 15 bytes");
  Check(rows.size() >= 6 && rows[5].shape.empty() && rows[5].bias == 0.f, "parse.unfilled: a row the text does not fill is empty with bias 0");
  Check(Near(mb::BiasOf(rows, "s_pair", "tex_b"), -1.2f), "lookup.pair: the shape + texture row first");
  Check(Near(mb::BiasOf(rows, "s_pair", "tex_a"), -0.5f), "lookup.fallback: else the shape's row with no texture");
  Check(mb::BiasOf(rows, "s_none", "tex_a") == 0.f, "lookup.none: no row = 0");
  Check(Near(mb::BiasOf(rows, "s_long_shape_name_y", "tex_a"), -1.0f), "lookup.key15: the 16th byte is not compared");

  const Bytes blob = Jboy("s_pair", 1);
  Check(mb::ShapeName(blob) == "s_pair", "shape: the first name of the second name table (+0x28 / +0x2C)");
  Check(mb::ShapeName(Jboy("s_pair", 0)).empty(), "shape.none: a table of count 0 gives no key");
  const mb::PartBias p0 = mb::PartOf(blob, 0), p1 = mb::PartOf(blob, 1), p2 = mb::PartOf(blob, 2);
  Check(p0.names_bias && Near(p0.file_bias, 0.25f) && p0.texture_ok && p0.texture == "tex_b", "part.0: names the bias (0.25), diffuse = texture 1");
  Check(!p1.names_bias && p1.texture == "tex_a", "part.1: names no bias");
  Check(p2.names_bias && p2.texture_ok && p2.texture == "tex_a", "part.2: no sampDiffusePrm = index 0");

  Model gated = ModelOf(3);
  if (g_plant != "old") mb::Apply(rows, g_plant != "no_gate", blob, gated, 0);
  Check(Near(gated.materials[0].mip_bias, -1.2f), "apply.gated.pair: the part takes the table's shape + texture row");
  Check(gated.materials[1].mip_bias == 0.f, "apply.gated.no_param: a part naming no g_f4MipmapBias takes no write");
  Check(Near(gated.materials[2].mip_bias, -0.5f), "apply.gated.fallback: texture 0 has no pair row: the shape's row");
  Model off = ModelOf(3);
  mb::Apply(rows, false, blob, off, 0);
  Check(Near(off.materials[0].mip_bias, 0.25f) && off.materials[2].mip_bias == 0.f, "apply.ungated: the record's own value");
  Model miss = ModelOf(3);
  if (g_plant != "old") mb::Apply(rows, g_plant != "no_gate", Jboy("s_other", 1), miss, 0);
  Check(miss.materials[0].mip_bias == 0.f, "apply.gated.no_row: a shape the table lacks takes 0 over its file value");
  Model whole = ModelOf(3);
  if (g_plant != "old") mb::Apply(rows, g_plant != "no_gate", Jboy("s_whole", 1), whole, 1);
  Check(whole.materials[0].mip_bias == 0.f && Near(whole.materials[2].mip_bias, -2.3f), "apply.first_mesh: only the slot's own meshes (from first_mesh) are set");

  std::printf("%s: %d failed\n", g_plant.empty() ? "arena_mip_bias_unit" : ("arena_mip_bias_unit --plant " + g_plant).c_str(), g_fail);
  return g_fail ? 1 : 0;
}
