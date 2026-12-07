// S115 LONGPOLE: Wwe2k14App, the owner window's wiring and the run's scripts, recorders and harness installs. Carved out of OnPostSetup (src/app/app_post_setup.cpp) by include family (the statements moved verbatim, in place of each a call of
// the member below): a unit of the main group (CMakeLists.txt WWE2K14_MAIN_SOURCES: src/pch_main.h is its precompiled header) and of the
// App's units (tools/compile/app_units.py EXTRA). It includes only what these bodies name.
#include "../wwe2k14_app.h"

#include "app_cvars.h"
#include "../android_lifecycle.h"
#include "../android_surface_events.h"
#include "../audio_capture.h"
#include "../audio_health.h"  // S115 C65STALL
#include "../case/case_hook.h"
#include "../case/case_writer.h"
#include "../director.h"
#include "../display_mode.h"
#include "../run_log.h"  // S115 GUESTFRAME review: CurrentLogNumber (was frame_stats.h; wwe2k14_rdr_owner is declared by shown_frame.h)
#include "../hang_guard.h"
#include "../input_script.h"
#include "../live_control.h"
#include "../matte.h"
#include "../perf_report.h"
#include "../photo_mode.h"
#include "../precompile.h"
#include "../renderer/player/png.h"
#include "../renderer_game/owner_globals.h"
#include "../renderer_host/host_start.h"
#include "../renderer_host/overlay_off.h"
#include "../replay.h"
#include "../reshoot.h"
#include "../runin.h"
#include "../shown_frame.h"
#include "../tron_export.h"

// OnPostSetup, after owner_timing::StartEarly: the window the new renderer presents to and what hangs off it.
void Wwe2k14App::ArmOwnerWindow() {
    // Session 100 stage B: the window the new renderer presents to (the SDK's own SDL window; the game's SDL copy cannot see it).
    if (REXCVAR_GET(wwe2k14_rdr_owner) && window()) {
      wwe2k14::rdr_reader::g_owner_window = window()->GetNativeWindowHandle();
#if defined(__ANDROID__)
      // Lane 235: Android destroys the ANativeWindow in the background and makes a new one on return; our swapchain (owner mode) asks
      // for the current one every frame and follows SDL's app-state events (the SDK's own fix, f5d75cd, only reaches its presenter).
      wwe2k14::rdr_reader::g_owner_window_source = [](void* user) -> void* {
        return static_cast<rex::ui::Window*>(user)->GetNativeWindowHandle();
      };
      wwe2k14::rdr_reader::g_owner_window_source_user = window();
      wwe2k14::android_surface_events::Install();
#endif
#if defined(_WIN32)
      wwe2k14::rdr_reader::g_owner_instance = GetModuleHandleW(nullptr);
#endif
      // Settings parity S11 (SDK 88e4077): with presentation detached the SDK asks for our immediate drawer (OnCreateImmediateDrawer), so
      // OnCreateDialogs has run and installed everything, the drawer dialogs included (CineCam, inspector, check banner, performance
      // overlay, upscale guard: drawn by the new renderer). Without a drawer (an older SDK) the installs that need none run here (S100:
      // the WM30 jump never armed in owner mode, run 6894).
      if (!imgui_drawer()) InstallWithoutDrawer();
      // Photo mode saves through the new renderer (no SDK presenter in owner mode).
      {   // S103 AIM (review fix 5): in the stream-free build the pictures of photo mode, the bug button (picture.png) and a run exit are the host's last presented picture (g_shown_frame_owner, host_start.cpp), written as a PNG here
        static const auto save_shown = [](const std::filesystem::path& path) -> bool {
          rex::ui::RawImage image;
          if (!wwe2k14::g_shown_frame_owner || !wwe2k14::g_shown_frame_owner(image) || image.data.size() < size_t(image.width) * image.height * 4) return false;
          std::error_code ec;
          if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
          return rdr::WritePng(path, image.data.data(), uint32_t(image.width), uint32_t(image.height));
        };
        wwe2k14::photo::g_owner_save = save_shown;
        case_hook::SetPictureSaver(save_shown);
        case_hook::SetLastPictureSaver(save_shown);
      }
      rdr_case::g_drain_log = [] { rex::DrainLogging(500); };  // lane 302 (review N1): the case worker reads the log file
      case_hook::SetExitFlusher([] { rex::FlushLogging(); });  // the exit zip reads the log: flush it (the stream's per-class final census line is not written)
      // S103 AIM: the stream-free build's paint request, once per game present from the host's poster (host_start.cpp PostTick). skip_idle: no request while no dialog is open and no list is on the screen.
      if (imgui_drawer() && wwe2k14::rdr_overlay_off::g_drawer) {
        wwe2k14::scene_host::g_on_present = [this] {
          wwe2k14::rdr_overlay_off::RequestPaint([this](std::function<void()> f) { app_context().CallInUIThread(std::move(f)); }, window(), imgui_drawer());
        };
      }
    }
  }

// OnPostSetup, last: the run's quit path, the hang guard, replay and the recorders, the input scripts and the live channel.
void Wwe2k14App::StartScriptsAndRecorders() {
    // Input scripts can end the run the same way Alt+F4 does.
    wwe2k14::g_request_quit = [this] {
      app_context().CallInUIThreadDeferred([this] {
        // RequestClose closes without asking OnWindowCloseRequested (SDL: PerformClose), so write it here too.
        wwe2k14::perf_report::Write();  // no-op unless --wwe2k14_perf_report (Session 20)
        wwe2k14::display_mode::Restore("script quit");  // Session 95
        if (window()) window()->RequestClose();
      });
    };
    wwe2k14::android_lifecycle::Install(  // Session 95
        [this](std::function<void()> f) { app_context().CallInUIThreadDeferred(std::move(f)); });
    // Lane 256 (N1): in owner mode the SDK presenter shows nothing (or does not exist), so its capture would read a dark picture and the guard
    // would say a false "BLACK: dark picture". No capture then (Pictures() is skipped); the "no present" rule still names a black screen.
    wwe2k14::hang_guard::Start(wwe2k14::CurrentLogNumber(), REXCVAR_GET(wwe2k14_rdr_owner) ? wwe2k14::hang_guard::Capture{} : wwe2k14::hang_guard::Capture{[this](rex::ui::RawImage& image) {  // Session 95 (after diag::Init)
      auto* graphics = runtime()->graphics_system();
      auto* presenter = graphics ? graphics->presenter() : nullptr;
      return presenter && presenter->CaptureGuestOutput(image);
    }});
    wwe2k14::replay::g_replay.Init();  // no-op unless --wwe2k14_replay_* (Session 16)
    if (!wwe2k14::replay::g_replay.StopReason().empty()) {
      // Session 32: a replay whose DLC packs are not on: say so (a box when the launcher asks for one; every other run
      // only logs it, so an unattended run never waits on a click: review), close.
      if (REXCVAR_GET(wwe2k14_replay_dlc_box)) {
        const std::string& why = wwe2k14::replay::g_replay.StopReason();
        MessageBoxW(nullptr, std::wstring(why.begin(), why.end()).c_str(), L"WWE 2K14: replay", MB_OK | MB_ICONWARNING);
      }
      wwe2k14::g_request_quit();
    }
    wwe2k14::reshoot::Install();       // no-op unless --wwe2k14_reshoot (Session 16)
    wwe2k14::matte::Install();         // no-op unless --wwe2k14_matte (Session 16)
    wwe2k14::runin::Install();         // no-op unless --wwe2k14_runin (Session 16)
    wwe2k14::director::Install();
    wwe2k14::tron_export::Install();  // no-op unless --wwe2k14_tron_export      // Session 17: --wwe2k14_director (after runin: its handler runs run-ins)
    wwe2k14::precompile::Install();   // no-op unless --wwe2k14_precompile (Session 70: the launcher's precompile)
    wwe2k14::audio_capture::Install();  // no-op unless --wwe2k14_audio_capture (Session 18)
    wwe2k14::audio_health::Install(!REXCVAR_GET(wwe2k14_audio_capture).empty());  // S115 C65STALL: the audio health line's count (off while the capture holds the tap)
    wwe2k14::g_input_script.Init();
    wwe2k14::live::Install();  // no-op unless --wwe2k14_live (Session 29)
  }
