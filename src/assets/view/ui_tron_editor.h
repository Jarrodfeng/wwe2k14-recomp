// S115 TEVIEW (Jarrod's feature request, 2026-12-06): the TRON EDITOR mode of the Arena Viewer (wwe2k14_assets.exe --tron-editor; the
// launcher's TRON EDITOR button under ARENA VIEWER passes it with the ARENA VIEWER button's own arguments). First draft: previews only.
// Pure Dear ImGui + std; drawn by ui.cpp in place of the RUNTIME / ASSETS layout when the viewer runs in this mode.
//
//   top left  TRON EDITOR, the ARENA and TRON pickers (stock trons = the launcher's tron export; the player's mod / custom trons while
//             the mods toggle is on). A pick runs {"cmd":"tron_editor",...} (viewer_main.cpp DoTronEditor): the stage of that arena
//             with that tron playing on its screens (TronVideo), seen from the fixed stage camera (tron_editor.h Frame).
//   bottom    the UV bar (Jarrod 2026-12-06 12:3x: "the bottom bar being specifically for the UV preview ... a way to see the different
//             UV sheets"): a strip inside the bottom of the window, the 3D stage still visible above it. Small tabs, one per UV sheet
//             the loaded stage's screens sample (tron_editor::Sheet: only those present); the selected sheet's current picture with every
//             screen mesh's UV island on it outlined; the text naming it (tron_editor::SheetLabel: TITANTRON, BANNERS, WALL, MINITRON).
// VIEWRDR (docs\research\s115\VIEWRDR.md: the viewer moves onto our game renderer later): the panel never touches the renderer's GPU
// objects. The sheet's picture comes as RGBA8 from the viewer (TronVideo's newest picture on that sampler, else the asset model's still)
// and is uploaded with ui::Backend::MakeTexture (ImporterCtx::make_tex) in Pump, outside the frame; each next picture of the same size
// is written into that texture in place (ui::Backend::UpdateTexture, ImporterCtx::update_tex: S115 TEFIX).
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "tron_editor.h"
#include "ui_importer.h"  // ImporterCtx: the fonts, the textures, the command channel and the action queue ui.cpp lends a panel

namespace view {
namespace ui {

// The viewer's side (viewer_main.cpp, same thread as the UI).
struct TronEditorHost {
  std::vector<int> arenas;     // ViewerList("arena")
  std::map<int, std::string> arena_names;  // S115 TECAA: created arenas (200..249) -> their name in the save (ViewerArenaName)
  std::vector<int> trons;      // the tron export's numbers (ViewerStageWrestlers: NNN.png / MVSW / MVSB)
  std::vector<int> mod_trons;  // the mods folder's trons (mods_lookup::ScanTrons) while the mods toggle is on
  std::string lists_note;      // why a list is empty ("no tron previews ...")
  int arena = -1, tron = -1;   // shown now (tron -1 = the arena's own match look)
  std::string note;            // the last pick's problem ("" = none)
  tron_editor::Stage stage;    // the loaded arena's stage (DoLoad -> tron_editor::Measure)
  std::vector<std::string> files;  // parallel to stage.sheets: the video playing on that sheet (TronVideo::FileFor; "" = the still)
  int tab = 0;                 // the selected sheet
  float bar_px = 0;            // the bottom bar's height in window pixels (written by the panel every frame; the camera frames above it)
  // The selected sheet's picture (RGBA8, pic_w x pic_h; empty = none) and a key that changes whenever it does (viewer_main.cpp TronEditorFrame).
  std::vector<uint8_t> pic;
  int pic_w = 0, pic_h = 0;
  uint64_t pic_key = 0;
};

class TronEditorPanel {
 public:
  void SetHost(TronEditorHost* h) { h_ = h; }
  bool Active() const { return h_ != nullptr; }
  // Outside the frame (Ui::Pump): a new picture of the selected sheet is written into the texture (same size) or uploaded as a new one
  // (the old one freed). True = it changed: draw.
  bool Pump(const ImporterCtx& cx);
  void Draw(const ImporterCtx& cx);  // the whole mode's UI (inside the ImGui frame)

 private:
  TronEditorHost* h_ = nullptr;
  ImTextureID tex_ = 0;  // the sheet's picture (ui::Backend::MakeTexture), tex_w_ x tex_h_
  int tex_w_ = 0, tex_h_ = 0;
  uint64_t tex_key_ = ~0ull;
};

}  // namespace ui
}  // namespace view
