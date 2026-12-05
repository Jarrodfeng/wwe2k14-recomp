// S112 TILELINEAR: the stream-free (OFF) build's glue for pack_skip_core.h (why: that file's header). Included by caw_portrait.h, which owns the one
// hook of xg_untile_to_buffer sub_82CFA318 and asks SkipUntile first; this file owns the hook of xg_convert_8888_to_dxt1 sub_82CFD8F0.
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
#pragma once

#include "../keep_stream.h"

#if !WWE2K14_STREAM()

#include <atomic>
#include <cstdint>

#include <rex/hook.h>
#include <rex/logging.h>

#include "pack_skip_core.h"

REX_EXTERN(__imp__sub_82CFD8F0);

namespace wwe2k14::pack_skip {

inline std::atomic<uint64_t> g_untiles_skipped{0}, g_encodes_skipped{0};

inline void Note(std::atomic<uint64_t>& n, const char* what, Site s) {
  const uint64_t k = n.fetch_add(1, std::memory_order_relaxed) + 1;
  if (k == 1 || (k & (k - 1)) == 0)   // the first, then at powers of two
    REXLOG_INFO("[rdr][pack_skip] {} skipped at {} (total {}): the game's CPU repack of a GPU picture only our renderer draws", what, SiteName(s), k);
}

// True when this untile call is one of the three repack sites (the original must not run).
inline bool SkipUntile(uint32_t lr) {
  const Site s = UntileSite(lr);
  if (s == Site::None) return false;
  Note(g_untiles_skipped, "untile", s);
  return true;
}

}  // namespace wwe2k14::pack_skip

// SKIP-ORIGINAL: the DXT encode of an untiled buffer at the three repack sites (R4 / R5 / R6) does not run; every other caller runs the original
REX_HOOK_RAW(sub_82CFD8F0) {
  const wwe2k14::pack_skip::Site s = wwe2k14::pack_skip::EncodeSite(uint32_t(ctx.lr));
  if (s != wwe2k14::pack_skip::Site::None) {
    wwe2k14::pack_skip::Note(wwe2k14::pack_skip::g_encodes_skipped, "encode", s);
    return;
  }
  __imp__sub_82CFD8F0(ctx, base);
}

#endif  // !WWE2K14_STREAM()
