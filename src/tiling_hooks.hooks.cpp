// tiling_hooks.hooks.cpp: the strong definitions of tiling_hooks.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of tiling_hooks.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "tiling_hooks.h"

//@ hook_units: mark replaces=1 wrap=0 lines=122
// 0x82C22BCC in sub_82C22AF8: the layout at scene object + 12 is final (table, fallback or custom).
void wwe2k14_tiling_layout_chosen(PPCRegister& r1, PPCRegister& r31) {
  using namespace wwe2k14::tiling;
  const uint32_t object = r31.u32;
  Build build;
  build.object = object;
  build.caller = Load(r1.u32 + kSavedReturnFromR1);
  build.width = Load(object + kLayoutWidth);
  build.height = Load(object + kLayoutHeight);
  build.game_type = Load(object + kLayoutType);
  build.game_tiles = Load(object + kLayoutTiles);
  for (uint32_t i = 0; i < 4; ++i) build.game_tile0[i] = Load(object + kLayoutTile0 + 4 * i);
  // Same signed test as the engine (sub_82C22AF8 and sub_82C222D0).
  build.custom = int32_t(Load(object + kCustomWidth)) > 0 && int32_t(Load(object + kCustomHeight)) > 0;

  const bool force = REXCVAR_GET(wwe2k14_force_no_msaa);
  if (!force) {
    build.force = Force::kOff;
  } else if (build.game_type == 0) {
    build.force = Force::kAlreadyNoMsaa;
  } else if (int32_t(build.width) <= 0 || int32_t(build.height) <= 0) {
    build.force = Force::kBadSize;
  } else if (!FitsEdramWithoutMsaa(build.width, build.height)) {
    build.force = Force::kTooBigForEdram;
  } else {
    // The engine's own 1-tile layout (what sub_82C222D0 writes when no table entry matches), with type 0.
    Store(object + kLayoutType, 0);
    Store(object + kLayoutTiles, 1);
    Store(object + kLayoutTile0 + 0, 0);
    Store(object + kLayoutTile0 + 4, 0);
    Store(object + kLayoutTile0 + 8, build.width);
    Store(object + kLayoutTile0 + 12, build.height);
    build.force = Force::kApplied;
  }
  t_build = build;

  std::lock_guard lock(g_mutex);
  if (ObjectState* state = FindObject(object, true)) state->built_with_force = force ? 1 : 0;
}

// 0x82C22BE4 in sub_82C22AF8: r11 = layout MSAA type; zero skips creating the scene targets.
void wwe2k14_tiling_create_gate(PPCRegister& r11, PPCRegister& r31) {
  using namespace wwe2k14::tiling;
  if (t_build.object == r31.u32 && t_build.force == Force::kApplied && r11.u32 == 0) r11.u64 = 1;
}

// 0x82C22C58 in sub_82C22AF8: targets created (or skipped); r26 / r25 = requested type / flag. Log only.
void wwe2k14_tiling_scene_built(PPCRegister& r1, PPCRegister& r25, PPCRegister& r26, PPCRegister& r31) {
  using namespace wwe2k14::tiling;
  const uint32_t object = r31.u32;
  Build build = t_build;
  t_build = Build{};
  const bool have_build = build.object == object;
  if (!have_build) build.caller = Load(r1.u32 + kSavedReturnFromR1);

  const uint32_t type = Load(object + kLayoutType);
  const uint32_t tiles = Load(object + kLayoutTiles);
  std::array<uint32_t, 4> tile0{};
  for (uint32_t i = 0; i < 4; ++i) tile0[i] = Load(object + kLayoutTile0 + 4 * i);
  const uint32_t color = Load(object + kColorTarget);
  const uint32_t depth = Load(object + kDepthTarget);

  std::string picked = "unknown (layout hook did not run)";
  if (have_build) {
    picked = fmt::format("type {} ({}), {} tile(s) from the {}, {}x{}, tile 0 = ({},{})-({},{})", build.game_type,
                         MsaaName(build.game_type), build.game_tiles, build.custom ? "custom layout" : "table/fallback",
                         build.width, build.height, build.game_tile0[0], build.game_tile0[1], build.game_tile0[2],
                         build.game_tile0[3]);
  }
  // What makes a build "the same" (the target addresses are left out: they can change on every rebuild).
  const std::string key = fmt::format(
      "scene object 0x{:08X}, {}: requested type {} ({}), layout flag {} ({}); game picked {}; built type {} ({}), "
      "{} tile(s), tile 0 = ({},{})-({},{}), {}; force_no_msaa: {}",
      object, CallerName(build.caller), r26.u32, MsaaName(r26.u32), r25.u32,
      r25.u32 ? "horizontal bands" : "vertical strips", picked, type, MsaaName(type), tiles, tile0[0], tile0[1],
      tile0[2], tile0[3], color && depth ? "colour and depth targets created" : "NO scene targets",
      have_build ? ForceName(build.force) : "?");

  std::lock_guard lock(g_mutex);
  ObjectState* state = FindObject(object, true);
  if (!state) {
    REXLOG_INFO("[wwe2k14][tiling] {} (colour 0x{:08X}, depth 0x{:08X}; object table full)", key, color, depth);
    return;
  }
  ++state->builds;
  if (key == state->last_key) {
    ++state->identical;
    uint64_t power = 10;
    while (power < state->identical) power *= 10;
    if (state->identical == power) {
      REXLOG_INFO("[wwe2k14][tiling] scene object 0x{:08X}: the same build again, {} times in a row ({} builds of "
                  "this object so far)", object, state->identical + 1, state->builds);
    }
    return;
  }
  REXLOG_INFO("[wwe2k14][tiling] {} (colour 0x{:08X}, depth 0x{:08X}; build {} of this object{})", key, color, depth,
              state->builds,
              state->identical ? fmt::format("; the previous line repeated {} more times", state->identical) : "");
  state->last_key = key;
  state->identical = 0;
}

// 0x82BA8674 in sub_82BA84E8: r11 = scene object + 4, r4 = render device + 320, r3 = scene object.
void wwe2k14_tiling_rebuild_check(PPCRegister& r3, PPCRegister& r4, PPCRegister& r11) {
  using namespace wwe2k14::tiling;
  const int want = REXCVAR_GET(wwe2k14_force_no_msaa) ? 1 : 0;
  const uint32_t object = r3.u32;
  int built = -1;
  {
    std::lock_guard lock(g_mutex);
    ObjectState* state = FindObject(object, false);
    if (!state || state->built_with_force < 0 || state->built_with_force == want) return;
    // Scene open (between sub_82C224A0 and the end-of-frame sub_82C227E8): try again on a later pass.
    if (Load(object + kSceneOpen) != 0) return;
    built = state->built_with_force;
    state->built_with_force = want;  // the rebuild's layout hook records the same value
  }
  r11.u64 = uint32_t(r4.u32 + 1);  // any value other than r4: the game takes its rebuild branch
  REXLOG_INFO("[wwe2k14][tiling] wwe2k14_force_no_msaa is now {} (scene object 0x{:08X} was built with {}): asking "
              "the game to rebuild its scene targets (requested type {}, built for type {})",
              want ? "true" : "false", object, built ? "true" : "false", r4.u32, Load(object + kBuiltType));
}
