// story_d: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
// S114 MS_STORY_D (docs\research\s114\MS_STORY_D.md): Create-a-Story match editing part 2 and the scene editors. Every page is a story
// object O (story base ctor sub_82A1AA28): its input mixin at O + 28 (row O + 48 of O + 52, column O + 64 of O + 68), its layout
// X = [O + 280], and its draw (task slot 31) records the highlighted cell's element in O + 312 (sub_82A1B948 slot 0). The adapters
// below answer "the element of cell (col, row)" for the classes whose elements are found at run time; -1 = no element (no box, no
// guess).
#pragma once

#include <cstdint>

#include "story_groups.h"  // S114 STORYREST: the Moment / expression / 12290 pages' adapters (story_d.inc)

namespace wwe2k14::mouse_rules_story_d {

namespace mr = ::wwe2k14::mouse_mixin_page_rules;

// Page (story object) offsets.
constexpr uint32_t kLayout = 280, kRow = 48, kRows = 52, kCol = 64, kRecorded = 312;
// The YXMLBIN layout words (the same numbers as mouse_story.h core::kLay*): elements, group table, counts, id / remap flags.
constexpr uint32_t kLayElems = 8, kLayGroups = 12, kLayElemCount = 24, kLayGroupCount = 28, kLayById = 40, kLayRemap = 48;
constexpr uint32_t kElemStride = 192, kGroupStride = 16;

// The 12269 Moment match setup and the 12291 expression picker are group-form rows (S114 STORYREST): their record / group is read
// from the page by src\mouse_rules\story_groups.h (kMoment / kExpression), not the recorded row minus the cursor.

// The 12322 commentary-trigger list (sub_82A928F0 +1DC..+2BC): row k = element [O + 428] + k for k < [O + 416], none while
// [O + 428] is -1.
constexpr uint32_t kTriggerBase = 428, kTriggerPerPage = 416;
inline int TriggerListElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  if (!page || row < 0) return -1;
  const int32_t base = int32_t(rd(page + kTriggerBase));
  if (base == -1 || row >= int32_t(rd(page + kTriggerPerPage))) return -1;
  return int(base + row);
}
inline constexpr mr::Adapter kTriggerList{.element = &TriggerListElement};

// The 12322 three-trigger editor (sub_82A96C18 / sub_82A95D50): 10 rows = 3 triggers x 3 lines + ACCEPT. Row k < 9 is line k % 3 of
// trigger k / 3: element [O + 2268 + 100 (k / 3) + 8 (k % 3)] (sub_82A95D50 +908..+950 records it in slot 4); the last row
// ([O + 52] - 1) = element 2239 (sub_82A96C18 +1A4).
constexpr uint32_t kSlotLines = 2268, kSlotStride = 100, kLineStride = 8;
constexpr int kSlotAccept = 2239, kSlotLineRows = 9;
inline int TriggerSlotElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  if (!page || row < 0) return -1;
  if (row == int(int32_t(rd(page + kRows))) - 1) return kSlotAccept;
  if (row >= kSlotLineRows) return -1;
  const int32_t e = int32_t(rd(page + kSlotLines + kSlotStride * uint32_t(row / 3) + kLineStride * uint32_t(row % 3)));
  return e >= 0 ? int(e) : -1;
}
inline constexpr mr::Adapter kTriggerSlots{.element = &TriggerSlotElement};

// The 12350 "CAST %d" screen (sub_82A9AD40): rows 0..5 drawn by sub_82A9A808, which records [O + 460 + 68 k] for the cursor row
// (+3D4..+3E4); the last row ([O + 52] - 1) records [O + 848] (+B0..+BC).
constexpr uint32_t kCastRows = 460, kCastStride = 68, kCastLast = 848;
constexpr int kCastListed = 6;
inline int CastElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  if (!page || row < 0) return -1;
  int32_t e = -1;
  if (row == int(int32_t(rd(page + kRows))) - 1)
    e = int32_t(rd(page + kCastLast));
  else if (row < kCastListed)
    e = int32_t(rd(page + kCastRows + kCastStride * uint32_t(row)));
  return e >= 0 ? int(e) : -1;
}
inline constexpr mr::Adapter kCast{.element = &CastElement};

// The 12355 speaker / cast slot panel (sub_82A9C600): a 2 x 7 grid, cell k = 7 row + col (k < 14) at O + 7192 + 24 k ({group, kind,
// ...}; kind 0 = empty, not drawn); its draws (sub_82A9B370 / sub_82A9BB78 / sub_82A9C130) record child 0 of the cell's group
// (sub_82A1BAC8 slot 0: (group child pointer - element 0) / 192; the group lookup sub_823BEA00 = [X + 12] + 16 g, g < [X + 28]).
constexpr uint32_t kSpeakerCells = 7192, kSpeakerStride = 24, kSpeakerKind = 4;
constexpr int kSpeakerCols = 7, kSpeakerCount = 14;
inline int SpeakerElement(mr::Reader rd, const mr::Rule&, uint32_t page, int col, int row) {
  if (!page || col < 0 || row < 0 || col >= kSpeakerCols) return -1;
  const int k = kSpeakerCols * row + col;
  if (k >= kSpeakerCount) return -1;
  const uint32_t cell = page + kSpeakerCells + kSpeakerStride * uint32_t(k);
  if (!rd(cell + kSpeakerKind)) return -1;
  const int32_t g = int32_t(rd(cell));
  const uint32_t X = rd(page + kLayout);
  if (!X || (rd(X + kLayById) && rd(X + kLayRemap))) return -1;
  const uint32_t groups = rd(X + kLayGroups), elems = rd(X + kLayElems);
  if (!groups || !elems || g < 0 || g >= int32_t(rd(X + kLayGroupCount))) return -1;
  const uint32_t child = rd(groups + kGroupStride * uint32_t(g) + 4);
  if (child < elems || (child - elems) % kElemStride) return -1;
  const uint32_t i = (child - elems) / kElemStride;
  return i < rd(X + kLayElemCount) ? int(i) : -1;
}
inline constexpr mr::Adapter kSpeaker{.element = &SpeakerElement};

}  // namespace wwe2k14::mouse_rules_story_d
