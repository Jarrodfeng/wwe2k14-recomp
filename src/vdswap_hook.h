// wwe2k14 - the VdSwap hook slot (S115 S3h, docs/research/s115/SPLIT3PROBE.md section 5): the one name director.h, runin.h, precompile.h,
// tron_export.h, upscale_guard.h and cinecam.h took from src/kernel_overrides.h, which reaches some 500 headers. They include this instead.
#pragma once

#include <cstdint>

namespace wwe2k14 {

// Session 16 (item 6, src/cinecam.h freeze cam): called every VdSwap on the guest thread after the input script
// step (null = nothing; set at install time only when its setting is on). Called by kernel_overrides.h's VdSwapOverride.
inline void (*g_vdswap_hook)(uint64_t frame) = nullptr;

}  // namespace wwe2k14
