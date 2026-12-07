// S115 LONGPOLE: Wwe2k14App, the mouse / touch wiring. Carved out of OnPostSetup (src/app/app_post_setup.cpp) and InstallWithoutDrawer (src/app/app_dialogs.cpp) by include family (the statements moved verbatim, in place of each a call of
// the member below): a unit of the main group (CMakeLists.txt WWE2K14_MAIN_SOURCES: src/pch_main.h is its precompiled header) and of the
// App's units (tools/compile/app_units.py EXTRA). It includes only what these bodies name.
#include "../wwe2k14_app.h"

#include "../jukebox_header.h"
#include "../letter_jump.h"
#include "../letter_ui.h"
#include "../mouse_letter_strip.h"
#include "../mouse_menu.h"
#include "../mouse_rules/jukebox_sdk.h"
#include "../touch_menu.h"
#include "../touch_padvis.h"

// OnPostSetup, after jukebox_custom::Install: the hit sources the mouse / touch family reads.
void Wwe2k14App::WireMouseSources() {
    wwe2k14::mouse_jukebox::g_arrow_source = &wwe2k14::jukebox_header::ArrowsForMouse;  // S112 JUKEHEAD: the header arrows' hit boxes for the jukebox mouse / touch family
    wwe2k14::mouse_letter_strip::g_strip_source = &wwe2k14::letter_ui::StripsForMouse;  // S112 LETTERTAP: the letter strip's hit areas for the select screen's mouse / touch
    wwe2k14::mouse_letter_strip::g_jump = &wwe2k14::letter_jump::JumpForMouse;  // S112 LETTERTAP: a strip click's jump (the trigger's own OnTrigger, or OnLetter)
  }

// OnPostSetup, after roster_abc::Install.
void Wwe2k14App::InstallTouchPadvis() {
    wwe2k14::touch_padvis::Install();  // S114 PADVIS: the menu touch's switch and its mode step (Android only; nothing elsewhere)
  }

// InstallWithoutDrawer, after typing::Install.
void Wwe2k14App::InstallMouseAndTouchMenus() {
    wwe2k14::mouse_menu::Install(  // Session 67 (the cvar is checked per event: live switchable); S111 MOUSEVERBS: the poster the script's mouse verbs use
        window(), [this](std::function<void()> f) { return app_context().CallInUIThreadDeferred(std::move(f)); });
    wwe2k14::touch_menu::Install();  // S114 TOUCHMENU (Android): after the listener and its UI poster; empty elsewhere
  }
