// S115 GETENVARGS: the viewer's debug switches and planted faults, set ONLY by viewer_main.cpp's argv parsing (main), never by an environment
// variable (tools\scene\getenv_lint.py: no getenv in player code). Read by the renderers' Init and the window's creation, both after the parse.
//   --rdr-validation N     our renderer's validation layer (rdr::RendererOptions::validation): rdr / own / rdr_record backends. A plain option.
//   --background-window    the Win32 window opens off-screen, behind, without the focus or a taskbar button (platform_win32.cpp; tests). A plain option.
//   --plant-no-textures    TEST ONLY (WWE_VIEWER_RECORD builds): the front-end draws untextured (rdr_scene::FrontEndOptions::textures = false).
//   --plant-no-palette     TEST ONLY (WWE_VIEWER_RECORD builds): wrestlers drawn without their bone palette (bind pose).
//   --plant-old-piece-cut  TEST ONLY (WWE_VIEWER_RECORD builds): the vk / d3d11 scene draws a SUBM piece's translucent mesh with the viewer's cut before
//                          S115 VKGAMERULES (hair-class cards at 1/255, no depth write) instead of piece_draw_rule.h PieceCut (wrestler_selftest.py's twin).
#pragma once

namespace view {

struct ViewerSwitches {
  int rdr_validation = 0;
  bool background_window = false;
  bool plant_no_textures = false;
  bool plant_no_palette = false;
  bool plant_old_piece_cut = false;
};

inline ViewerSwitches& Switches() {
  static ViewerSwitches s;
  return s;
}

}  // namespace view
