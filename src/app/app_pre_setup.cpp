// S115 SPLIT S3 (tools/compile/app_units.py): Wwe2k14App, the settings: where the game files are, and every default applied before the runtime starts. The class is declared in src/wwe2k14_app.h; this unit is a member of the
// main group (CMakeLists.txt WWE2K14_MAIN_SOURCES: src/pch_main.h is its precompiled header). Moved verbatim out of the class.
#include "../wwe2k14_app.h"

// S115 S3 commit 2: what these bodies name, each header the one that declares it (SPLIT3PROBE section 4; the compiler judges the list).
#include "app_cvars.h"
#include "../android_dev_flags.h"
#include "../android_driver.h"
#include "../android_pace.h"
#include "../blackbox.h"
#include "../bundle3.h"
#include "../d3d_owned.h"
#include "../d3d_textures.h"  // defines d3d_tex::OnDraw (declared only in d3d_layer.h, which this unit reaches)
#include "../direct_start.h"
#include "../director.h"
#include "../display_mode.h"
#include "../dlaa.h"
#include "../dlc.h"
#include "../gfx_menu.h"
#include "../gfx_settings.h"
#include "../gpu_pick.h"
#include "../guest_gpu_only.h"
#include "../intel_exact_mul.h"
#include "../light_renderer.h"
#include "../low_power.h"
#include "../low_ram.h"
#include "../native_frame.h"
#include "../owner_timing.h"
#include "../photo_mode.h"
#include "../present_safe.h"
#include "../ramp_menu.h"
#include "../renderer_adapter/skips_auto.h"
#include "../renderer_game/removed_switches.h"  // wwe2k14_rdr_scene, wwe2k14_scene_records (the stream's switches as constants)
#include "../replay.h"
#include "../reshoot.h"
#include "../save_slot_start.h"
#include "../shared_root.h"
#include "../slow_frame.h"
#include "../thread_placement.h"
#include "../ultrawide.h"
#include "../vulkan_layers.h"
#include "../xdet_check.h"

void Wwe2k14App::OnConfigurePaths(rex::PathConfig& paths) {
    // Session 77 (P7): the tester check's profile first (over every other source; no wwe2k14.toml).
    wwe2k14::xdet_check::ConfigurePaths(paths);
    // Keep far more log history than ReXGlue's default (5 MB files): GPU warnings can fill 5 MB in ~13 s,
    // which rotated away the whole match before a crash (wwe2k14_014). This is the last hook before
    // logging is configured. Command-line values still win; a config-file value would not.
    // Session 26: this build's code is recompiled from the disc's default.xex (0.0.0.2, no title update). A
    // default.xexp (title update) next to it would patch the data under unpatched code: ReXGlue logs and ignores it.
    for (auto [name, value] : {std::pair{"log_max_file_size_mb", "100"}, std::pair{"log_max_files", "20"},
                               std::pair{"xex_apply_patch", "false"}}) {
      if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) rex::cvar::SetFlagByName(name, value);
    }

    // --game_data_root may be a folder or (Session 26) a disc image file (.iso); ReXGlue mounts either as GAME:.
    if (paths.game_data_root.empty()) {
      auto dir = rex::filesystem::GetExecutableFolder();
      for (int depth = 0; depth < 6; ++depth) {
        auto candidate = dir / "game_data" / "extracted";
        if (std::filesystem::is_regular_file(candidate / "default.xex")) {
          paths.game_data_root = candidate;
          break;
        }
        if (dir == dir.parent_path()) break;
        dir = dir.parent_path();
      }
    }
    wwe2k14::direct_start::Configure(paths);  // Session 53: a release started directly (no game files found yet; returns at once when they are known)
    // S115 SLOTDIRECT (save slots): the save folder is final here (the command line, the launcher's settings file, or the SDK's default). When it
    // holds save slots and no --wwe2k14_shared_root was given, the game takes the launcher's active slot as its save folder, the folder itself as
    // the shared root and the slot's logo count (or stops with a message on a half-moved save). Before MoveCache and every reader of either.
    wwe2k14::save_slot_start::Apply(paths.user_data_root);
    // S115 GAMEROOT (save slots): the SDK's default cache (<user data>\cache: the shader and pipeline stores, the CAW and picture indexes) is the
    // machine's, not one save slot's: under --wwe2k14_shared_root when that is set. An explicit --cache_root stays where it was asked. After
    // direct_start::Configure (a user root it changes takes the default cache with it) and the slot pick (a slot's default cache is <root>\cache,
    // the shared root's already).
    wwe2k14::shared_root::MoveCache(wwe2k14::shared_root::Root(paths.user_data_root), paths.user_data_root,
                                    rex::cvar::GetFlagSource("cache_root") == rex::cvar::Source::kDefault, paths.cache_root);
  }

void Wwe2k14App::OnPreSetup(rex::RuntimeConfig& config) {
    wwe2k14::blackbox::Step("set-up: settings");
    wwe2k14::android_dev_flags::Apply();  // S101 lane 127: a +dev APK reads <files>/dev_flags.txt (the --wwe2k14_rdr_*_ours / --wwe2k14_scene_* switches); first, before anything reads them
    wwe2k14::present_safe::ApplyAtStart();  // S114 MALIDIAG BAND-AID: a phone whose boot check found the present black starts with every state baked and the cleared present (before bundle 3)
    // S101: the Check K promotions default on (branch only; see wwe2k14_s101_promotions). Before the owner test below, which reads wwe2k14_rdr_owner.
    // Phone too since 2026-11-13 11:1x (Jarrod: "How am I meant to test the work of tonight without an apk that actually switches it on?"); a +dev APK's
    // dev_flags.txt (applied just above) still wins per switch, and --wwe2k14_s101_promotions=false there gives the old phone defaults.
    if (REXCVAR_GET(wwe2k14_s101_promotions)) {
      int applied = 0;
      for (const char* name : {"wwe2k14_rdr_owner", "wwe2k14_scene_records", "wwe2k14_scene_light_states",
                               "wwe2k14_rdr_crowd_ours", "wwe2k14_rdr_crowd_floor", "wwe2k14_rdr_crowd_skip_skin", "wwe2k14_rdr_crowd_cards",
                               "wwe2k14_rdr_crowd_props_ours", "wwe2k14_rdr_arena_ours", "wwe2k14_rdr_arena_thin", "wwe2k14_rdr_wrestlers_ours",
                               "wwe2k14_rdr_wrestlers_thin", "wwe2k14_rdr_ring_ours", "wwe2k14_rdr_ring_thin", "wwe2k14_rdr_flash_ours",
                               "wwe2k14_rdr_props_ours", "wwe2k14_rdr_particles_ours", "wwe2k14_rdr_ui_ours", "wwe2k14_rdr_ui_text_ours",
                               "wwe2k14_rdr_shadow_casters_ours", "wwe2k14_rdr_shadows_ours", "wwe2k14_rdr_rim_ours", "wwe2k14_rdr_screens_ours",
                               "wwe2k14_rdr_post_ours", "wwe2k14_rdr_movie_ours", "wwe2k14_rdr_ui_quads_ours", "wwe2k14_rdr_small_passes_ours",
                               "wwe2k14_rdr_circles_ours", "wwe2k14_rdr_rim_chain_ours", "wwe2k14_rdr_caw_ours", "wwe2k14_rdr_plane_shadow_ours"}) {
        if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) { rex::cvar::SetFlagByName(name, "true"); ++applied; }
      }
      REXLOG_INFO("[wwe2k14] S101 promotions default on: {} switches applied (the rest set explicitly); --wwe2k14_s101_promotions=false for the old defaults", applied);
    }
    // S101 bundle 2 (DEFAULT ON since 2026-11-13 15:2x, Jarrod: "I want everything on"): the switches proven live that take the game's own work away.
    // Thumbnail deferral (run 7164), caster D3 skip arm (7168), the boot answered by us + no emulated 360 GPU (7163), our own vblank (7184 / 7188).
    // Phone too: lane 256 audited / fixed the Android paths; the RC APK playtest is the first phone run. Each switch refuses itself where its
    // preconditions do not hold (owner mode, det modes, the SDK patch), with a log line.
    if (REXCVAR_GET(wwe2k14_s101_promotions2) && REXCVAR_GET(wwe2k14_s101_promotions)) {
      int applied = 0;
      for (const char* name : {"wwe2k14_rdr_readback_async", "wwe2k14_rdr_readback_defer",
                               "wwe2k14_owner_boot_submit_ours", "wwe2k14_owner_guest_gpu_only", "wwe2k14_owner_vblank_ours"}) {
        if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) { rex::cvar::SetFlagByName(name, "true"); ++applied; }
      }
      // The five D3 skips (caster map / rim --wwe2k14_rdr_caster_d3, ring --wwe2k14_rdr_ring_d3 + _live, caster plane
      // --wwe2k14_rdr_caster_d3_plane, crowd member --wwe2k14_rdr_crowd_member_thin=2, arena --wwe2k14_rdr_arena_d3) are all proven correct
      // live (7168, 7202-7206, 7216) but are NOT in the default for this release (Jarrod 2026-11-13 19:5x, DECISIONS): on the Surface
      // (4-core laptop) they make the game reach 60 while our render thread re-binds nearly a whole frame for every skipped one, so the
      // picture drops to ~28 shown vs ~47-53 with them off (runs 181-193, docs\BENCHMARKS.md). They come back in arc part 2.
      REXLOG_INFO("[wwe2k14] S101 promotions 2 on: {} switches applied (thumbnail deferral, boot ours + no emulated GPU + our vblank; the D3 skips are off for this release); --wwe2k14_s101_promotions2=false for the old path", applied);
    }
    // S102 bundle 3 (src\bundle3.h, docs\renderer\BUNDLE3.md): the measured-and-kept levers on by default, PC and phone. Needs the S101 promotions (owner mode, the ours switches) like bundle 2.
    // Applied here, before the launcher's settings and before anything reads a renderer switch; GetFlagSource keeps the command line, a +dev APK's dev_flags.txt (applied first in this function) and the bench's flags.
    if (REXCVAR_GET(wwe2k14_s102_bundle3) && REXCVAR_GET(wwe2k14_s101_promotions)) {
      int levers = 0, fixes = 0;
      wwe2k14::bundle3::Apply(levers, fixes);
      if (!wwe2k14::bundle3::g_missing.empty()) REXLOG_ERROR("[wwe2k14] S103 SLV2: bundle 3 lever(s) the registry does not know, so NOT set: {} (a cvar the build must define is missing: tools\\bundle3\\lint.py)", wwe2k14::bundle3::g_missing);
      if (wwe2k14::bundle3::g_stream_only_absent) REXLOG_INFO("[wwe2k14] bundle 3: {} stream-only levers absent from this build (the command stream is left out; expected)", wwe2k14::bundle3::g_stream_only_absent);
#if defined(__ANDROID__)
      constexpr const char* kPlatform = "phone list: the PC list, every lever compiled for arm64";
#else
      constexpr const char* kPlatform = "PC list";
#endif
      REXLOG_INFO("[wwe2k14] S102 bundle 3 on ({}): {} levers + {} correctness fixes applied (the rest set explicitly); --wwe2k14_s102_bundle3=false for v0.3.2's defaults", kPlatform, levers, fixes);
    }
    // S103 P9 (COMPILE_OUT_LIST.md section 4, R1): a build without the command stream has one renderer: mode 2 (ours), owner mode on. Pinned here after every settings source
    // (launcher file, command line) had its say: there is no mode 0 / 1 to fall back to, and a frame we cannot draw repeats our last picture (counted), never the game's walk.
    REXCVAR_SET(wwe2k14_rdr_scene, 2);
    REXCVAR_SET(wwe2k14_rdr_owner, true);
    REXCVAR_SET(wwe2k14_scene_records, true);   // the scene's live record is read only with this on (F2); pinned again after the launcher's settings below
    REXLOG_INFO("[wwe2k14] built with WWE2K14_KEEP_STREAM=OFF: the scene host is the renderer (present host: 3D + 2D rows; pictures from the picture source, movie planes from the plane flush, scissor pending). A runnable build (KEEP_STREAM_RUN): the host starts in OnPreLaunchModule, and a start that fails shows the player's message and exits on the PC, and on a phone writes the exit request that asks the launcher to come back (host_start.cpp).");
    // Session 100 stage B (docs\renderer\LIVE_ADAPTER.md): the new renderer owns the window; the SDK keeps its command processor.
    if (REXCVAR_GET(wwe2k14_rdr_owner)) {
      config.present_detached = true;
      // Lane 241 (LEAVE_THE_COMMAND_STREAM 3b wiring, default off): the SDK builds no provider / command processor / presenter (SDK patch 113). It needs the
      // game's fences, interrupts and flips answered by us (owner timing), the ring submits skipped (owner_no_ring) and the boot submit answered by us
      // (3a); the no-ring queue (gpu_d3d_noring) has no consumer without the processor, so the exe's queue entry is refused while this is on (d3d_noring.h).
      if (REXCVAR_GET(wwe2k14_owner_guest_gpu_only)) {
        if (REXCVAR_GET(wwe2k14_owner_timing) && REXCVAR_GET(wwe2k14_owner_no_ring) && REXCVAR_GET(wwe2k14_owner_boot_submit_ours)) {
          config.guest_gpu_only = true;
          wwe2k14::g_guest_gpu_only.store(true, std::memory_order_relaxed);
          REXLOG_INFO("[owner][gpu-only] guest_gpu_only on: no SDK graphics provider, no command processor, no presenter (MMIO + VSync only)");
        } else {
          REXLOG_WARN("[owner][gpu-only] --wwe2k14_owner_guest_gpu_only REFUSED: it needs --wwe2k14_owner_timing, --wwe2k14_owner_no_ring and --wwe2k14_owner_boot_submit_ours all on (timing {}, no_ring {}, boot_submit_ours {}); the SDK keeps its command processor",
                      REXCVAR_GET(wwe2k14_owner_timing), REXCVAR_GET(wwe2k14_owner_no_ring), REXCVAR_GET(wwe2k14_owner_boot_submit_ours));
        }
      }
      // Lane 260 (LEAVE_THE_COMMAND_STREAM 3e, default off): the guest vblank from OUR clock (the "Owner timing" thread), the SDK starting no VSync thread (SDK patch 114,
      // RuntimeConfig::guest_vblank_ours). Needs guest_gpu_only (the processor-less SDK), no determinism harness (its vblank gating lives in the SDK's VSync loop) and an SDK
      // build that has patch 114 (the exe compiles against the installed headers); otherwise refused with a line and the SDK's VSync thread stays.
      if (REXCVAR_GET(wwe2k14_owner_vblank_ours)) {
        using CfgT = std::remove_reference_t<decltype(config)>;
        const char* refuse = !wwe2k14::GuestGpuOnly()       ? "--wwe2k14_owner_guest_gpu_only is not on (or was refused)"
                             : rex::det::Enabled()          ? "det_frames is on (the determinism harness gates vblanks inside the SDK's VSync loop; not ported)"
                             // S101 16:2x (run 7197 hung after frame 1 on a replay route once bundle 2 went default ON): replay / reshoot turn det_frames on LATER in
                             // this function (replay.h preset, reshoot::PreSetup), so ask for them directly here.
                             : (REXCVAR_GET(wwe2k14_replay_mode) || !REXCVAR_GET(wwe2k14_replay_play).empty() || !REXCVAR_GET(wwe2k14_replay_record).empty() ||
                                !REXCVAR_GET(wwe2k14_reshoot).empty() || rex::cvar::GetFlagByName("det_frames") == "true")
                                 ? "a replay / reshoot / det_frames run is asked for (the determinism harness gates vblanks inside the SDK's VSync loop; not ported)"
                             : !wwe2k14::owner_timing::kSdkHasVblankOurs<CfgT> ? "this SDK build lacks patch 114 (RuntimeConfig::guest_vblank_ours): apply patches\\rexglue-sdk\\full\\114 and rebuild with tools\\build_sdk.ps1"
                                                            : nullptr;
        if (refuse) {
          REXLOG_WARN("[owner][vblank] --wwe2k14_owner_vblank_ours REFUSED: {}; the SDK's VSync thread keeps ticking the vblank", refuse);
        } else {
          wwe2k14::owner_timing::SetVblankOurs(config);
          wwe2k14::owner_timing::g_vblank_ours.store(true, std::memory_order_relaxed);
          REXLOG_INFO("[owner][vblank] vblank_ours on: no SDK VSync thread; the 'Owner timing' thread dispatches the guest vblank (60 Hz vsync on, 1 kHz / --gpu_vblank_unthrottled_hz vsync off)");
        }
      }
    } else if (REXCVAR_GET(wwe2k14_owner_vblank_ours)) {
      REXLOG_WARN("[owner][vblank] --wwe2k14_owner_vblank_ours ignored: owner mode (--wwe2k14_rdr_owner) is off; the SDK's VSync thread keeps ticking the vblank");
    }
    // The old renderer's crowd shortcuts take fans out of the game's draw calls (each group's first member recorded, the rest and the far
    // stands' cards queued to the SDK's command processor, src\scene_crowd.h): the adapter reader never sees them, and the new renderer's
    // upper stands came out empty (S100 run 6855 against v0.3.1). Off whenever the reader runs, before the launcher's settings (those only
    // fill switches still at default).
    // OFF: with no stream there is no reader to hide from, so the shortcuts are always off (true), same as the owner path of a build with the stream (wwe2k14_rdr_capture is true there); the debug keep-switch does not exist (false).
    if (!REXCVAR_GET(wwe2k14_rdr_debug_keep_crowd_shortcut)) {
      rex::cvar::SetFlagByName("wwe2k14_scene_crowd", "0");
      rex::cvar::SetFlagByName("wwe2k14_scene_crowd_cards", "false");
    }
    wwe2k14::vulkan_layers::Apply();  // Session 36: before anything starts Vulkan (GitHub issue 1)
#if defined(__ANDROID__)
    wwe2k14::android_driver::Install();  // Session 72: a custom Vulkan driver chosen in the launcher
    wwe2k14::blackbox::Step("set-up: Vulkan driver chosen (src/android_driver.h)");
#endif
    // Session 16 item 1: replay mode preset and a playback file's seed / settings, before anything reads them.
    wwe2k14::gfx_menu::LogQualityNote();  // Session 93: the quality tier a launcher resolved (its flags carry the reason)
    wwe2k14::gfx_menu::ApplyLauncherSettings();  // Session 28: graphics settings from the launcher's file (release builds)
    if (REXCVAR_GET(wwe2k14_use_launcher_settings))  // Session 32: the DLC switches too
      wwe2k14::dlc::ApplyLauncherSettings(wwe2k14::gfx_menu::SettingsFile());
    wwe2k14::reshoot::PreSetup();  // sets --wwe2k14_replay_play etc. first (no-op unless --wwe2k14_reshoot)
    wwe2k14::director::PreSetup();  // Session 17: scenario / seed / replay mode from a director script (if any)
    wwe2k14::replay::g_replay.PreSetup();
    wwe2k14::ramp_menu::ApplyAtStart();  // S111 RAMPMENU: the row's text; the ramp switch's start value (after the replay's settings: ramp_menu_core.h StartDecision)
    // S103 P9 (F4): pinned AGAIN after the launcher's settings file, the reshoot / director scripts and a replay's recorded settings had their say (the pin at the top ran before them).
    REXCVAR_SET(wwe2k14_rdr_scene, 2);
    REXCVAR_SET(wwe2k14_rdr_owner, true);
    REXCVAR_SET(wwe2k14_scene_records, true);
    if (config.gpu_plugin.empty()) config.gpu_plugin = "xenos";

    // Load the GPU plugin here (the SDK would do the same right after this hook)
    // so its cvars are registered before graphics initialises.
    wwe2k14::blackbox::Step("set-up: loading the GPU plugin");
    if (!config.graphics) {
      const std::string backend = REXCVAR_GET(wwe2k14_gpu_backend);
      config.graphics = rex::system::LoadGpuPlugin(config.gpu_plugin, backend);
      if (!config.graphics && backend != "any") {
        REXLOG_WARN("[wwe2k14] GPU backend '{}' unavailable in plugin '{}'; falling back to 'any'", backend,
                    config.gpu_plugin);
        config.graphics = rex::system::LoadGpuPlugin(config.gpu_plugin, "any");
      }
    }
    wwe2k14::xdet_check::AfterGpuPlugin();  // Session 77 (P7): the profile's GPU-library settings
    // Session 54: the settings file once more now that the GPU plugin's settings exist (gpu_native, the native
    // renderer's flags, gpu_native_truth_draw_height: set before this they were lost - run 3652 ran without NATIVE;
    // likely also run 2139's resolution_scale). Only what is still at default (the first call's settings stay).
    wwe2k14::gfx_menu::ApplyLauncherSettings();

    // S115 DEADPATH: the SDK command-processor settings this function used to set (invalid fetch constants, the fsi render
    // target path, the async submit thread, the Session 6 / 7 / 21-23 lists, the phone's readback batch) are gone: the
    // stream-free game builds no command processor (guest_gpu_only) or one that draws nothing (gpu_no_draw in
    // OnPostSetup), so nothing read them. The phone's Vulkan requirements below stay. docs\research\s115\DEADPATH.md.
    // Session 37: --wwe2k14_light_renderer (default off) sets the host render target path and its fixes first.
    wwe2k14::light::Configure();
#if defined(__ANDROID__)
    // Session 63 (Jarrod, ~18:45: "all the current default settings should be built right into the android build"):
    // there is no launcher and no settings file on the phone, and a +dev build never applies the launcher's defaults
    // (gfx_menu::ApplyLauncherSettings), so the PC's defaults are set here: the NATIVE renderer's list (with its
    // no-interlock part, gpu_native_truth_host_rt: Adreno has no interlock) and the host render-target path's two depth
    // fixes. The 1440p60 preset below adds no MSAA / 60 fps entrances / UPSKIP / TEXDIRECT; its resolution stays 720p
    // here until Jarrod picks the phone's picture (ANDROID_PLAN F5). Each only if left at default.
    if (rex::cvar::GetFlagSource("resolution_scale") == rex::cvar::Source::kDefault)
      rex::cvar::SetFlagByName("resolution_scale", "1");
    // (Session 80 kept gpu_native_truth_carry_copies / serve_copies off here: they lit the match crowd wrong on the
    // Adreno 830, cause not found. Session 84, Jarrod: "ideally we don't need the workaround anymore" - removed: the
    // match is owned now (its lighting map copy is the owned frame's own), and the entrance check of the build without
    // it decides; the copies' settings are the PC's again.)
    for (const auto& [name, value] : wwe2k14::gfxs::NativeRendererFlags()) {
      // (Session 80: gpu_native_truth_color_none on again - its bug fixed (one-draw passes were given LOAD_OP_NONE /
      // STORE_OP_NONE), phone run 164 clean with it on; Jarrod: "rebuild the APK safely with it on".)
      if (name == "readback_resolve_batch") continue;
      // (Session 82: the owned frame was PC-only until a phone run of it. Session 84, Jarrod: "Yes, on for phones" - on
      // the host render target path after SDK 3a3e130 / f527e63; phone runs 187 / 188 on the Adreno 830: no visual
      // errors, GPU 11.7 vs 12.9 ms a match frame.)
      // (Session 72, Jarrod: "build into the android version": gpu_native_shader_swap included - our copy of the post
      // pass; first run on a phone GPU is his, android-v0.1.2.)
      if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) rex::cvar::SetFlagByName(name, value);
    }
    wwe2k14::light::ApplyFixes();
    // Session 73: Mali GPUs on their own drivers have no vertex shader stores and no line / point fill modes
    // (vulkan.gpuinfo.org, every Mali report), and the SDK refused them outright, so Mali phones could not start the
    // game; Session 95 (Lane D): geometryShader is not part of the phone baseline either (many Mali / PowerVR phones).
    // S115 DEADPATH review: kept, unlike the command-processor lists above. The SDK's device check (VulkanDevice
    // CreateIfSupported) reads them whenever the SDK builds its graphics provider: every start with guest_gpu_only off
    // (a +dev APK's dev_flags.txt or adb args turning a wwe2k14_owner_* switch off). At the SDK's defaults such a start
    // on a Mali / PowerVR phone refuses the device and the game does not start.
    for (auto [name, value] : {std::pair{"vulkan_require_vertex_pipeline_stores_and_atomics", "false"},
                               std::pair{"vulkan_require_fill_mode_non_solid", "false"},
                               std::pair{"vulkan_require_geometry_shader", "false"}}) {
      if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) rex::cvar::SetFlagByName(name, value);
    }
    REXLOG_INFO("[wwe2k14][android] PC defaults built in: gpu_native={}, truth={}, truth_host_rt={}, resolution_scale={}",
                rex::cvar::GetFlagByName("gpu_native"), rex::cvar::GetFlagByName("gpu_native_truth"),
                rex::cvar::GetFlagByName("gpu_native_truth_host_rt"), rex::cvar::GetFlagByName("resolution_scale"));
#endif
    // Session 6 O1: the SDK's VSync thread waits for each guest vblank on the precise timer (its VSync loop in
    // graphics_system.cpp; it runs whenever --wwe2k14_owner_vblank_ours is refused: a replay / reshoot / det run). The
    // rest of the Session 6 list tuned the command processor (S115 DEADPATH). Only if left at default.
    if (rex::cvar::GetFlagSource("gpu_vblank_precise_timer") == rex::cvar::Source::kDefault)
      rex::cvar::SetFlagByName("gpu_vblank_precise_timer", "true");

    // Session 24: --wwe2k14_dlss picks the render scale from its mode (first, so the presets below leave it alone).
    wwe2k14::dlaa::ConfigureScale();

    // Session 41 (low-spec step 2): --wwe2k14_preset_low, the launcher's LOW choice for integrated graphics (set first,
    // so the 1440p preset below keeps only its no-MSAA / upload / texture-load parts). The frame rate is the launcher's
    // FRAME RATE 30 (gfx_settings.h, frame_rate 3): entrance_60fps off makes entrances the game's own 30 fps (word 30;
    // step 30 maps a stock 30 entrance back to 30, step_rate.h), matches step 30. gpu_native 2 needs the interlock
    // path: the SDK turns it off itself on the light renderer and on cards without interlock (Session 39, 298dd3f).
    // Each setting only if left at default.
    // Session 51 (Jarrod, 2026-10-22: "NATIVE for everyone"): the renderer part is the NATIVE renderer's own list
    // (gfx_settings.h NativeRendererFlags, the same the launcher's NATIVE sets); LOW adds only its quality part.
    if (REXCVAR_GET(wwe2k14_preset_low)) {
      std::vector<std::pair<std::string, std::string>> low = {
          {"resolution_scale", "1"},           // 1280x720
          {"wwe2k14_entrance_60fps", "false"},  // stock 30 fps entrances
          {"wwe2k14_step_hz", "30"},            // matches at the game's 30 fps mode
          {"wwe2k14_step_hz_entrance", "60"},   // (= unchanged for a 30 entrance)
          // Laptops: the precise vblank timer's final spin 1000 -> 250 us (run 2723: late mean 0 -> 45 us, max 675 us;
          // frame pacing unchanged: p99 17.7 vs 18.0 ms).
          {"gpu_vblank_precise_timer_spin_us", "250"},
          // Session 44 (Jarrod, 2026-10-21: "direct loads only" for the playtest build): direct 1x texture loads for
          // resolve outputs - exact (~57,000 loads verified, Session 43), GPU -5..-10% on LOW and -7..-15% on the light
          // renderer (runs 2819 / 2821).
          {"vulkan_texture_load_direct_unscaled", "true"}};
      for (const auto& flag : wwe2k14::gfxs::NativeRendererFlags()) low.push_back(flag);
      for (const auto& [name, value] : low) {
        if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) rex::cvar::SetFlagByName(name, value);
      }
      REXLOG_INFO("[wwe2k14][preset_low] LOW preset: resolution_scale={}, entrance_60fps={}, step_hz={} (entrances {}), "
                  "gpu_native={}, vblank spin {} us, fast clears {}, direct 1x texture loads {}, truth frames {}, GPR "
                  "skip {}, half2 {}, lean draws {}, geometry trust {}",
                  rex::cvar::GetFlagByName("resolution_scale"), rex::cvar::GetFlagByName("wwe2k14_entrance_60fps"),
                  rex::cvar::GetFlagByName("wwe2k14_step_hz"), rex::cvar::GetFlagByName("wwe2k14_step_hz_entrance"),
                  rex::cvar::GetFlagByName("gpu_native"), rex::cvar::GetFlagByName("gpu_vblank_precise_timer_spin_us"),
                  rex::cvar::GetFlagByName("gpu_fast_clear"),
                  rex::cvar::GetFlagByName("vulkan_texture_load_direct_unscaled"),
                  rex::cvar::GetFlagByName("gpu_native_truth"),
                  rex::cvar::GetFlagByName("gpu_native_half2_skip_gpr_draws"),
                  rex::cvar::GetFlagByName("gpu_native_half2"), rex::cvar::GetFlagByName("gpu_native_lean_draws"),
                  rex::cvar::GetFlagByName("gpu_native_trust_geometry_pages"));
    }
    // Session 79 (HD 520 arc): --wwe2k14_native_frame, the arc's switch (src\native_frame.h).
    wwe2k14::native_frame::Apply();
    // Session 87: --wwe2k14_d3d_owned, the whole D3D-layer stack in one experimental switch (src\d3d_owned.h).
    // Session 94 (idea 12): --wwe2k14_low_ram, smaller sizes on a phone under 6 GB; before d3d_owned::Apply so its 1024 MB budget yields.
    wwe2k14::low_ram::Apply();
    wwe2k14::d3d_owned::Apply();
    // Session 95: the lean set, after d3d_owned::Apply: TRUE NATIVE on a PC or a phone turns it on there (a flag set by hand keeps its value).
    if (REXCVAR_GET(wwe2k14_s95_lean)) {
      for (auto [name, value] : {std::pair{"kernel_cs_spin_pause", "8"},
                                 std::pair{"kernel_timestamp_tick_ms", "4"},
                                 std::pair{"present_ui_idle_wait_ms", "8"},
                                 std::pair{"wwe2k14_low_power_spin_us", "0"},
                                 std::pair{"wwe2k14_low_power_sleep_us", "500"},
                                 std::pair{"wwe2k14_load_turbo_vblank_hz", "4000"}}) {
        if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) rex::cvar::SetFlagByName(name, value);
      }
      REXLOG_INFO("[s95][lean] wwe2k14_s95_lean on: cs pause 8, timer 4 ms, UI wait 8 ms, "
                  "low power spin 0 / sleep 500 us, load turbo 4 kHz");
    }
    // Session 93 (idea 14): --wwe2k14_android_pace_gate and the start lines of the pacing switches (src\android_pace.h).
    wwe2k14::android_pace::Apply();

    // Session 43 (stretch S4): --wwe2k14_preset_deck (docs\native\STEAM_DECK.md): as LOW, but 60 fps (the Deck's GPU is
    // ~4x a UHD 620; its screen is 1280x800 at 60 Hz). Set before the 1440p preset, so it keeps only its no-MSAA /
    // upload / texture-load parts. Each setting only if left at default.
    if (REXCVAR_GET(wwe2k14_preset_deck)) {
      for (auto [name, value] : {std::pair{"resolution_scale", "1"},           // 1280x720, letterboxed in 1280x800
                                 std::pair{"wwe2k14_entrance_60fps", "true"},   // 60 fps entrances
                                 std::pair{"gpu_native", "2"},                  // the native renderer (RADV: interlock)
                                 std::pair{"gpu_fast_clear", "true"},
                                 std::pair{"gpu_vblank_precise_timer_spin_us", "250"}}) {
        if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) rex::cvar::SetFlagByName(name, value);
      }
      REXLOG_INFO("[wwe2k14][preset_deck] Steam Deck preset (groundwork): resolution_scale={}, entrance_60fps={}, "
                  "gpu_native={}, fast clears {}, vblank spin {} us",
                  rex::cvar::GetFlagByName("resolution_scale"), rex::cvar::GetFlagByName("wwe2k14_entrance_60fps"),
                  rex::cvar::GetFlagByName("gpu_native"), rex::cvar::GetFlagByName("gpu_fast_clear"),
                  rex::cvar::GetFlagByName("gpu_vblank_precise_timer_spin_us"));
    }

    // Session 7c: --wwe2k14_preset_4k60 = the 1440p60 preset at resolution_scale 3 (set first, so the preset below
    // leaves it alone). Session 7c runs 168+: entrances at 60 fps on both routes at 4K.
    if (REXCVAR_GET(wwe2k14_preset_4k60) &&
        rex::cvar::GetFlagSource("resolution_scale") == rex::cvar::Source::kDefault) {
      rex::cvar::SetFlagByName("resolution_scale", "3");
    }

    // Session 7b (2026-10-08, unattended; docs/session7b_1440p60_notes.md): 1440p with 60 fps entrances. Rendering
    // at 2x without the game's 4x MSAA costs the GPU less than the MSAA did (run 136); at 60 fps the limit was ~1,000
    // pipeline-draining re-uploads of unchanged data per frame, which gpu_upload_skip_unchanged removes (hash per
    // page; verify run 152: 0 mismatches; also an S7 default since run 159, kept here so the preset works with
    // --wwe2k14_s7_defaults=false). Runs 153-156: entrances at 60 fps and real-time speed on both routes. On by
    // default since Session 8 (Jarrod checked edges, crowd, motion, menus; trons, outfits, music, sound sync and smoke
    // earlier); --wwe2k14_preset_1440p60=false restores the original look.
    // Each setting only if left at default, so any of them can still be overridden.
    if (REXCVAR_GET(wwe2k14_preset_1440p60) || REXCVAR_GET(wwe2k14_preset_4k60)) {
      for (auto [name, value] : {std::pair{"wwe2k14_force_no_msaa", "true"},       // 1 tile instead of 4 strips
                                 std::pair{"resolution_scale", "2"},                // 2560x1440 internal
                                 std::pair{"wwe2k14_entrance_60fps", "true"},       // keep entrances at 60 fps
                                 std::pair{"gpu_upload_skip_unchanged", "true"},    // UPSKIP
                                 std::pair{"vulkan_texture_load_direct", "true"}}) {  // TEXDIRECT
        if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) rex::cvar::SetFlagByName(name, value);
      }
    }

    // Session 22 item 1 (unattended; SESSION22_PLAN.md): a 165 Hz setup in one flag, default off (new defaults wait for
    // Jarrod's flicker check). Session 21's winners (docs/research/perf_s21.md, both A/B methods): no-op point draws
    // skipped (-0.3..-0.4 ms GPU per frame), uploads hoisted to the start of the submission (-0.55..-0.78 ms), one
    // present per game frame. The match steps at 165, entrances at 144 (Bryan's entrance is ~0.8-1.0 ms over the 165
    // budget), the guest vblank follows the step; mailbox instead of immediate (every frame shown at 165, no tearing).
    // Later Session 22 winners join here. Each setting only if left at default.
    if (REXCVAR_GET(wwe2k14_preset_165)) {
      for (auto [name, value] : {std::pair{"gpu_skip_noop_draws", "true"},
                                 std::pair{"vulkan_upload_hoist", "2"},
                                 std::pair{"present_guest_frames_once", "true"},
                                 // Session 22 item 3: textures loaded right after the resolve that made them.
                                 std::pair{"vulkan_texture_load_eager", "true"},
                                 // Session 22 item 6: the depth texture loaded in one dispatch (bit-exact).
                                 std::pair{"vulkan_texture_load_direct_depth", "true"},
                                 std::pair{"wwe2k14_step_hz", "165"},
                                 std::pair{"wwe2k14_step_hz_entrance", "144"},
                                 std::pair{"wwe2k14_step_vblank", "true"},
                                 std::pair{"vulkan_allow_present_mode_immediate", "false"}}) {
        if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) rex::cvar::SetFlagByName(name, value);
      }
    }
    // Session 83 (GitHub #79, an Intel Iris Xe laptop at 60 Hz: tearing in matches): the SDK presents IMMEDIATE when
    // the driver offers it (for variable refresh), so every screen without G-SYNC / FreeSync tore. With vsync on (every
    // player's default) mailbox instead: every frame shown, no tearing, no wait (Session 22 at 165 Hz, Jarrod: "no
    // tearing, exceptionally smooth"). vsync off (fast-forwarded test runs) keeps immediate. Only if left at default.
    // v0.2.17 release check (2026-11-03, Jarrod: "Ship without it"): MAILBOX made entrances choppier on the PC (frames
    // over 20 ms 128 / 285 vs 32 / 33 with IMMEDIATE, release.ps1 entrance check, build logs 026 / 027): off by default
    // (--wwe2k14_present_mailbox) until that is fixed.
    if (REXCVAR_GET(wwe2k14_present_mailbox)) {
      const std::string vsync = rex::cvar::GetFlagByName("vsync");
      if (vsync != "false" && vsync != "0" &&
          rex::cvar::GetFlagSource("vulkan_allow_present_mode_immediate") == rex::cvar::Source::kDefault) {
        rex::cvar::SetFlagByName("vulkan_allow_present_mode_immediate", "false");
      }
    }
    // Session 95 (F6): gpu_d3d_decouple is init-only and read when the device is made (vulkan_device.cpp), so it is set here, before it. Only if left at default.
    if (REXCVAR_GET(wwe2k14_decouple_120)) {
      for (auto [name, value] : {std::pair{"gpu_d3d_decouple", "9"}, std::pair{"gpu_d3d_decouple_word", "0"}}) {
        if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) rex::cvar::SetFlagByName(name, value);
      }
      // The game steps at its own 60 in this mode: a launcher FRAME RATE 2 (120 steps a second) arriving with it would run both (120 steps AND 2 views), so its step flags are cleared.
      for (auto [name, value] : {std::pair{"wwe2k14_step_hz", "0"}, std::pair{"wwe2k14_step_hz_entrance", "0"}, std::pair{"wwe2k14_step_vblank", "false"}}) {
        if (rex::cvar::GetFlagSource(name) != rex::cvar::Source::kDefault) {
          REXLOG_INFO("[wwe2k14][decouple] wwe2k14_decouple_120 clears {} (was {})", name, rex::cvar::GetFlagByName(name));
          rex::cvar::SetFlagByName(name, value);
        }
      }
      REXLOG_INFO("[wwe2k14][decouple] wwe2k14_decouple_120: gpu_d3d_decouple = {}, word = {} (60 game steps a second, 120 pictures)",
                  rex::cvar::GetFlagByName("gpu_d3d_decouple"), rex::cvar::GetFlagByName("gpu_d3d_decouple_word"));
    }
    // Session 31: vulkan_device = the dedicated GPU (or --wwe2k14_gpu), if not set (after the plugin registered it).
    if (REXCVAR_GET(wwe2k14_gpu_backend) != "d3d12") wwe2k14::gpu_pick::Choose();
#if !defined(__ANDROID__)
    wwe2k14::d3d_owned::ApplyIntegrated(wwe2k14::gpu_pick::g_known && wwe2k14::gpu_pick::g_chosen.integrated(), wwe2k14::gpu_pick::g_chosen.name, wwe2k14::gpu_pick::g_chosen.local_mb, wwe2k14::CpuIsHybrid());  // Session 95
#endif
    wwe2k14::intel_exact_mul::Configure();  // Session 76: an Intel tester's black eyes in entrances (unconfirmed cause)
    wwe2k14::light::ConfigureFallback();  // Session 37: the card's render path in the log (+ --wwe2k14_fbo_fallback_fix)
    wwe2k14::low_power::Configure();      // Session 37: --wwe2k14_low_power (default off)
    wwe2k14::display_mode::Configure();  // Session 95: nothing unless --wwe2k14_display_720p (before the window exists)
    wwe2k14::SlowFrameOnPreSetup();  // Session 8 task 12: nothing unless --wwe2k14_slowframe_ms > 0
    wwe2k14::dlaa::Configure();      // Session 18: DLAA phase 1 (all off unless a --wwe2k14_dlaa_* flag is set)
    wwe2k14::gfx_menu::ConfigureTextureFilter();  // Session 33: --wwe2k14_texture_filter (0 = the game's own, S80)
    wwe2k14::ultrawide::Configure();  // Session 33: --wwe2k14_aspect (16:9 = unchanged)
    // Session 33: photo mode is built on the CineCam free camera.
    if (REXCVAR_GET(wwe2k14_photo_mode) && rex::cvar::GetFlagSource("wwe2k14_cinecam") == rex::cvar::Source::kDefault)
      rex::cvar::SetFlagByName("wwe2k14_cinecam", "true");
    wwe2k14::gfx_menu::CaptureRunning();  // Session 28: what this run does, for the in-game GRAPHICS menu
  }
