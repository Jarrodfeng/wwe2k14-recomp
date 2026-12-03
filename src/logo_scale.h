// wwe2k14 - S113 LOGOSCALE (docs\research\s113\LOGOSCALE.md): a Create a Superstar logo / layer may be stretched past the game's size
// cap, up to the byte the size is stored in (the rule and why: src\logo_scale_core.h). A GAME-BEHAVIOUR CHANGE the players asked for
// (2026-12-02): it departs from the game on purpose, always on (no switch). Each hook runs the game's original first, then re-stores the
// one value the original clamped, with the cap moved from the table's 210 to the byte's 255; the game's table (the size's unit) is not
// touched, so a value up to 210 is stored exactly as the game stores it and every existing creation is unchanged.
//   sub_822D7EB8 / sub_822D7EF0: the layer record's width / height setters (record +17 / +18): the placement tool's apply, the saved-layer
//     loader and the layer copies all store through them.
//   sub_822D5810, row 8 only: the placement tool's per-frame step clamps its working sizes with it; every other row runs as the game's.
//   sub_822D8A30: copies one layer's placement into another with its own inline row-8 clamp: the record writer sub_822E3DA0 gives a
//     lettering group's other layers (types 52..57, same group word / 100) the placement just written, and sub_822E62C8 gives a new
//     layer the previous one's (S113 LOGOSCALE review: without it a stretched letter's siblings were cut back to 210).
//   sub_822D57B0, row 8 only (S113 LOGOEDIT): hands Create a Logo's transform step its stretch cap (row 8's float hi, 3.0); the hi becomes
//     +infinity, so a logo can be stretched without an upper limit there (rule: src\logo_scale_core.h kEditorScaleHiBits).
//   sub_822AAF90 (S113 LOGOMAP): answers Create an Arena's logo scale step its cap (200 %, 100 % for most logo kinds); the answer becomes
//     the u16 field's bound 65535 (rule: src\logo_scale_core.h kArenaScaleMax). Create a Championship (bounded only by its field) and
//     Superstar Threads (no logos) need no hook.
#pragma once

#include <cstdint>

#include <rex/hook.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include "logo_scale_core.h"

REX_EXTERN(__imp__sub_822D7EB8);  // the layer record's width setter (r3 record, r4 value): byte +17, clamped to row 8
REX_EXTERN(__imp__sub_822D7EF0);  // the layer record's height setter (r3 record, r4 value): byte +18, clamped to row 8
REX_EXTERN(__imp__sub_822D5810);  // clamps the int at r4 in place to row r3 of the range table
REX_EXTERN(__imp__sub_822D8A30);  // copies the placement of the record at r4 into r3 (sizes +17 / +18 clamped to row 8)
REX_EXTERN(__imp__sub_822D57B0);  // writes row r3's float lo / hi of the range table to [r4] / [r5]
REX_EXTERN(__imp__sub_822AAF90);  // Create an Arena: the scale cap of a logo (r3 category, r4 kind) in r3

namespace wwe2k14::logo_scale {

inline uint32_t LdWord(uint8_t* base, uint32_t at) {
  const uint8_t* q = rex::memory::GuestPtr(base, at);
  return (uint32_t(q[0]) << 24) | (uint32_t(q[1]) << 16) | (uint32_t(q[2]) << 8) | uint32_t(q[3]);
}

inline void StWord(uint8_t* base, uint32_t at, uint32_t v) {
  uint8_t* q = rex::memory::GuestPtr(base, at);
  q[0] = uint8_t(v >> 24), q[1] = uint8_t(v >> 16), q[2] = uint8_t(v >> 8), q[3] = uint8_t(v);
}

// The game's lower bound of the size (row 8's lo word, 0 in the image).
inline int32_t SizeLo(uint8_t* base) { return int32_t(LdWord(base, kScaleRowLo)); }

// After a setter's original: its size byte holds Clamp(v) (the game's own byte for any v up to 210).
inline void StoreSize(uint8_t* base, uint32_t record, uint32_t off, int32_t v) {
  rex::memory::GuestPtr(base, record + off)[0] = uint8_t(Clamp(v, SizeLo(base)));
}

}  // namespace wwe2k14::logo_scale

// sub_822D7EB8 (r3 the layer record, r4 the width): the original, then the width byte with the byte's cap (LOGOSCALE: departs from the
// game on purpose for a width above 210).
REX_HOOK_RAW(sub_822D7EB8) {
  const uint32_t record = ctx.r3.u32;
  const int32_t v = int32_t(ctx.r4.u32);
  __imp__sub_822D7EB8(ctx, base);
  wwe2k14::logo_scale::StoreSize(base, record, wwe2k14::logo_scale::kOffWidth, v);
}

// sub_822D7EF0 (r3 the layer record, r4 the height): as above for the height byte.
REX_HOOK_RAW(sub_822D7EF0) {
  const uint32_t record = ctx.r3.u32;
  const int32_t v = int32_t(ctx.r4.u32);
  __imp__sub_822D7EF0(ctx, base);
  wwe2k14::logo_scale::StoreSize(base, record, wwe2k14::logo_scale::kOffHeight, v);
}

// sub_822D5810 (r3 the row, r4 the int's address): the original; for row 8 (the size, used only by the placement tool's step) the int
// is then re-stored with the byte's cap (LOGOSCALE: departs from the game on purpose for a size above 210).
REX_HOOK_RAW(sub_822D5810) {
  namespace ls = wwe2k14::logo_scale;
  const uint32_t row = ctx.r3.u32, at = ctx.r4.u32;
  const bool size_row = row == ls::kScaleRow && at != 0;
  const int32_t v = size_row ? int32_t(ls::LdWord(base, at)) : 0;
  __imp__sub_822D5810(ctx, base);
  if (size_row) ls::StWord(base, at, uint32_t(ls::Clamp(v, ls::SizeLo(base))));
}

// sub_822D8A30 (r3 the record written, r4 the source record): the original, then the two size bytes copied with the byte's cap (LOGOSCALE:
// departs from the game on purpose for a size above 210). The source bytes are read first, so a source equal to r3 is still copied.
REX_HOOK_RAW(sub_822D8A30) {
  namespace ls = wwe2k14::logo_scale;
  const uint32_t record = ctx.r3.u32, src = ctx.r4.u32;
  const int32_t w = rex::memory::GuestPtr(base, src + ls::kOffWidth)[0], h = rex::memory::GuestPtr(base, src + ls::kOffHeight)[0];
  __imp__sub_822D8A30(ctx, base);
  ls::StoreSize(base, record, ls::kOffWidth, w);
  ls::StoreSize(base, record, ls::kOffHeight, h);
}

// sub_822D57B0 (r3 the row, r4 / r5 where its float lo / hi go): the original; for row 8 the hi is then +infinity. Its one row-8 caller is
// Create a Logo's transform step sub_833CDF50, which uses that hi only as the upper bound of its two stretch scales (LOGOEDIT: departs
// from the game on purpose, no upper bound; the step's 0.05 floor is its own constant and stays). Rows 5 / 6 run as the game's.
REX_HOOK_RAW(sub_822D57B0) {
  namespace ls = wwe2k14::logo_scale;
  const uint32_t row = ctx.r3.u32, hi_at = ctx.r5.u32;
  __imp__sub_822D57B0(ctx, base);
  if (row == ls::kScaleRow && hi_at != 0) ls::StWord(base, hi_at, ls::kEditorScaleHiBits);
}

// sub_822AAF90 (r3 the category, r4 the logo's kind): the original, then the answer is the u16 scale's bound. Its one caller is Create an
// Arena's scale step sub_83382A18, which lowers the stepped width / height to it (category 21's height to half of it) and stores them as
// u16 (LOGOMAP: departs from the game on purpose above 200 % / 100 %; values the game allows are stepped exactly as before).
REX_HOOK_RAW(sub_822AAF90) {
  namespace ls = wwe2k14::logo_scale;
  __imp__sub_822AAF90(ctx, base);
  ctx.r3.u64 = uint64_t(ls::kArenaScaleMax);
}
