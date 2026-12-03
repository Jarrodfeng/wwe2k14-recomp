// cas_grids_b: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 MS_CAS_GRIDS_B (docs\research\s114\MS_CAS_GRIDS_B.md): the Create a Superstar 3-column choice grid (unit 26175, page 0x821C1D50).
// Its ctor sub_8340CBD0 picks a mode word [P+6752] (1 when its argument's +56 is 8, else 0) and sets the mixin to rows x 3 columns from
// the tables 0x821C1AA0 (rows 2 / 4) and 0x821C1AA8 (3 / 3); its highlight (vtable slot 44, sub_8340D108) lights the cell element
// [0x821C1AC8 + 4m] + the index word of entry (row + 4m) x 3 + col of the table 0x821C19E0 (8-byte entries, index at +4: 0, 1, 2, ...).
// The template page (code 1008, 0x821BB5E0) needs no code here: its rows use cas_grids' ListBar (cas_grids_b.inc).
namespace wwe2k14::mouse_mixin_page_rules::cas_grids_b {

constexpr uint32_t kChoiceMode = 6752;                // [P+6752]: 1 = the 4 x 3 grid, else the 2 x 3 grid (sub_8340CBD0 +60..+74)
constexpr int kChoiceCols = 3;                        // table 0x821C1AA8: 3 in both modes
constexpr int kChoiceRows[2] = {2, 4};                // table 0x821C1AA0
constexpr int32_t kChoiceFirst[2] = {2467, 2481};     // table 0x821C1AC8 (each table index word = its own position)

inline int ChoiceCell(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (!page) return -1;
  const int m = rd(page + kChoiceMode) == 1u ? 1 : 0;
  if (col < 0 || col >= kChoiceCols || row < 0 || row >= kChoiceRows[m]) return -1;
  return int(kChoiceFirst[m]) + row * kChoiceCols + col;
}

inline constexpr Adapter kChoiceAdapter{.element = &ChoiceCell};

}  // namespace wwe2k14::mouse_mixin_page_rules::cas_grids_b
