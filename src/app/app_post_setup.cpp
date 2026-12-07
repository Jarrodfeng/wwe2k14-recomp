// S115 SPLIT S3 (tools/compile/app_units.py): Wwe2k14App, logging up, the installs after set-up, the last steps before the game's first thread. The class is declared in src/wwe2k14_app.h; this unit is a member of the
// main group (CMakeLists.txt WWE2K14_MAIN_SOURCES: src/pch_main.h is its precompiled header). Moved verbatim out of the class.
#include "../wwe2k14_app.h"

// S115 S3 commit 2: what these bodies name, each header the one that declares it (SPLIT3PROBE section 4; the compiler judges the list).
// S115 LONGPOLE: the owner window's wiring and the run's scripts / recorders are in src/app/app_run_wiring.cpp, the mouse / touch
// wiring in src/app/app_mouse.cpp (their headers reach ~350 of ours: this unit no longer includes them).
#include "app_cvars.h"
#include "../arena_logo_ext.h"
#include "../background_speed.h"
#include "../bink_serve.h"
#include "../blackbox.h"
#include "../crash_handler.h"
#include "../create_readback.h"
#include "../decode_probe.h"
#include "../dev_build.h"
#include "../diag.h"
#include "../dlc.h"
#include "../equiv/equiv_host.h"
#include "../flight_recorder.h"
#include "../run_log.h"  // S115 GUESTFRAME review: CurrentLogNumber (was frame_stats.h; wwe2k14_rdr_owner is declared by removed_switches.h)
#include "../gpu_timeline.h"
#include "../guest_gpu_only.h"
#include "../image_dump.h"
#include "../input_script.h"  // wwe2k14_input_script / wwe2k14_live (the session log's harness test)
#include "../jukebox_custom.h"
#include "../keybinds_save.h"
#include "../keyboard_player.h"
#include "../letter_jump.h"
#include "../load_pipeline_wait.h"
#include "../load_probe.h"
#include "../logo_slots_file.h"
#include "../logo_store_ext.h"
#include "../missing_function_scan.h"
#include "../mods.h"
#include "../music_player_app.h"
#include "../owner_timing.h"
#include "../power_throttle.h"
#include "../renderer_adapter/start_failure_show.h"
#include "../renderer_game/owner_globals.h"
#include "../renderer_game/removed_switches.h"  // wwe2k14_rdr_pipeline_store_dir (the stream's switches as constants)
#include "../renderer_host/host_start.h"
#include "../roster_abc.h"
#include "../save_slot_start.h"
#include "../seat_bind.h"
#include "../seat_gaps.h"
#include "../session_log.h"
#include "../shader_list.h"
#include "../shared_root.h"
#include "../slot_handover.h"
#include "../superstars.h"
#include "../thread_placement.h"
#include "../title_logo_ext.h"
#include "../xdet_check.h"
#include "../d3d_textures.h"  // defines wwe2k14::d3d_tex::OnDraw (declared only in d3d_layer.h)

void Wwe2k14App::OnPostInitLogging() {
    // S111 EQUIV-A: --wwe2k14_equiv runs the headless tester here (before any window, runtime or game thread) and exits.
    if (wwe2k14::equiv::MaybeRun(PPCImageConfig, game_data_root(), user_data_root())) return;
    // S112 BINKSERVE1: --wwe2k14_bink_selftest decodes one tron and one stage movie through the game's own Bink, headless, and exits.
    if (wwe2k14::bink::MaybeRun(PPCImageConfig, game_data_root(), user_data_root())) return;
    // Session 73: the black box first, and its crash recorder before the SDK's fault handler (runtime set-up).
    wwe2k14::blackbox::Open();
    wwe2k14::blackbox::InstallCrashRecorder();
    wwe2k14::blackbox::Step("logging up");
#if defined(__ANDROID__)
    // Session 63: --wwe2k14_android_pin_cpu=N runs the game on CPU core N only (this thread now; every thread made
    // after it inherits). A diagnosis switch: on one core the CPU's memory ordering cannot show (phone run 013's freeze).
    if (const int cpu = REXCVAR_GET(wwe2k14_android_pin_cpu); cpu >= 0) {
      cpu_set_t set;
      CPU_ZERO(&set);
      CPU_SET(cpu, &set);
      const int r = sched_setaffinity(0, sizeof(set), &set);
      REXLOG_INFO("[wwe2k14][android] pinned to CPU {}: {}", cpu, r == 0 ? "ok" : std::strerror(errno));
    }
#endif
    wwe2k14::InstallCrashHandlers();
    wwe2k14::ApplyBackgroundFullSpeed();  // Session 32: test lanes behind other windows at full speed
    // Session 8 task 0: pin this run's log number now, inside run_and_triage's launch window (frame_stats.h).
#ifdef _WIN32
    const unsigned long pid = GetCurrentProcessId();
    // Session 37: the process's main (UI) thread had no name: thread_busy.ps1 showed it as "tid N" at ~99% of a core
    // in a match (run 2622; start address wWinMainCRTStartup, tools\perf\thread_starts.ps1). Named for the profilers.
    SetThreadDescription(GetCurrentThread(), L"wwe2k14 UI");
    REXLOG_INFO("[wwe2k14] UI thread {} named \"wwe2k14 UI\"", GetCurrentThreadId());
#else
    const unsigned long pid = 0;
#endif
    REXLOG_INFO("[wwe2k14] run log number: {:03d} (pid {})", std::max(wwe2k14::CurrentLogNumber(), 0), pid);
    REXLOG_INFO("[wwe2k14] version {}", ::wwe2k14::VersionString());  // Session 25: VERSION (CMakeLists.txt); S115: from src/dev_build.cpp (release.ps1's smoke reads this line)
#ifdef _WIN32
    {   // S103 QX4 review 5: the exe's own file time in every run log (says which build a run used; the exe on disk may be a later build)
      wchar_t exe_path[MAX_PATH] = {};
      WIN32_FILE_ATTRIBUTE_DATA exe_attr = {};
      if (GetModuleFileNameW(nullptr, exe_path, MAX_PATH) != 0 && GetFileAttributesExW(exe_path, GetFileExInfoStandard, &exe_attr)) {
        SYSTEMTIME exe_utc = {}, exe_local = {};
        if (FileTimeToSystemTime(&exe_attr.ftLastWriteTime, &exe_utc) && SystemTimeToTzSpecificLocalTime(nullptr, &exe_utc, &exe_local)) {
          REXLOG_INFO("[wwe2k14] exe built (file time, local): {:04d}-{:02d}-{:02d} {:02d}:{:02d}", exe_local.wYear, exe_local.wMonth, exe_local.wDay, exe_local.wHour,
                      exe_local.wMinute);
        }
      }
    }
#endif
  }

void Wwe2k14App::OnPostSetup() {
    wwe2k14::blackbox::Step("set-up done: memory, kernel, GPU device, game files mounted");
    wwe2k14::owner_timing::StartEarly(REX_KERNEL_MEMORY()->virtual_membase());  // lane 260 (3e): the thread that ticks the vblank must exist before the first fence / flip item (no-op unless --wwe2k14_owner_vblank_ours took effect)
    ArmOwnerWindow();  // S115 LONGPOLE: the new renderer's window, photo / case pictures, the paint request (src/app/app_run_wiring.cpp)
    // The old path keeps answering the game's fences and flips but draws nothing (SDK gpu_no_draw). Here, not in OnPreSetup: the GPU
    // plugin that defines the switch is loaded after OnPreSetup. Left alone if set on the command line.
    if (REXCVAR_GET(wwe2k14_rdr_owner) && !wwe2k14::GuestGpuOnly() && rex::cvar::GetFlagSource("gpu_no_draw") == rex::cvar::Source::kDefault) {  // (lane 241: nothing old to switch off under guest_gpu_only)
      const bool set = rex::cvar::SetFlagByName("gpu_no_draw", "true");
      REXLOG_INFO("[rdr][live] owner mode: the old path draws nothing (gpu_no_draw {})", set ? "on" : "NOT FOUND: the old path still draws");
    }
    // Session 95 (flat guest memory): this exe's recompiled code and hooks add the offset they were compiled with; the
    // SDK's heap says what the mapping really is. An exe and a rexruntime.dll from different builds would read every
    // physical allocation 4 KB off, silently: stop here instead. (The generated macro against the header: the
    // static_assert above the class.)
    if (const auto* e0 = runtime()->memory()->LookupHeap(0xE0000000u);
        e0 && e0->host_address_offset() != ::rex::memory::detail::PhysicalHostOffset(0xE0000000u)) {
      REXLOG_CRITICAL("[wwe2k14] this exe and rexruntime.dll come from different builds (0xE0000000 host offset {:#x} vs {:#x}): stopping",
                      ::rex::memory::detail::PhysicalHostOffset(0xE0000000u), e0->host_address_offset());
      rex::FlushLogging();  // lane 302: the log is written by a thread; _Exit would lose the CRITICAL line
      std::_Exit(3);
    }
    REXLOG_INFO("[wwe2k14] game_data_root: {} ({})", game_data_root().string(),
                std::filesystem::is_regular_file(game_data_root()) ? "disc image" : "folder");
    REXLOG_INFO("[wwe2k14] user_data_root: {}", user_data_root().string());  // Session 53: the save folder in use
    if (const int slot = wwe2k14::save_slot_start::g_chosen)  // S115 SLOTDIRECT: the folder given holds save slots and no --wwe2k14_shared_root came
      REXLOG_INFO("[wwe2k14] save slot {}: chosen by the game (the launcher's active slot; started without the launcher's slot flags)", slot);
    {   // S115 GAMEROOT (save slots): the machine's folder (--wwe2k14_shared_root; default the save folder): the caches, the achievements, the keyboard binds
      const std::filesystem::path shared = wwe2k14::shared_root::Root(user_data_root());
      const bool own = shared != user_data_root();
      REXLOG_INFO("[wwe2k14] shared_root: {} (cache: {}){}", shared.string(), runtime()->cache_root().string(),
                  own ? "" : " (the save folder: --wwe2k14_shared_root not set)");
      // The SDK read the achievements from <user data>\achievements before this (LoadXexImage -> SetExecutableModule -> LoadAchievementsData, ahead
      // of OnPostSetup): with a shared root they are read and written there instead. The game's thread has not run: nothing unlocked yet is lost.
      if (own) {
        if (auto* ks = runtime()->kernel_state()) {
          const std::filesystem::path file = wwe2k14::shared_root::AchievementsFile(shared, ks->title_id());
          ks->achievements().SetUnlockSavePath(file);
          ks->achievements().LoadUnlockState();
          REXLOG_INFO("[wwe2k14] achievements: {}", file.string());
        }
      }
    }
    wwe2k14::xdet_check::PostSetup(game_data_root());  // Session 77 (P7): the profile's notes, the identity line
    RegisterSceneContributors();  // S115 S3a: the live scene's class contributors, the movie planes' arming and the game folder (src\scene_live\register_contributors.cpp)
    wwe2k14::diag::Init();  // Session 95: the diagnostic run (no-op unless --wwe2k14_diag): its folder, cvars.txt, the watchdog
    wwe2k14::slot_handover::Install(user_data_root());  // S110 SEAT2: the side record + per-character state files beside the save
    wwe2k14::seat_bind::Install(user_data_root());  // S110 SEAT3: the guests' EV files beside the save (before dlc::Install mounts them)
    wwe2k14::logo_slots_file::Install(user_data_root());  // S113 LOGOSLOTS-A: the logo files on disk decide the logo slot count with the switch (before the game starts)
    wwe2k14::jukebox_custom::Install(user_data_root());  // S112 JUKEBOX: the CUSTOM MUSIC tab's choice lives beside the save (<user data>\music\jukebox_custom.txt)
    WireMouseSources();  // S115 LONGPOLE: the jukebox arrows and the letter strip for the mouse / touch family (src/app/app_mouse.cpp)
    wwe2k14::logo_store_ext::Install(user_data_root());  // S112 LOGOHOOKS: the logo sidecars' folder (superstars\logos) and the guest pictures
    wwe2k14::title_logo_ext::Install(user_data_root());  // S112 LOGOTITLE: the created titles' logo sidecars (titles\logos, the shared picture pool)
    wwe2k14::arena_logo_ext::Install(user_data_root());  // S112 ARENALOGO: the created arenas' logo index (arenas\logos, the shared picture pool)
    wwe2k14::letter_jump::Install();  // S110 LETTER: one line saying whether the select screen's letter jump is on
    wwe2k14::roster_abc::Install();  // S110 DLCRANK / S112 ABCTABS: one line saying whether the select lists are alphabetical
    InstallTouchPadvis();  // S115 LONGPOLE: S114 PADVIS, the menu touch's switch and mode step (src/app/app_mouse.cpp)
      wwe2k14::keybinds_save::Install(wwe2k14::shared_root::Root(user_data_root()));  // Session 53 item 2.6: keyboard binds kept between starts (S115 GAMEROOT: the machine's folder, shared by the save slots)
    wwe2k14::keyboard_player::Install(runtime());  // Session 76: the keyboard as its own player (P2 beside one pad)
    for (const char* name : {"gpu_plugin", "wwe2k14_gpu_backend", "readback_resolve",
                             "gpu_allow_invalid_fetch_constants", "vsync",
                             "wwe2k14_ignore_offset_for_ranged_allocations", "log_max_file_size_mb",
                             "log_max_files"}) {
      REXLOG_INFO("[wwe2k14] {} = '{}' (source: {})", name, rex::cvar::GetFlagByName(name),
                  SourceName(rex::cvar::GetFlagSource(name)));
    }
    // Every non-default setting, so experiment flags are always on record.
    for (const std::string& name : rex::cvar::ListModifiedFlags()) {
      REXLOG_INFO("[wwe2k14] modified: {} = '{}' (source: {})", name,
                  rex::cvar::GetFlagByName(name), SourceName(rex::cvar::GetFlagSource(name)));
    }

    if (REXCVAR_GET(wwe2k14_mount_cache)) MountCachePartition();
    wwe2k14::mods::Install(runtime()->file_system(), game_data_root());  // no-op unless --wwe2k14_mods (Session 17)
    wwe2k14::superstars::g_gap_check = wwe2k14::seat_gaps::ImageDiffers;  // S112 GAPSEATS review: superstars::Load checks the loaded image's valid-id list
    wwe2k14::dlc::Install(runtime()->file_system(), game_data_root());   // no-op unless --wwe2k14_dlc (Session 32)
    wwe2k14::music_app::SetGameRoot(game_data_root());  // lane 298: the arena effects read the stock chain from the player's own sound bank
    wwe2k14::create_readback::Install();  // Session 57 (tester bug 4): readback in the create modes
    // Session 58: native BPE only in the in-game sequence (9) unless --wwe2k14_native_bpe_menus (src/decode_probe.h).
    wwe2k14::decode_probe::g_native_bpe_in_game = [] { return wwe2k14::load_probe::CurrentSequence() == 9; };
    wwe2k14::load_pipeline_wait::Install();  // Session 57 (tester bug 1): no skipped draws during in-game loads
    // Session 58: the session timeline for Report a problem (snapshots off in harness runs unless asked for).
    wwe2k14::session_log::Install(!REXCVAR_GET(wwe2k14_input_script).empty() || !REXCVAR_GET(wwe2k14_live).empty());
    wwe2k14::StartTimelineIfRequested();
    wwe2k14::StartThreadPlacement();  // logs the CPU topology; watcher only with --wwe2k14_thread_placement
    wwe2k14::StartPowerThrottle();    // Session 95: EcoQoS / core packing, nothing unless asked (power_throttle.h)
    wwe2k14::StartFlightRecorder();   // no-op unless --wwe2k14_flight_recorder (Session 8 task 11)
    wwe2k14::load_probe::StartLoadWatch();  // S105 A6W: the always-on loader watch thread (--wwe2k14_load_watch_seconds, 0 = off)

    StartScriptsAndRecorders();  // S115 LONGPOLE: the quit path, the hang guard, replay, recorders, input scripts, live (src/app/app_run_wiring.cpp)
  }

void Wwe2k14App::OnPreLaunchModule() {
    wwe2k14::blackbox::Step("the game's code loaded; preparing its first thread");
    wwe2k14::ScanForUnregisteredFunctionPointers(runtime(), PPCImageConfig, 2000);
    DumpRequestedWords();
    wwe2k14::DumpGuestImage(runtime(), PPCImageConfig, REXCVAR_GET(wwe2k14_dump_image));  // empty = off
    // Session 61: the shader list's shaders and pipelines into the storage the SDK loads right after this.
    wwe2k14::shader_list::Import(runtime()->cache_root());
    wwe2k14::rdr_reader::g_caw_cache_root = (runtime()->cache_root() / "caw").string();   // lane 153: the CAW edit-part index cache lives beside the shader caches
    wwe2k14::rdr_reader::g_ui_index_root = (runtime()->cache_root() / "ui_index").string();   // S103 PN4F (B4): the picture file index's hash cache (stream-free host)
    wwe2k14::rdr_reader::g_pipeline_store_root = (runtime()->cache_root() / "renderer_pipelines").string();   // lane 276 (used only with --wwe2k14_rdr_pipeline_store)
    wwe2k14::rdr_reader::g_astc_cache_root = (runtime()->cache_root() / "renderer_astc").string();   // S115 ASTCDEVCHECK: the player's ASTC cache (kept across updates: the cache root is never cleared)
    // OFF: the switch reads as an empty folder: no pipeline store (the stream's pipeline cache test hook is gone)
    if (!REXCVAR_GET(wwe2k14_rdr_pipeline_store_dir).empty()) wwe2k14::rdr_reader::g_pipeline_store_root = REXCVAR_GET(wwe2k14_rdr_pipeline_store_dir);   // tests: a folder that survives run_list's per-run mirror
    // Session 80 (HD 520 arc): with NATIVE's truth frames the emulated path draws nothing, so its stored pipelines are
    // not made at boot (the Surface's UHD 620: 406 stored ones at 2.6 s each, ~3 minutes before the first frame; none
    // used after). The SDK's own test for truth frames (native_renderer.cpp: refused with EDRAM renaming, or DLSS /
    // DLAA without gpu_native_truth_upscalers). Their records stay; one needed later is made on first use.
    {
      auto on = [](const char* name) {
        const std::string v = rex::cvar::GetFlagByName(name);
        return v == "true" || v == "1";
      };
      const bool upscaler_refuses = (on("gpu_dlss") || on("gpu_dlaa")) && !on("gpu_native_truth_upscalers");
      const bool truth = rex::cvar::GetFlagByName("gpu_native") == "2" && on("gpu_native_truth") &&
                         !on("gpu_edram_rename") && !upscaler_refuses;
      if (truth && rex::cvar::GetFlagSource("vulkan_stored_pipelines_at_boot") == rex::cvar::Source::kDefault)
        rex::cvar::SetFlagByName("vulkan_stored_pipelines_at_boot", "false");
    }
    // S103 P7 H1 (review B1 / B5): no stream, so the scene host is the renderer: it owns the swapchain on the game window (known since OnPostSetup) and is the poster of every present. Started LAST here: the
    // contributors have registered (OnPostSetup), the pipeline store folder is set (above), and the guest has not run a frame yet (the keeper must be attached before the first present).
    wwe2k14::scene_host::g_start_failure_sink = [](const std::string& reason, const std::string& card) {
      wwe2k14::blackbox::Note("FAILED: the new renderer could not start: %s", reason.c_str());
      wwe2k14::rdr_reader::ShowStartFailure(reason, card);
    };
    if (REXCVAR_GET(wwe2k14_rdr_owner) && wwe2k14::rdr_reader::g_owner_window && !wwe2k14::scene_host::StartForGame())
      REXLOG_ERROR("[host] no renderer: this build has no other way to show a picture");
    else if (REXCVAR_GET(wwe2k14_rdr_owner) && !wwe2k14::rdr_reader::g_owner_window)
      wwe2k14::scene_host::StartFailedNoWindow();   // no native window: the failure path with its reason (never a silent black screen)
  }

void Wwe2k14App::MountCachePartition() {
    constexpr std::string_view kMountPath = "\\Device\\WWE2K14Cache";
    const auto host_path = wwe2k14::shared_root::CachePartition(wwe2k14::shared_root::Root(user_data_root()));  // S115 GAMEROOT: the machine's, not one save slot's
    std::error_code ec;
    std::filesystem::create_directories(host_path, ec);
    auto* file_system = runtime()->file_system();
    // Session 83: a host folder reports a 64 MB volume (128 K units of 512 bytes, host_path_device.h), under the 157 MB
    // free that MATCH HIGHLIGHTS checks for before it creates cache:\Spectacular.rps; report a 2 GB one like the 360's.
    struct CacheDevice : rex::filesystem::HostPathDevice {
      using HostPathDevice::HostPathDevice;
      uint32_t total_allocation_units() const override { return 4 * 1024 * 1024; }
      uint32_t available_allocation_units() const override { return 4 * 1024 * 1024; }
    };
    auto device = std::make_unique<CacheDevice>(kMountPath, host_path, false);
    if (!device->Initialize() || !file_system->RegisterDevice(std::move(device)) ||
        !file_system->RegisterSymbolicLink("cache:", kMountPath)) {
      REXLOG_WARN("[wwe2k14] failed to mount cache: at {}", host_path.string());
      return;
    }
    REXLOG_INFO("[wwe2k14] cache: mounted at {}", host_path.string());
  }

void Wwe2k14App::DumpRequestedWords() {
    std::stringstream requests(REXCVAR_GET(wwe2k14_dump_words));
    std::string item;
    while (std::getline(requests, item, ',')) {
      auto colon = item.find(':');
      uint32_t addr = uint32_t(std::strtoul(item.substr(0, colon).c_str(), nullptr, 0));
      uint32_t count = colon == std::string::npos ? 1 : uint32_t(std::strtoul(item.substr(colon + 1).c_str(), nullptr, 0));
      for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* p = runtime()->memory()->TranslateVirtual<const uint8_t*>(addr + 4 * i);
        uint32_t v = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
        REXLOG_INFO("[wwe2k14][dump] 0x{:08X} [{}] = 0x{:08X}", addr + 4 * i, i, v);
      }
    }
  }

std::string_view Wwe2k14App::SourceName(rex::cvar::Source source) {
    switch (source) {
      case rex::cvar::Source::kDefault: return "default";
      case rex::cvar::Source::kConfig: return "config file";
      case rex::cvar::Source::kEnvironment: return "environment";
      case rex::cvar::Source::kCommandLine: return "command line";
      case rex::cvar::Source::kRuntime: return "runtime/code";
    }
    return "?";
  }
