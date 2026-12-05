// S112 CAMBLOCK-A (docs\research\s112\CAMBLOCK.md): a stream draw's camera block. A vertex variant with Variant::camera != 0 (the yBG_ / yProp_
// families) reads ViewProj / EyePos from the per-view block at set 0 binding 2, not from its own block; the binder fills that block from the game's
// own rows (the registry's camera_ranges: {reg, count, offset into the camera block}) and the draw carries its offset (rdr::DrawOp::cam_constants).
// A template like pack_once.h (Variant: camera_ranges, camera_count; Bank: CopyBytes(off, n, dst)) so an offline unit can run the shipped code.
// Rows a variant does not read stay zero, as in the per-draw block before.
#pragma once
#include <algorithm>
#include <cstdint>

#include "../renderer/frame_builder.h"

namespace rdr_adapter {

template <class Variant, class Bank>
inline uint32_t PackCameraInto(const Variant& variant, const Bank& bank, rdr::FrameBuilder& builder, uint32_t block_bytes) {
  uint32_t offset = 0;
  uint8_t* block = builder.ReserveConstants(block_bytes, offset);   // aligned like PushConstants, zeroed
  for (uint32_t r = 0; r < variant.camera_count; ++r) {
    const auto& range = variant.camera_ranges[r];
    if (uint32_t(range.offset) >= block_bytes) continue;
    const uint32_t n = std::min<uint32_t>(uint32_t(range.count) * 16, block_bytes - uint32_t(range.offset));
    bank.CopyBytes(uint32_t(range.reg) * 16, n, block + range.offset);
  }
  return offset;
}

}  // namespace rdr_adapter
