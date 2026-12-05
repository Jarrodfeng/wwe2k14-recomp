// S112 TILELINEAR (docs\research\s112\TILELINEAR.md): the stream-free (OFF) build drops the game's CPU repack of three GPU compositions whose
// product only our renderer could sample, and our renderer draws its own instead. Pure: no game, REX or SDK includes (tools\renderer\pack_skip_unit.cpp).
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
//
// The game composes a picture on the GPU, then locks the target, untiles it into a CPU buffer (xg_untile_to_buffer sub_82CFA318) and encodes that
// buffer to DXT (xg_convert_8888_to_dxt1 sub_82CFD8F0) into a texture a model samples. On the 360 the resolve landed where the CPU read. In the OFF
// build no resolve ever runs, so both steps work on memory nothing wrote, and the encoded texture is not what we draw:
//   R4  sub_83417E20, the composite attire pack (CEditExSSCompositTexture): we compose on the host (attire_compose.h, live_assets.cpp ApplyCompositeAttire);
//   R5  sub_83327A08, a created title's stock-belt recolour: drawn through the THB change-colour row, the guest bytes are never drawn (readback_ours.h R5);
//   R6  sub_833A1A40, the Superstar Threads entrance-prop recolour: composed at draw time (readback_ours.h R6).
// The untile buffer is read only by the encode, the encode's return value is never read, and the encoded texture is drawn by nothing of the game's
// CPU code (docs\research\s112\TILELINEAR.md claim rows). So both calls at these three sites are skipped: a 360 habit removed, not a picture change.
// Every other caller of the two functions runs the original (the portrait's untile G3, the read-back sites R2 / R7 / R8 / R9 whose untiled bytes the
// game saves, the logo and title-piece encoders).
#pragma once

#include <cstdint>

namespace wwe2k14::pack_skip {

enum class Site : uint8_t { R4, R5, R6, None };

struct Lr {
  uint32_t lr;
  Site site;
};

// Return addresses (the instruction after the `bl`), each from the caller's listing (q callers sub_82CFA318 / sub_82CFD8F0, q asm).
inline constexpr Lr kUntile[] = {
    {0x83418048, Site::R4},   // sub_83417E20: bl 0x82cfa318 at 0x83418044 (atlas level -> [this+180])
    {0x83327B44, Site::R5},   // sub_83327A08: bl 0x82cfa318 at 0x83327B40
    {0x833A1B7C, Site::R6},   // sub_833A1A40: bl 0x82cfa318 at 0x833A1B78
};
inline constexpr Lr kEncode[] = {
    {0x8341815C, Site::R4},   // sub_83417E20: bl 0x82cfd8f0 at 0x83418158 (first level, with the source rect)
    {0x83418194, Site::R4},   // sub_83417E20: bl 0x82cfd8f0 at 0x83418190 (the other levels)
    {0x83327BC8, Site::R5},   // sub_83327A08: bl 0x82cfd8f0 at 0x83327BC4 (DXT5 into the belt texture)
    {0x833A1C00, Site::R6},   // sub_833A1A40: bl 0x82cfd8f0 at 0x833A1BFC (DXT5 into the prop texture)
};

template <size_t N>
inline Site Find(const Lr (&table)[N], uint32_t lr) {
  for (const Lr& e : table)
    if (e.lr == lr) return e.site;
  return Site::None;
}

// The site whose untile / encode call this return address is, or Site::None (the original runs).
inline Site UntileSite(uint32_t lr) {
#if defined(WWE2K14_PACK_SKIP_PLANT) && WWE2K14_PACK_SKIP_PLANT == 1   // planted twin 1: every untile is skipped (the portrait's and the saved read-backs' too)
  (void)lr;
  return Site::R4;
#else
  return Find(kUntile, lr);
#endif
}
inline Site EncodeSite(uint32_t lr) {
#if defined(WWE2K14_PACK_SKIP_PLANT) && WWE2K14_PACK_SKIP_PLANT == 2   // planted twin 2: the first R4 encode is missed (it would still encode a whole level)
  if (lr == 0x8341815C) return Site::None;
#endif
  return Find(kEncode, lr);
}

inline const char* SiteName(Site s) {
  switch (s) {
    case Site::R4: return "R4 attire pack";
    case Site::R5: return "R5 belt recolour";
    case Site::R6: return "R6 prop recolour";
    default: return "none";
  }
}

}  // namespace wwe2k14::pack_skip
