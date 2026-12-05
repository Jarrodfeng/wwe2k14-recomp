// S112 CAMBLOCK-A (docs\research\s112\CAMBLOCK.md): the scene front end's per-view camera block. The yBG_ / yProp_ vertex variants read
// ViewProj / EyePos from ONE block per view (set 0 binding 2, CameraConstants { vec4 ViewProj[4]; vec4 EyePos; }: tools\renderer\camera_block.py),
// no longer from each draw's own block. FrontEnd::Record pushes the frame camera's block once (per kind below, at the first draw that reads it)
// and every opted draw carries its offset (rdr::DrawOp::cam_constants).
//
// The bytes are exactly what the per-draw resolvers wrote into the draw's own block before (so the picture is byte-identical):
//   plain draw  (front_end.cpp Resolve):        ViewProj row k = column k of the row-vector matrix; EyePos = (eye, 1)
//   char draw   (char_effects.cpp ResolveChar): the same, row 1 times `mirror`; EyePos.y times `mirror`
// Pure: no renderer or registry include.
#pragma once
#include <cstdint>

namespace rdr_scene::cam_block {

constexpr uint32_t kFloats = 20;   // 80 bytes (rdr::fx::kCameraBlockBytes)

// vp = 16 floats (row vectors), eye = 3 floats. char_draw = a wrestler material's draw (ResolveChar's rule), mirror = its CharCtx::mirror.
inline void Fill(const float* vp, const float* eye, bool char_draw, float mirror, float out[kFloats]) {
  for (uint32_t k = 0; k < 4; ++k)
    for (int i = 0; i < 4; ++i)
      out[4 * k + uint32_t(i)] = char_draw ? (i == 1 ? mirror : 1.f) * vp[i * 4 + int(k)] : vp[i * 4 + int(k)];
  out[16] = eye[0];
  out[17] = char_draw ? mirror * eye[1] : eye[1];
  out[18] = eye[2];
  out[19] = 1.f;
}

}  // namespace rdr_scene::cam_block
