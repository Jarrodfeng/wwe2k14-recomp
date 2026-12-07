// S103 lane RBC: the hook that opens the thumbnail scope (thumb_scope.h). Included once, from d3d_textures.h (both builds: the 2D tap that reads the scope runs in both).
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
#pragma once

#include <rex/hook.h>

#include "../d3d_layer.h"  // Ld32
#include "thumb_scope.h"

REX_EXTERN(__imp__sub_8274FF48);

// hooks: thumb_scope_hook.hooks.cpp
