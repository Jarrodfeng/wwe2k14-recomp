// logo_scale.hooks.cpp: the strong definitions of logo_scale.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_scale.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_scale.h"

//@ hook_units: mark replaces=1 wrap=0 lines=57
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
