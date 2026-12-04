// S112 TASSELS (docs\research\s112\TASSELS.md): the latch's read of a cloth piece's posed vertices (the game's Havok Cloth output), for record sections 74 / 75
// (renderer_scene\cloth_rows.h has the game's rule and the record side). Pure: includes only our pure headers; the contributor and tools\scene\cloth_rows_unit.cpp run THIS code.
// When: at the latch, the update thread parked; the cloth job that writes these arrays was waited before the walk (cloth_rows.h), so they are this period's finished vertices.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "inputs_core.h"   // ReadFn, ReadWord, Swap32
#include "slot_piece.h"    // ClothPartRead
#include "../renderer_scene/cloth_rows.h"   // g_cloth_census

namespace scene_inputs {

// inst +8: the cloth model (class 0x820218F8) of a cloth instance, 0 for every other one. sub_8259E720 sets it on both cloth paths of a character in a slot below 6: the model the
// instance builds itself (+0x1F8) or the descriptor's prebuilt one (entry +12, built by the piece factory sub_8271EF80 +0x9D4 / +0xA24 when the load has its record: +0x1B8); inst +0
// is the same model (+0x228). The game's own cloth test is this word: the step toggle (sub_8259D638), the step (sub_8259D748, slot 54) and the draw (sub_8259D6E8) run on every
// instance whose +8 is non-zero. Byte +39 is NOT the test: it is 1 only when the instance owns the model (+0x220; the release sub_8259D148 frees +8 only then), 0 on the record path.
inline constexpr uint32_t kSubmClothModel = 8;
// The cloth model (class 0x820218F8): +372 the part count, +912 the deformer entry table (one word per part, 0 = no entry: sub_82C18668 / sub_82C18758).
// A deformer entry (sub_82C18008): +4 the part's mesh record (its +0 = the vertex count), +8 the float4 positions, +12 the float4 normals.
inline constexpr uint32_t kClothModelParts = 372, kClothModelEntries = 912, kClothEntryDesc = 4, kClothEntryPos = 8, kClothEntryNrm = 12;
// The cloth model's +612: 1 = the character's cloth is off (sub_82647980 +0x20 stores (char+3884 == 0) every frame and takes the cloth out of the job). Its draw then records no op 18 and
// points every part back at its ORIGINAL stream (sub_82C189F0 0x82C18A74..0x82C18A8C), drawn with the part table +396 (sub_82C04DF0 0x82C059B8..0x82C059D4): the arrays are not drawn
// (what the game draws instead: cloth_rows.h kClothOffPart).
inline constexpr uint32_t kClothModelOff = 612;
inline constexpr uint32_t kClothMaxVerts = 65536;   // the game's index buffers are u16 (a part cannot address more)
inline constexpr uint32_t kClothMaxParts = 4096;    // a corrupt-read guard on the game's own count, not a cap on real data (a JBOY holds far fewer meshes)

// One part's float4 array -> xyz into `pv` (6 floats a vertex; `slot` 0 = position, 3 = normal). false = unreadable or not finite.
inline bool ReadClothArray(ReadFn read, uint32_t addr, uint32_t count, int slot, std::vector<float>& pv) {
  if (addr < 0x10000) return false;
  static thread_local std::vector<uint32_t> raw;
  raw.resize(size_t(count) * 4);
  if (!read(addr, raw.data(), raw.size() * 4)) return false;
  for (uint32_t k = 0; k < count; ++k)
    for (int c = 0; c < 3; ++c) {
      const uint32_t w = Swap32(raw[size_t(k) * 4 + size_t(c)]);
      float f;
      std::memcpy(&f, &w, 4);
      if (!std::isfinite(f)) return false;
      pv[size_t(k) * 6 + size_t(slot + c)] = f;
    }
  return true;
}

// Every deformer part of cloth model `model`. false = unreadable (out is cleared): the draw side then has no rows for the piece (cloth_rows.h ClothDraw::NoRows), never a guess.
inline bool ReadClothParts(ReadFn read, uint32_t model, uint32_t piece_id, std::vector<ClothPartRead>& out) {
  out.clear();
  uint32_t nparts = 0, table = 0;
  if (model < 0x10000 || !ReadWord(read, model + kClothModelParts, nparts) || !ReadWord(read, model + kClothModelEntries, table)) return false;
  if (table == 0 || nparts == 0) return true;   // no deformer table: nothing to carry
  if (nparts > kClothMaxParts) return false;
  for (uint32_t p = 0; p < nparts; ++p) {
    uint32_t e = 0, desc = 0, pos = 0, nrm = 0, count = 0;
    if (!ReadWord(read, table + 4 * p, e)) return out.clear(), false;
    if (e == 0) continue;   // no entry for this part (the game made none)
    if (!ReadWord(read, e + kClothEntryDesc, desc) || !ReadWord(read, e + kClothEntryPos, pos) || !ReadWord(read, e + kClothEntryNrm, nrm) || desc < 0x10000 || !ReadWord(read, desc, count))
      return out.clear(), false;
    if (count == 0 || count > kClothMaxVerts) return out.clear(), false;
    ClothPartRead r;
    r.piece_id = piece_id, r.part = p;
    r.pv.assign(size_t(count) * 6, 0.f);
    if (!ReadClothArray(read, pos, count, 0, r.pv) || !ReadClothArray(read, nrm, count, 3, r.pv)) return out.clear(), false;
    out.push_back(std::move(r));
  }
  return true;
}

// The SUBM instance's cloth model (inst +8), then its parts. A non-cloth instance reads one word and leaves `out` empty.
inline void PushClothOff(uint32_t piece_id, std::vector<ClothPartRead>& out) {
  rdr_scene::g_cloth_census.cloth_off.fetch_add(1, std::memory_order_relaxed);
  ClothPartRead r;
  r.piece_id = piece_id, r.part = rdr_scene::kClothOffPart;
  out.push_back(std::move(r));
}
inline void ReadPieceCloth(ReadFn read, uint32_t inst, uint32_t piece_id, std::vector<ClothPartRead>& out) {
  out.clear();
  uint32_t model = 0, off = 0;
  if (!ReadWord(read, inst + kSubmClothModel, model)) return;
  if (model == 0) {   // no cloth model: a 10500 / 10501 piece of a character in slots 6-8 is a plain model (sub_8259E720 +0x310 / +0x32C); its +612 is 1 from the model init
                      // (sub_82BD5978 +0x5C) and only the cloth step toggle writes it (sub_82647980, cloth instances only), so the game draws it as cloth off (cloth_rows.h kClothOffPart)
    if (rdr_scene::ClothPieceKey(int(piece_id))) PushClothOff(piece_id, out);
    return;
  }
  if (!ReadWord(read, model + kClothModelOff, off)) { rdr_scene::g_cloth_census.parts_unreadable.fetch_add(1, std::memory_order_relaxed); return; }
  if (off) return PushClothOff(piece_id, out);   // the game draws the original stream, not the arrays: the off marker only (cloth_rows.h kClothOffPart), never the stale arrays
  if (ReadClothParts(read, model, piece_id, out)) rdr_scene::g_cloth_census.parts_read.fetch_add(out.size(), std::memory_order_relaxed);
  else rdr_scene::g_cloth_census.parts_unreadable.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace scene_inputs
