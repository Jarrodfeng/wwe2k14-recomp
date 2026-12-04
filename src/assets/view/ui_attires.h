// S112 ATTUI (Jarrod, 2026-12-03 22:0x: "replace the ring and entrance attire buttons under the model preview with just a big attires
// button, that opens a window that has two columns, listing the attires"): the ATTIRES panel of the SUPERSTAR IMPORTER window.
// Drawn in the importer's right column in place of the form, like the crop step (ui_importer.cpp Attires), so the 3D preview on the
// left stays in view and live: picking a cell shows that attire there. One row per attire (importer::AttireList, src\importer\attire_set.h):
// column 1 the ring attire (row 0 = the pac CHOOSE .ZIP OR .PAC gave, always there), column 2 its entrance attire (a .pac of its own,
// else the ring pac's own entrance attire, else an UPLOAD .PAC button); below the rows "+ ADD ATTIRE (.PAC)", off at kMaxAttires with the
// reason said. Rows 1.. can be removed. The panel only DRAWS and says what was pressed (AttireAsk); the importer window does the picking,
// copying and previewing outside the frame. The rows scroll with the right column itself (its TouchScroll on the phone).
// Pure Dear ImGui + std.
#pragma once
#include <functional>
#include <string>

#include "imgui.h"

#include "../../importer/attire_card.h"  // S112 ATTIRENAME: kMaxNameChars, DefaultName (+ attire_set.h)
#include "../../importer/attire_set.h"

namespace view {
namespace ui {

// What the player pressed in the ATTIRES panel this frame.
struct AttireAsk {
  enum Kind {
    kNone,
    kShow,           // preview the cell (row, entrance)
    kAddRing,        // "+ ADD ATTIRE (.PAC)": pick a pac, add it as a new row
    kPickEntrance,   // pick a pac to be this row's entrance attire
    kClearEntrance,  // forget this row's picked entrance pac
    kRemove,         // remove this row (rows 1.. only)
    kClose,          // DONE: back to the form
    kRename          // S112 ATTIRENAME: OK / Enter in a row's name field (rows 1.. only): `name` = what was typed
  };
  Kind kind = kNone;
  int row = 0;
  bool entrance = false;  // kShow: the entrance column
  std::string name;       // kRename
};

// S112 ATTIRENAME: the row whose name is being edited (RENAME pressed: its text field with OK / CANCEL in place of its name line). The importer keeps it.
struct AttireEdit {
  int row = -1;  // -1 = none
  char buf[importer::attires::kMaxNameChars + 1] = {};
  bool focus = false;  // put the keyboard in the field on the next frame (the phone's keyboard opens)
};

// The importer window's look, lent to the panel (its slanted button and its red section head).
struct AttireLook {
  float d = 1;
  bool phone = false;
  std::function<bool(const char* label, ImVec2 size, bool primary, bool enabled)> button;
  std::function<void(const char* title)> head;
};

// Draws the panel for `list` in a window `w` wide. shown_row / shown_entrance = the cell the preview shows (framed in red); `busy` (a
// build or a bulk import running) turns every change off. `edit` = the row being renamed (opened, cancelled and closed here). Returns what was
// pressed (kind kNone = nothing).
AttireAsk DrawAttires(const AttireLook& look, float w, const importer::AttireList& list, int shown_row, bool shown_entrance, bool busy, AttireEdit& edit);

// The name a cell shows: the pac's file name without its folder.
std::string AttireCellName(const std::string& path);
// The sentence said when the list is full (kMaxAttires).
std::string AttireCapWhy();

}  // namespace ui
}  // namespace view
