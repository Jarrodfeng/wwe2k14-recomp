// S103 FXF: notes the 'gGsf' node's state after each run of its per-frame method (src\scene_live\gsf_latch.h; FXP.md adversary C, review fixes 2 / 3). Read-only: the original runs first, then r3 + 16 (index),
// r3 + 20 (t) and the four words it wrote into S+208..+220 are read.
#pragma once

#include <rex/hook.h>
#include <rex/ppc/context.h>

#include <cstdint>
#include <cstring>

#include "scene_live/gsf_latch.h"

REX_EXTERN(__imp__sub_825B7A38);

// hooks: gsf_tint_hook.hooks.cpp
