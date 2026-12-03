// matchsetup: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 MS_MATCHSETUP_B review: the Tournament setup screen's cells (docs\research\s114\MS_MATCHSETUP_B.md). Rows 0..4 are the value
// texts 988 + k (the TOUL layout's answer column, centred at x 884: never inside a row label 982 + k, which starts at x 186), row 5 is
// the Accept label 987. A value row's label is no cell: the game's A on rows 0..4 accepts and leaves the whole setup (the page's slot 6
// sub_828AB7B0), so a click there must never be the plain click (walk + A); a click on the value text selects the row (S114 ARROWS).
namespace wwe2k14::mouse_mixin_page_rules::matchsetup {
inline int TournamentSetupElement(Reader, const Rule&, uint32_t, int col, int row) {
  return col != 0 || row < 0 || row > 5 ? -1 : row < 5 ? 988 + row : 987;
}
inline constexpr Adapter kTournamentSetup{.element = &TournamentSetupElement};

// S114 MATCHSETUPREST: the Match Up picture panel (page 0x820397C0, mixin +44; unit 9731). In state 2 (page +372 = mixin +328) its
// enable check sub_828714E8 turns on LEFT / RIGHT only and its post-move sub_828713F0 moves the entry grid (sub_82871250) and shows
// that entry's picture (sub_82871350). The draw sub_82872A88 hides elements 22 / 23 / 24 of [[0x839294B4] + 64] (+144 = 1) and shows
// one (+144 = 0); the three share one box. The cell is the shown picture; the panel draws no arrows, so a click on it is one RIGHT
// (the panel has no cursor to select first: mouse_mixin_page_rules.h StepsWhenSelected).
constexpr uint32_t kMatchUpVt = 0x820397C0, kMatchUpState = 372, kMatchUpLayoutHolder = 0x839294B4, kMatchUpLayout = 64;
constexpr uint32_t kElHidden = 144;  // an element's hide word (the draw's +144 stores)
constexpr int32_t kMatchUpPicture = 22;
inline int MatchUpPictureElement(Reader rd, const Rule&, uint32_t, int col, int row) {
  if (col != 0 || row != 0) return -1;
  const uint32_t M = rd(kMatchUpLayoutHolder), X = M ? rd(M + kMatchUpLayout) : 0, arr = X ? rd(X + kLayElems) : 0;
  if (!arr || (rd(X + kLayById) && rd(X + kLayRemap)) || int32_t(rd(X + kLayElemCount)) < kMatchUpPicture + 3) return kMatchUpPicture;
  for (int32_t n = kMatchUpPicture; n < kMatchUpPicture + 3; ++n)
    if (rd(arr + kLayElemStride * uint32_t(n) + kElHidden) == 0) return n;
  return kMatchUpPicture;
}
inline constexpr Adapter kMatchUp{.element = &MatchUpPictureElement};
}  // namespace wwe2k14::mouse_mixin_page_rules::matchsetup

// S114 SELECTPICK: the superstar select screen's option pop-ups (their parts, the rows' adapters).
#include "matchsetup_popup.h"
