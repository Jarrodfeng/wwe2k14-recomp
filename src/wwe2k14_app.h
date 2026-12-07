// wwe2k14 - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include "dev_build.h"  // S115 RELEASEFOLLOW: wwe2k14::VersionString (src/dev_build.cpp holds the version: this header no longer reads WWE2K14_VERSION)

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/host_path_device.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system/gpu_plugin.h>

#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <string>
#include <string_view>


// Session 95 (flat guest memory): the generated code's offset (the codegen template) and the SDK header's must agree, or our
// hooks and the recompiled code read the 0xE0000000 range 4 KB apart. An SDK update without a fresh codegen stops here.
static_assert(REX_PHYS_HOST_OFFSET(0xE0000000u) == ::rex::memory::detail::PhysicalHostOffset(0xE0000000u),
              "generated code and rex/system/xmemory.h disagree: run codegen after the SDK build");

class Wwe2k14App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Wwe2k14App>(new Wwe2k14App(ctx, "wwe2k14",
        PPCImageConfig));
  }

  // Dev-layout default: with no --game_data_root, search upwards from the exe
  // (out/build/<preset>/) for game_data/extracted/default.xex.
  void OnConfigurePaths(rex::PathConfig& paths) override;

  void OnPreSetup(rex::RuntimeConfig& config) override;

  void OnPostInitLogging() override;

  // Record the effective settings in every run's log.
  void OnPostSetup() override;

  // S115 S3a: the live scene writer's class contributors register once, before any sink can attach (moved verbatim out of OnPostSetup).
  void RegisterSceneContributors();

  // Session 20 item 9: a window close (Alt+F4) asks here first, before ReXGlue's hard exit in OnClosing: the last point
  // to write the playtester report. An input script's quit (RequestClose) skips this; g_request_quit writes it.
  bool OnWindowCloseRequested() override;

  // Session 95: the 720p display mode is given back on a window close (OnWindowCloseRequested, above) and a script quit
  // (g_request_quit); also while the game is not in front (alt-tab, minimise). (ReXApp::OnClosing is private.)
  void OnWindowFocusChanged(bool focused) override;
#if defined(__ANDROID__)
  // Session 95 (piece LIFE): every in-game exit lands in the launcher. The SDK's OnClosing calls TerminateTitle, which crashes on
  // the phone (r014, QUIT TO DESKTOP: "QueueUserCallback: signal delivery failed", then CRASH_NATIVE status 6). Nothing here stops
  // the title: GameActivity's poll sees the request within 400 ms and ends the process; _Exit is the backstop.
  void OnClosing(rex::ui::UIEvent& e) override;
#endif

  // Only on ReXGlue's OnDestroy path; the usual close hard-exits (std::_Exit in ReXApp::OnClosing) before this.
  void OnShutdown() override;

  // Session 8 task 15: ImGui live inspector (src/inspector.h). Returns at once unless --wwe2k14_inspector=true.
  // Settings parity S11: with the new renderer owning the window (presentation detached), our immediate drawer records the ImGui dialogs
  // for it (src\renderer_adapter\overlay_drawer.h). Otherwise none: the SDK presenter's own drawer.
  std::unique_ptr<rex::ui::ImmediateDrawer> OnCreateImmediateDrawer() override;

  // S103 AIM (review fix 1): our achievement toast (the SDK's, same look and queue) so the paint request can tell "only the toast is open, and it is idle" from "a dialog is open".
  std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateAchievementNotificationDialog() override;

  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override;

  // The installs that need no overlay drawer: from OnCreateDialogs, or from OnPostSetup when the new renderer owns the window (no drawer).
  void InstallWithoutDrawer();

  // Image is loaded and functions registered, guest code not started yet.
  void OnPreLaunchModule() override;

 private:
  // Session 17: the window's title-bar / taskbar icon from icon resource 1 (CMakeLists.txt embeds it from
  // game_logo.png when present). ReXGlue's window doesn't apply one itself, so every top-level window of this process
  // gets it (WM_SETICON + its class icon).
  static void ApplyWindowIcon();

  // Own device path: \Device\Harddisk0\Cache0 is already claimed by ReXGlue's NullDevice.
  void MountCachePartition();

  void DumpRequestedWords();

  static std::string_view SourceName(rex::cvar::Source source);

  // S115 LONGPOLE: statements of OnPostSetup / InstallWithoutDrawer / RegisterSceneContributors moved verbatim into units of their own
  // include family (each called where the statements stood). src/app/app_run_wiring.cpp:
  void ArmOwnerWindow();
  void StartScriptsAndRecorders();
  // src/app/app_mouse.cpp:
  void WireMouseSources();
  void InstallTouchPadvis();
  void InstallMouseAndTouchMenus();
  // src/scene_live/register_contributors_stage.cpp:
  void AddParticleContributor();
  void AddStageFxContributor();
  void AddScreensContributor();
  void AddCrowdContributor();

};
