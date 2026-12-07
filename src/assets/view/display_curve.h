// S115 V3LIGHTPOST (docs\research\s115\V3LIGHTPOST.md): the display curve the Arena Viewer's frame ends with. The game build's present applies the GAME's 256-entry table to every channel of the
// finished picture (rdr_present.frag; SceneHost::Handle takes the table the game set through its gamma emitter 0x82CBABB0: renderer_game\frame_tick.h DisplayCurve). The viewer has no game to set
// one, so the table is the curve the game's table follows at its default brightness: the BT.709 encode of the sRGB decode [L fitted: docs\renderer\LIVE_ADAPTER.md "The display table" measured
// 16 -> 6, 32 -> 16, 64 -> 48, 128 -> 115, 192 -> 185; this curve gives 6, 17, 48, 115, 185], the curve the viewer's own backends have applied since S97 (renderer_rdr.cpp DisplayCurve).
// Pure; one table for the viewer's present (scene_draw_own.cpp), its shots and tools\scene\rsc_draw.cpp (final_own.h FinalSteps::Curve), and its clear colour (writer_post.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace view::display_curve {

inline float Encode(float v) {   // a linear-light picture value -> the displayed value
  const float l = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
  return l < 0.018f ? 4.5f * l : 1.099f * std::pow(l, 0.45f) - 0.099f;
}
inline float Decode(float v) {   // the inverse: the picture value that displays as `v` (a clear colour asked in display values)
  const float l = v < 0.081f ? v / 4.5f : std::pow((v + 0.099f) / 1.099f, 1.f / 0.45f);
  return l <= 0.0031308f ? 12.92f * l : 1.055f * std::pow(l, 1.f / 2.4f) - 0.055f;
}
// 256 x RGBA8 (rdr::Renderer::SetDisplayCurve's layout): entry i = Encode(i / 255) in r, g, b, alpha 255.
inline void Table(uint8_t rgba[1024]) {
  for (int i = 0; i < 256; ++i) {
    const uint8_t v = uint8_t(std::lround(std::min(std::max(Encode(float(i) / 255.f), 0.f), 1.f) * 255.f));
    rgba[4 * i] = rgba[4 * i + 1] = rgba[4 * i + 2] = v, rgba[4 * i + 3] = 255;
  }
}

}  // namespace view::display_curve
