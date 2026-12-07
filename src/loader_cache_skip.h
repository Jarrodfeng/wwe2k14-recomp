// wwe2k14 - S105 A6S: drop the loader's RAM file-cache COPY (a 360 habit; fixes the Move-set screen deadlock on slow machines, A6).
// Hook: sub_82C54DE0 (r3 = cache object [0x839400AC], r4 = request; the only caller sub_82C3D490 @0x82C3D53C ignores r3). Guest loader code on
// the read-end thread: runs in both builds (not under REX_HOOK_RAW(sub_82C04DF0)). No Win32 calls (Android). Decision: loader_cache_skip_pred.h.
#pragma once

#include "loader_cache_skip_pred.h"
#ifndef WWE2K14_LCS_UNIT  // the unit (tools/tests/loader_cache_skip_test.cpp) stubs the SDK and runs this hook itself
#include "load_probe.h"  // SafeRead32
REX_EXTERN(sub_82C54580);  // the cache's move of a request's buffer into a cache record (r3 = cache object, r4 = request)
#endif

REXCVAR_DECLARE(bool, wwe2k14_loader_cache_copy);

// hooks: loader_cache_skip.hooks.cpp
REXCVAR_DECLARE(bool, wwe2k14_loader_cache_hits);

