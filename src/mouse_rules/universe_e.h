// universe_e: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 UNIVEDIT (docs\research\s114\UNIVEDIT.md): the WWE Universe edit / hub pages.
namespace mouse_universe_e {
namespace mr = wwe2k14::mouse_mixin_page_rules;

// EDIT TITLES (page vt 0x820418B8, ctor sub_828C6E50): the mixin row is the title, and the list helper L = page + 348 (obj + 320; window 7,
// wrap) is stepped by the post-move sub_828C6988. Visible row k is drawn as item L+4 + k (sub_828C7798), so universe_b's List answers.
inline constexpr mr::Adapter kEditTitlesAdapter{.cursor = &::mouse_universe_b::List<320>::Cursor,
                                                .count = &::mouse_universe_b::List<320>::Count,
                                                .shown = &::mouse_universe_b::List<320>::Shown,
                                                .target = &::mouse_universe_b::List<320>::Target};

// A column target that keeps the current column: a row whose cells all share one element (the column is no choice there), so the walk
// presses no LEFT / RIGHT on it.
inline int KeepCol(mr::Reader rd, uint32_t obj) { return static_cast<int32_t>(rd(obj + mr::kMCol)); }

// The roster main page (page vt 0x82042DB8, ctor sub_828D39E8): 5 rows x 2 columns; cell (r, c) = the draw sub_828D2050's stack table
// entry 2r + c (+20..+10C), elements of [page+564] (layout slot 20). Rows 0, 3 and 4 draw one element in both columns; the post-move
// sub_828D2968 turns the column off AND sets it to 0 on rows 0 and 4 (+1C4..+1E0), and on row 3 LEFT / RIGHT step its value
// (+E0..+154). So the walk moves the row first (the row's Cells::row_first: a column press on row 3 would step the value, one on
// rows 0 / 4 moves nothing), rows 0 / 4 aim at column 0 (where the game puts the cursor there) and row 3 keeps the column the
// cursor brings (a row walk never changes it on rows 1..3).
inline constexpr int kRosterMainCells[10] = {551, 551, 559, 570, 590, 598, 605, 605, 544, 544};
inline int RosterMainElement(mr::Reader, const mr::Rule&, uint32_t, int col, int row) {
  return col >= 0 && col < 2 && row >= 0 && row < 5 ? kRosterMainCells[2 * row + col] : -1;
}
inline int RosterMainTarget(mr::Reader rd, const mr::Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (!col_axis) return row;
  return row == 0 || row == 4 ? 0 : row == 3 ? KeepCol(rd, obj) : col;
}
inline constexpr mr::Adapter kRosterMainAdapter{.target = &RosterMainTarget, .element = &RosterMainElement};

// The rivalry setup page (page vt 0x82044270, refresh sub_828E5E50): 4 rows; rows 0 (TYPE) and 1 (DURATION) are value rows whose plates
// are 594 / 603 of [page+11000] (layout slot 19, groups 19 / 20 child 0) and whose LEFT / RIGHT move the mixin column (sub_828E4E98).
// S114 UNIVREST: the page's tick sub_828E63E0 lights row k's entry 0x83627D68 + 24 k (k < 4); its plate word +20 is 594, 603, 637 (row 2:
// the participants panel of group 21, the portraits 647 / 648 or 643..646 inside it) and none on row 3, whose entry lights only the line
// 591 (its word +16). Rows 2 / 3 have no column (sub_828E4E98) and take A (slot 35 sub_828E4CF8: row >= 2).
inline constexpr int kRivalrySetupCells[4] = {594, 603, 637, 591};
inline int RivalrySetupElement(mr::Reader, const mr::Rule&, uint32_t, int col, int row) {
  return col == 0 && row >= 0 && row < 4 ? kRivalrySetupCells[row] : -1;
}
inline constexpr mr::Adapter kRivalrySetupAdapter{.element = &RivalrySetupElement};

// The rivalries base page (page vt 0x82040E08): row 0 lights the entry 0x82040D14, row 1 the entry 0x82040CFC (sub_828BD748); their
// word +20 = elements 50 / 31 of [page+2736] (layout slot 19).
inline int RivalriesBaseElement(mr::Reader, const mr::Rule&, uint32_t, int col, int row) {
  return col != 0 ? -1 : row == 0 ? 50 : row == 1 ? 31 : -1;
}
inline constexpr mr::Adapter kRivalriesBaseAdapter{.element = &RivalriesBaseElement};

// The logo grid (page vt 0x82044F10, ctor sub_828EFA70): 3 columns, rows from 1; the window's top row page + 46452 (obj + 46424), 5 rows
// (page + 46472 = obj + 46444); visible row v, column c = element 757 + 18 v + 6 c of [page+328] (layout slot 20; sub_828EEC80). A cell
// whose item 3 (row - 1) + c is past the item count page + 46460 is no target (the post-move clamps the column there: sub_828EF4C0).
inline constexpr uint32_t kLogoTop = 46424, kLogoWindow = 46444, kLogoTotalPage = 46460, kLogoTopPage = 46452;
inline int LogoShown(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) {
  return col ? 3 : static_cast<int32_t>(rd(obj + kLogoWindow));
}
inline int LogoTarget(mr::Reader rd, const mr::Rule&, uint32_t obj, int col, int row, bool col_axis) {
  return col_axis ? col : static_cast<int32_t>(rd(obj + kLogoTop)) + row;
}
inline int LogoElement(mr::Reader rd, const mr::Rule& r, uint32_t page, int col, int row) {
  if (col < 0 || col > 2 || row < 0 || row > 4) return -1;
  if (page) {
    const int item = 3 * (static_cast<int32_t>(rd(page + kLogoTopPage)) + row - 1) + col;
    if (item < 0 || item >= static_cast<int32_t>(rd(page + kLogoTotalPage))) return -1;
  }
  return r.cells.first + col * r.cells.col_step + row * r.cells.row_step;  // the core's default (ElementDefault is defined after the families)
}
inline constexpr mr::Adapter kLogoGridAdapter{.shown = &LogoShown, .target = &LogoTarget, .element = &LogoElement};

// The show-selection panel (page vt 0x82044DB8, ctor sub_828EE720): 3 x 3; cell (r, c) = the draw sub_828ED9D0's stack table entry
// 3r + c (+24..+58) of [page+364] (layout slot 20): six show plates, then the accept text 1105 across row 2. The post-move
// sub_828EE390 turns the column off on row 2 and back on (its column restored) on rows 0 / 1: the walk moves the row first.
inline constexpr int kShowPanelCells[9] = {1112, 1125, 1138, 1151, 1164, 1177, 1105, 1105, 1105};
inline int ShowPanelElement(mr::Reader, const mr::Rule&, uint32_t, int col, int row) {
  return col >= 0 && col < 3 && row >= 0 && row < 3 ? kShowPanelCells[3 * row + col] : -1;
}
inline int ShowPanelTarget(mr::Reader rd, const mr::Rule&, uint32_t obj, int col, int row, bool col_axis) {
  return !col_axis ? row : row == 2 ? KeepCol(rd, obj) : col;
}
inline constexpr mr::Adapter kShowPanelAdapter{.target = &ShowPanelTarget, .element = &ShowPanelElement};

// S114 UNIVREST: the Universe logo picker (page vt 0x82043968, mixin at page + 28). Its cursor is the grid helper at obj + 272 (row obj +
// 292, column obj + 288: the rule's Axis words), stepped once per moved d-pad bit by the post-move sub_828DBD70; sub_828D8870 copies it
// into the grid object G = [obj + 264] and keeps G's window top G + 37500 so the row stays in a 5-row window. G's draw sub_828D8930 shows
// visible cell (v, c) as the logo 758 + 18 v + 6 c + mode of [G + 4] (layout slot 20; mode 0, or 1 / 2 while G + 37508 == 1 and
// [0x8392DC3C] != 0 / == 0) for every item below 76, so a cell whose item 3 (top + v) + c is past the count G + 37496 is no target here
// (the helper never takes the cursor there).
inline constexpr uint32_t kPickGrid = 264, kPickRows = 280, kPickCount = 37496, kPickTop = 37500, kPickMode = 37508;
inline constexpr uint32_t kPickModeWord = 0x8392DC3C;
inline constexpr int kPickWindow = 5;
inline int PickerShown(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) {
  if (col) return 3;
  const int rows = static_cast<int32_t>(rd(obj + kPickRows));
  return rows < kPickWindow ? rows : kPickWindow;
}
inline int PickerTarget(mr::Reader rd, const mr::Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return col;
  const uint32_t g = rd(obj + kPickGrid);
  return g ? static_cast<int32_t>(rd(g + kPickTop)) + row : -1;
}
inline int PickerElement(mr::Reader rd, const mr::Rule& r, uint32_t page, int col, int row) {
  if (col < 0 || col > 2 || row < 0 || row >= kPickWindow) return -1;
  int mode = 0;
  if (page) {
    const uint32_t g = rd(page + r.page_off + kPickGrid);
    if (!g) return -1;
    const int item = 3 * (static_cast<int32_t>(rd(g + kPickTop)) + row) + col;
    if (item < 0 || item >= static_cast<int32_t>(rd(g + kPickCount))) return -1;
    if (rd(g + kPickMode) == 1) mode = rd(kPickModeWord) != 0 ? 1 : 2;
  }
  return r.cells.first + col * r.cells.col_step + row * r.cells.row_step + mode;
}
// S114 BANDHOOK: the cell's band is its plate 757 + 18 v + 6 c of [G + 4] in every mode (sub_828DF638 colours the 15 plates; the
// mode picks only the logo child inside it), so the whole plate takes the mouse in the custom modes too.
inline int PickerBand(mr::Reader, const mr::Rule& r, uint32_t, int col, int row) {
  if (col < 0 || col > 2 || row < 0 || row >= kPickWindow || r.cells.band_first < 0) return -1;
  return r.cells.band_first + col * r.cells.col_step + row * r.cells.row_step;
}
inline constexpr mr::Adapter kLogoPickerAdapter{.shown = &PickerShown, .target = &PickerTarget, .element = &PickerElement,
                                                .band = &PickerBand};
}  // namespace mouse_universe_e
