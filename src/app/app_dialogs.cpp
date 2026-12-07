// S115 SPLIT S3 (tools/compile/app_units.py): Wwe2k14App, the overlay drawer, the dialogs and the installs that need the window. The class is declared in src/wwe2k14_app.h; this unit is a member of the
// main group (CMakeLists.txt WWE2K14_MAIN_SOURCES: src/pch_main.h is its precompiled header). Moved verbatim out of the class.
#include "../wwe2k14_app.h"

// S115 S3 commit 2: what these bodies name, each header the one that declares it (SPLIT3PROBE section 4; the compiler judges the list).
// S115 LONGPOLE: mouse_menu.h / touch_menu.h (~340 of our headers) are src/app/app_mouse.cpp's (InstallMouseAndTouchMenus).
#include "app_cvars.h"
#include "../bookmark.h"
#include "../check_prompt.h"
#include "../cinecam.h"
#include "../inspector.h"
#include "../keyboard_typing.h"
#include "../music_picker.h"
#include "../music_preview.h"  // defines entrance_music::OnPreviewFrame (declared only in entrance_music.h, which this unit reaches)
#include "../perf_overlay.h"
#include "../photo_mode.h"
#include "../renderer_host/overlay_off.h"
#include "../runin.h"
#include "../screen_text.h"
#include "../upscale_guard.h"
#include "../wm30_jump.h"

std::unique_ptr<rex::ui::ImmediateDrawer> Wwe2k14App::OnCreateImmediateDrawer() {
    if (!REXCVAR_GET(wwe2k14_rdr_owner)) return nullptr;
    // S103 AIM: no command stream: the drawer records into the scene host's static mailbox (src\renderer_host\overlay_off.h), which the host drains onto the renderer before each presented frame.
    auto drawer = std::make_unique<wwe2k14::rdr_overlay_off::Drawer>();
    wwe2k14::rdr_overlay_off::g_drawer = drawer.get();
    REXLOG_INFO("[rdr][overlay] the scene host draws the app's dialogs");
    return drawer;
  }

std::unique_ptr<rex::ui::AchievementNotificationDialog> Wwe2k14App::CreateAchievementNotificationDialog() {
    if (!imgui_drawer() || !immediate_drawer() || !runtime()) return nullptr;
    return std::make_unique<wwe2k14::rdr_overlay_off::OffToast>(imgui_drawer(), immediate_drawer(), runtime());
  }

void Wwe2k14App::OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) {
    ApplyWindowIcon();  // Session 17: game_logo.png, embedded by the build (no-op without it)
    wwe2k14::inspector::Install(drawer, PPCImageConfig.code_base, PPCImageConfig.code_size, PPCImageConfig.image_base,
                                PPCImageConfig.image_size,
                                [this](std::function<void()> f) { app_context().CallInUIThreadDeferred(std::move(f)); });
    wwe2k14::cinecam::Install(window(), drawer);  // Session 13 CineCam free camera; no-op unless --wwe2k14_cinecam
    // Session 37: a failed FSR is turned off with a notice (no-op unless --wwe2k14_fsr).
    wwe2k14::upscale_guard::Install(
        drawer, [this](std::function<void()> f) { app_context().CallInUIThreadDeferred(std::move(f)); });
    // Session 29: `check TEXT` banner + F1 / F2 / F5, only in harness runs (an input script or the live channel).
    const bool harness = !REXCVAR_GET(wwe2k14_input_script).empty() || !REXCVAR_GET(wwe2k14_live).empty();
    wwe2k14::check::Install(
        drawer, [this](std::function<void()> f) { app_context().CallInUIThreadDeferred(std::move(f)); }, harness,
        window() ? window()->GetNativeWindowHandle() : nullptr);
    // Session 80: the performance overlay (no-op unless --wwe2k14_perf_overlay).
    wwe2k14::music_picker::Install(  // lane 291: the USER PLAYLIST song picker (a no-op without the mods folder)
        drawer, [this](std::function<void()> f) { app_context().CallInUIThreadDeferred(std::move(f)); });
    wwe2k14::perf_overlay::Install(
        drawer, [this](std::function<void()> f) { app_context().CallInUIThreadDeferred(std::move(f)); });
    InstallWithoutDrawer();
  }

void Wwe2k14App::InstallWithoutDrawer() {
    const bool harness = !REXCVAR_GET(wwe2k14_input_script).empty() || !REXCVAR_GET(wwe2k14_live).empty();
    wwe2k14::runin::InstallBind();  // Session 16: F9 = run-in (no-op unless --wwe2k14_runin)
    wwe2k14::photo::Install();  // Session 33 photo mode; no-op unless --wwe2k14_photo_mode
    wwe2k14::typing::Install(window());  // Session 55; no-op unless --wwe2k14_keyboard_typing
    InstallMouseAndTouchMenus();  // S115 LONGPOLE: Session 67 mouse menus + S114 TOUCHMENU (src/app/app_mouse.cpp)
    wwe2k14::wm30::Install();   // Session 34; no-op unless --wwe2k14_wm30
    wwe2k14::bookmark::Install(harness);  // Session 29: F11 = "that, just now" bundle (Session 58: players too)
    wwe2k14::screen_text::Enable(harness);  // Session 30: text the game fetched, for scripts / live / bookmarks
  }

void Wwe2k14App::ApplyWindowIcon() {
#if defined(_WIN32) && defined(WWE2K14_HAS_ICON)
    HINSTANCE inst = GetModuleHandleW(nullptr);
    HICON icon_big = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                              GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    HICON icon_small = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                                GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    if (!icon_big) return;
    struct Icons {
      HICON big, sm;
    } icons{icon_big, icon_small ? icon_small : icon_big};
    EnumWindows(
        [](HWND h, LPARAM lp) -> BOOL {
          DWORD pid = 0;
          GetWindowThreadProcessId(h, &pid);
          if (pid != GetCurrentProcessId()) return TRUE;
          const auto* ic = reinterpret_cast<const Icons*>(lp);
          SendMessageW(h, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(ic->big));
          SendMessageW(h, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(ic->sm));
          SetClassLongPtrW(h, GCLP_HICON, reinterpret_cast<LONG_PTR>(ic->big));
          SetClassLongPtrW(h, GCLP_HICONSM, reinterpret_cast<LONG_PTR>(ic->sm));
          return TRUE;
        },
        reinterpret_cast<LPARAM>(&icons));
#endif
  }
