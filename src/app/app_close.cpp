// S115 SPLIT S3 (tools/compile/app_units.py): Wwe2k14App, close, focus and shutdown. The class is declared in src/wwe2k14_app.h; this unit is a member of the
// main group (CMakeLists.txt WWE2K14_MAIN_SOURCES: src/pch_main.h is its precompiled header). Moved verbatim out of the class.
#include "../wwe2k14_app.h"

// S115 S3 commit 2: what these bodies name, each header the one that declares it (SPLIT3PROBE section 4; the compiler judges the list).
#include "app_cvars.h"
#include "../android_lifecycle.h"
#include "../audio_capture.h"
#include "../blackbox.h"
#include "../bookmark.h"
#include "../check_prompt.h"
#include "../cinecam.h"
#include "../d3d_textures.h"  // defines d3d_tex::OnDraw (declared only in d3d_layer.h, which this unit reaches)
#include "../display_mode.h"
#include "../inspector.h"
#include "../load_watch.h"
#include "../music_picker.h"
#include "../music_preview.h"  // defines entrance_music::OnPreviewFrame (declared only in entrance_music.h, which this unit reaches)
#include "../owner_timing.h"
#include "../perf_report.h"
#include "../power_throttle.h"
#include "../renderer_host/host_start.h"
#include "../thread_placement.h"

bool Wwe2k14App::OnWindowCloseRequested() {
    wwe2k14::display_mode::Restore("close requested");  // Session 95
    wwe2k14::perf_report::Write();  // no-op unless --wwe2k14_perf_report
    return true;
  }

void Wwe2k14App::OnWindowFocusChanged(bool focused) {
    // A failed re-apply leaves a 1280x720 window in the corner of the native desktop: toggle fullscreen so SDL re-reads
    // the monitor bounds.
    if (wwe2k14::display_mode::OnFocus(focused) && window()) {
      window()->SetFullscreen(false);
      window()->SetFullscreen(true);
    }
  }

#if defined(__ANDROID__)
void Wwe2k14App::OnClosing(rex::ui::UIEvent& e) {
    (void)e;
    REXLOG_INFO("[life] window closing: quit to the launcher");
    wwe2k14::blackbox::Note("quit to the launcher (the game closed its window)");
    rex::RunQuitFlushes(400);  // S101 lane 216: the final census lines (the SDK's OnClosing does this on the PC; this override replaces it)
    rex::FlushLogging();
    wwe2k14::android_lifecycle::WriteExitRequest("the game closed its window");
    std::this_thread::sleep_for(std::chrono::seconds(2));
    std::_Exit(0);
  }
#endif

void Wwe2k14App::OnShutdown() {
    wwe2k14::owner_timing::RequestStop();  // lane 260: no more vblanks dispatched from our clock into the tearing-down runtime
    wwe2k14::display_mode::Restore("shutdown");  // Session 95: guest exit / setup failure paths
    wwe2k14::load_probe::g_load_watch_stop.store(true, std::memory_order_relaxed);  // S105 A6W: the loader watch thread stops touching the guest
    wwe2k14::StopThreadPlacement();
    wwe2k14::StopPowerThrottle();
    wwe2k14::scene_host::StopForGame();   // S103 P7 H1
    wwe2k14::inspector::Shutdown();  // no-op unless --wwe2k14_inspector
    wwe2k14::cinecam::Shutdown();    // no-op unless --wwe2k14_cinecam
    wwe2k14::check::Shutdown();      // Session 29: no-op outside harness runs
    wwe2k14::music_picker::Shutdown();  // lane 291
    wwe2k14::bookmark::Shutdown();   // Session 29
    wwe2k14::audio_capture::Shutdown();  // Session 18
  }
