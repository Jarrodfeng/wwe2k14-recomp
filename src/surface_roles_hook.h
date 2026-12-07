// wwe2k14 - Session 101 (renderer arc A1b, docs\renderer\NAMES.md "Surface roles"): remember which game function created each render-target
// header, so the renderer gives each surface the role its creator declares instead of guessing from its shape (the 16:9 rule).
// The surface creator sub_82CA88E0 takes r3 width, r4 height, r5 format word and returns the 48-byte header it allocated (listing read
// S101; docs\systems\render_targets.md). Creates happen at loads, not per frame: always recorded (the reader may start later).
#pragma once

#include <rex/hook.h>
#include <rex/ppc/context.h>

#include <cstdint>

#include "renderer_adapter/surface_creators.h"

// hooks: surface_roles_hook.hooks.cpp
