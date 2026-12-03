// universe_b: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 MS_UNIVERSE_B (docs\research\s114\MS_UNIVERSE_B.md): the WWE Universe roster / superstar / team / rivalry pages.
namespace mouse_universe_b {
namespace mr = wwe2k14::mouse_mixin_page_rules;

// The Universe list helper L (sub_8289AD50 / sub_8289AD70): L+0 the row inside the window, L+4 the window's top, L+8 the window size,
// L+12 the item count, L+16 wrap. The list pages' post-moves step it one item per UP / DOWN. kL = L's offset from the filled object
// (the mixin, page + 28). Answers: cursor = top + row, count = L+12, shown = the window (or fewer items), target = top + pointed row.
template <uint32_t kL>
struct List {
  static int Word(mr::Reader rd, uint32_t obj, uint32_t off) { return static_cast<int32_t>(rd(obj + kL + off)); }
  static int Cursor(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) { return col ? 0 : Word(rd, obj, 4) + Word(rd, obj, 0); }
  static int Count(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) { return col ? 0 : Word(rd, obj, 12); }
  static int Shown(mr::Reader rd, const mr::Rule&, uint32_t obj, bool col) {
    if (col) return 0;
    const int window = Word(rd, obj, 8), count = Word(rd, obj, 12);
    return window < count ? window : count;
  }
  static int Target(mr::Reader rd, const mr::Rule&, uint32_t obj, int col, int row, bool col_axis) {
    return col_axis ? col : Word(rd, obj, 4) + row;
  }
};
// CUSTOMIZE superstar list: L = page + 804 (sub_828C9818, post-move sub_828CAE10).
inline constexpr mr::Adapter kRosterListAdapter{.cursor = &List<776>::Cursor, .count = &List<776>::Count,
                                                .shown = &List<776>::Shown, .target = &List<776>::Target};
// Superstar roster: L = page + 3796 (sub_828E34E8, post-move sub_828E2C98).
inline constexpr mr::Adapter kSuperstarRosterAdapter{.cursor = &List<3768>::Cursor, .count = &List<3768>::Count,
                                                     .shown = &List<3768>::Shown, .target = &List<3768>::Target};
// Rivalries grid: L = page + 15492 (sub_828CC820, post-move sub_828CC5C0). Visible slot s draws the element in the first word of
// the 112-byte entry 0x83627BA8 + 112 s (sub_828CC230), read live.
inline int RivalrySlotElement(mr::Reader rd, const mr::Rule&, uint32_t, int col, int row) {
  return col == 0 && row >= 0 && row < 4 ? static_cast<int32_t>(rd(0x83627BA8u + 112u * static_cast<uint32_t>(row))) : -1;
}
inline constexpr mr::Adapter kRivalryGridAdapter{.cursor = &List<15464>::Cursor, .count = &List<15464>::Count,
                                                 .shown = &List<15464>::Shown, .target = &List<15464>::Target,
                                                 .element = &RivalrySlotElement};

// Rivalry list: row k draws through the 40-byte entry 0x83627B30 + 40 k (sub_828CB830 -> sub_828BE280); its first word is the
// row's element, read live.
inline int RivalryRowElement(mr::Reader rd, const mr::Rule&, uint32_t, int col, int row) {
  return col == 0 && row >= 0 && row < 3 ? static_cast<int32_t>(rd(0x83627B30u + 40u * static_cast<uint32_t>(row))) : -1;
}
inline constexpr mr::Adapter kRivalryListAdapter{.element = &RivalryRowElement};

// The team entrance panel's rows (sub_828F2D00's 20-byte row table at 0x820452C4: each row's first element).
inline constexpr int kTeamEntranceRows[3] = {1461, 1470, 1456};
inline int TeamEntranceElement(mr::Reader, const mr::Rule&, uint32_t, int col, int row) {
  return col == 0 && row >= 0 && row < 3 ? kTeamEntranceRows[row] : -1;
}
inline constexpr mr::Adapter kTeamEntranceAdapter{.element = &TeamEntranceElement};

// S114 UNIVBC2 (docs\research\s114\UNIVBC2.md). The CUSTOMIZE list's second class (page vt 0x82041F40): L = page + 276 (ctor
// sub_828CA758, post-move sub_828CABD8).
inline constexpr mr::Adapter kRosterListBAdapter{.cursor = &List<248>::Cursor, .count = &List<248>::Count,
                                                 .shown = &List<248>::Shown, .target = &List<248>::Target};
// ADD SUPERSTAR (page vt 0x82043B08): mode 0 (page + 2292 == 0) is a four-row menu whose cursor page + 2296 the post-move
// sub_828E1328 steps mod 4, drawn as these elements (sub_828E1928); mode 1 is the list L = page + 2300 (sub_828E0420).
inline constexpr int kAddMenuRows[4] = {1229, 1231, 1232, 1233};
inline int AddMenuElement(mr::Reader, const mr::Rule&, uint32_t, int col, int row) {
  return col == 0 && row >= 0 && row < 4 ? kAddMenuRows[row] : -1;
}
inline constexpr mr::Adapter kAddMenuAdapter{.element = &AddMenuElement};
inline constexpr mr::Adapter kAddListAdapter{.cursor = &List<2272>::Cursor, .count = &List<2272>::Count,
                                             .shown = &List<2272>::Shown, .target = &List<2272>::Target};
// The superstar SETTINGS page (page vt 0x82045228, ctor sub_828F2470): its row page + 48 (mixin + 20, 7 rows) moves only by the
// page's own table 0x820450E0 (the mixin's slot 37 sub_828F1DA8: row k's 16 bytes = its UP / DOWN / LEFT / RIGHT targets): UP / DOWN
// cycle rows 0-1-2-4-5-6, row 3 sits beside row 2 (LEFT / RIGHT from 2; from 3 UP is 1, DOWN 4). The core walks every row through
// that table (Adapter::nav, S114 NAVTABLE: in DirMask's order up / right / down / left the words are 0 / 3 / 1 / 2); row 5's LEFT /
// RIGHT keep the row (they toggle its flag), so a walk never presses them. Row k's plate (child 0 of the row's layout group, the
// draw sub_828F0EA0's entry 0x83627E08 + 24 k).
inline constexpr uint32_t kSettingsPageVt = 0x82045228, kSettingsMixin = 28, kSettingsRow = 48, kSettingsNav = 0x820450E0;
inline constexpr int kSettingsRows = 7;
inline constexpr int kSettingsPlates[7] = {6, 115, 196, 211, 223, 254, 262};
inline int SettingsElement(mr::Reader, const mr::Rule&, uint32_t, int col, int row) {
  return col == 0 && row >= 0 && row < 7 ? kSettingsPlates[row] : -1;
}
inline constexpr mr::Adapter kSettingsAdapter{.element = &SettingsElement,
                                              .nav = &mr::NavTable<kSettingsNav, kSettingsRows, 0, 3, 1, 2>};
}  // namespace mouse_universe_b
