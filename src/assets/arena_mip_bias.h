// S111 LMBIAS (docs\research\s111\LMBIAS.md): the diffuse mip bias (g_f4MipmapBias, PS c248.x) the game's stage gives each part of a stage slot model.
// Header only; pure over bytes (asset_load.h LoadArena calls it per slot; the unit tools\scene\arena_mip_bias_unit.cpp builds its own bytes). Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
//
// The game [C]:
//   * The arena's pac entry 50010 (the table arena_levels.h reads for its MipmapData rows) also holds a MipmapBiasData block. Its start tag allocates NumOfData zeroed 48-byte rows (bias 0);
//     each other top-level start tag opens a row, closed by its own end tag; inside, the text after ShapeName is the row's shape key, after TextureName its texture key (both at most 15
//     bytes, zero padded), and the text after MipmapBias is strtol'd and times 0.01 its bias (sub_827FDEB0; element names are compared whole, so the files' MipmapBiasPS3 is not read).
//   * The stage setup (sub_824EDB50, slots 0..398) runs the slot setup (sub_824ED698), which calls sub_824ED548 for the slot's model. It runs only when the arena record's byte 24 is set
//     (the gate of arena_levels.h Rule::byte24) and the stage holds the table; then per part: the texture key = the name of the texture the part's sampDiffusePrm parameter indexes (index 0
//     when the part names none), the shape key = the first name of the model's second name table (the JBOY body's +0x28 offset / +0x2C count, copied to model+304 by sub_82BDB460). The row:
//     the first whose shape and texture keys equal them, its texture key not empty (sub_827FDD50); else the first whose shape key equals and texture key is empty (sub_827FDC88); else none,
//     bias 0 (sub_827FDBD8). The value is written into the part's g_f4MipmapBias parameter (sub_82C146C0: a part whose record names no such parameter gets no write). The pixel shaders
//     add c248.x to the diffuse fetch's computed LOD.
//   * At the draw, the model draw's per-part setter (sub_82C04710, from sub_82C04DF0) uploads (0, 0, 0, 0) to the g_f4MipmapBias register (the model's handle of descriptor 46,
//     model+816, filled by sub_82BDB460) before the part's own parameter walk uploads the part's value: a part naming none draws with c248 = 0, not a stale value.
//   * A part's g_f4MipmapBias otherwise keeps its record's own value (stored as a vec4; 0 in every stage record of the bg pacs, LMBIAS census).
// Not here: the m2 weapon set's builder (sub_8258E270) runs the same lookup on the stage's table for each weapon model (LMBIAS: a second lane).
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "arena_levels.h"   // arena_levels::detail::Next / NumOfData (the game's XML reader), kMipTableEntry
#include "asset_model.h"
#include "pac.h"

namespace assets::arena_mip_bias {

inline constexpr size_t kKeyBytes = 15;   // sub_82C35118: a key is at most 15 bytes in a zeroed 16-byte buffer

// One MipmapBiasData row (sub_827FDEB0: shape key +0, texture key +16, bias +32).
struct Row {
  std::string shape, texture;
  float bias = 0.f;
};

inline std::string Key(const std::string& s) { return s.substr(0, kKeyBytes); }

// The MipmapBiasData rows of a 50010 text, as sub_827FDEB0 fills them (rows the text does not fill stay empty with bias 0).
inline std::vector<Row> ParseRows(const uint8_t* p, size_t n) {
  namespace d = arena_levels::detail;
  std::vector<Row> rows;
  size_t i = (n >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF) ? 3 : 0;   // sub_82C51718: a UTF-8 byte order mark
  int type = d::kOther;
  bool bias_block = false;   // sub_827FDEB0's r25 == 1
  size_t row = 0;
  std::string name, text, tag;
  while (d::Next(p, n, i, type, name, text, tag)) {
    if (type != d::kStart) continue;
    if (name == "MipmapData") {
      bias_block = false, row = 0;
      continue;
    }
    if (name == "MipmapBiasData") {
      rows.assign(d::NumOfData(tag), Row{});
      bias_block = true, row = 0;
      continue;
    }
    const std::string wrapper = name;
    bool closed = false;
    while (d::Next(p, n, i, type, name, text, tag)) {
      if (type == d::kEnd && name == wrapper) {
        ++row, closed = true;
        break;
      }
      if (type != d::kText || !bias_block || row >= rows.size()) continue;
      if (name == "ShapeName") rows[row].shape = Key(text);
      else if (name == "TextureName") rows[row].texture = Key(text);
      else if (name == "MipmapBias") rows[row].bias = float(std::strtol(text.c_str(), nullptr, 10)) * 0.01f;   // 0x82003C8C: 0.01
    }
    if (!closed) break;
  }
  return rows;
}

// The arena's rows from its PACH (none when the pac has no entry 50010).
inline std::vector<Row> RowsOf(const pac::Pach& h, const Bytes& buf) {
  const pac::Ent* e = pac::Find(h, arena_levels::kMipTableEntry);
  if (!e) return {};
  const Bytes t = pac::Decode(buf.data() + e->off, e->size);
  return ParseRows(t.data(), t.size());
}

// sub_827FDD50 -> sub_827FDC88 -> sub_827FDBD8: the bias of the part whose model's shape key is `shape` and whose diffuse texture key is `texture`.
inline float BiasOf(const std::vector<Row>& rows, const std::string& shape, const std::string& texture) {
  const std::string s = Key(shape), t = Key(texture);
  for (const Row& r : rows)
    if (!r.texture.empty() && r.shape == s && r.texture == t) return r.bias;
  for (const Row& r : rows)
    if (r.texture.empty() && r.shape == s) return r.bias;
  return 0.f;
}

namespace detail {
inline std::string Name16(const Bytes& blob, size_t at) {   // a 16-byte name of the JBOY body at body offset `at` (empty when it does not fit)
  if (size_t(8) + at + 16 > blob.size()) return {};
  const char* c = reinterpret_cast<const char*>(blob.data() + 8 + at);
  return std::string(c, strnlen(c, 16));
}
inline uint32_t BodyBe32(const Bytes& blob, size_t at) { return size_t(8) + at + 4 <= blob.size() ? Be32(blob.data() + 8 + at) : 0u; }
}  // namespace detail

// The model's shape key: the first name of the JBOY body's second name table (+0x28 offset, +0x2C count; jboy.h header). Empty when the table holds none.
inline std::string ShapeName(const Bytes& blob) {
  if (blob.size() < 8 + 0x30 || detail::BodyBe32(blob, 0x2C) == 0) return {};
  return detail::Name16(blob, detail::BodyBe32(blob, 0x28));
}

// One mesh record's g_f4MipmapBias (jboy.h header: the record at +0x14 + 0xB8 r, its parameter list +0x94 / +0x98) and the texture key of its sampDiffusePrm.
struct PartBias {
  bool names_bias = false;   // the record names g_f4MipmapBias (only such a part takes the game's write)
  float file_bias = 0.f;     // its stored x
  bool texture_ok = false;   // the sampDiffusePrm index (0 when the record names none) is a texture of the model
  std::string texture;       // that texture's name
};
inline PartBias PartOf(const Bytes& blob, uint32_t record) {
  PartBias pb;
  const uint32_t nmesh = detail::BodyBe32(blob, 0x10), mtab = detail::BodyBe32(blob, 0x14), ntex = detail::BodyBe32(blob, 0x1C), ttab = detail::BodyBe32(blob, 0x24);
  if (record >= nmesh) return pb;
  const size_t rec = size_t(mtab) + 0xB8ull * record;
  const uint32_t np = detail::BodyBe32(blob, rec + 0x94), plist = detail::BodyBe32(blob, rec + 0x98);
  int64_t diffuse = 0;   // sub_82C14868: a name the part lacks reads 0.0, index 0
  for (uint32_t k = 0; k < np && k < 512; ++k) {
    const uint32_t po = detail::BodyBe32(blob, size_t(plist) + 4ull * k);
    const std::string pname = detail::Name16(blob, po);
    const uint32_t kind = detail::BodyBe32(blob, size_t(po) + 16) >> 16;
    if (pname == "g_f4MipmapBias" && (kind == 0x0D || kind == 0x0A)) {
      pb.names_bias = true;
      const uint32_t w = detail::BodyBe32(blob, size_t(po) + 20);
      std::memcpy(&pb.file_bias, &w, 4);
    } else if (pname == "sampDiffusePrm" && kind == 0x0F) {
      diffuse = int32_t(detail::BodyBe32(blob, size_t(po) + 20));
    }
  }
  if (diffuse >= 0 && uint64_t(diffuse) < ntex) {
    pb.texture_ok = true;
    pb.texture = detail::Name16(blob, size_t(ttab) + 16ull * uint64_t(diffuse));
  }
  return pb;
}

// Sets Material::mip_bias of the meshes [first_mesh, m.meshes.size()) that one stage slot's JBOY `blob` added: a part naming g_f4MipmapBias takes its stored value, then, when the arena's
// gate is on (`gated`: the record's byte 24 and the table present), the table's (sub_824ED548's per-part loop). A part naming none keeps 0, as in the game: the table writes nothing for it
// and the model draw resets the register to 0 before each part's own parameters (sub_82C04710).
inline void Apply(const std::vector<Row>& rows, bool gated, const Bytes& blob, Model& m, size_t first_mesh) {
  const std::string shape = ShapeName(blob);
  for (size_t k = first_mesh; k < m.meshes.size(); ++k) {
    const Mesh& me = m.meshes[k];
    if (me.material < 0 || size_t(me.material) >= m.materials.size() || me.src_record < 0) continue;
    const PartBias pb = PartOf(blob, uint32_t(me.src_record));
    if (!pb.names_bias) continue;
    float v = pb.file_bias;
    if (gated && pb.texture_ok) v = BiasOf(rows, shape, pb.texture);
    m.materials[size_t(me.material)].mip_bias = v;
  }
}

}  // namespace assets::arena_mip_bias
