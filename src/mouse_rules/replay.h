// replay: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
// S114 MS_REPLAY (docs\research\s114\MS_REPLAY.md): the highlight-reel / replay pages' facts.
namespace wwe2k14::mouse_replay {
// MY WWE > REPLAY's main page (ctor sub_82292D08, mixin +28): row +48, 3 rows (sub_82292928); option k's label is element 8 + k of the
// page layout +396 (= the layout manager's word +36, base ctor sub_82298FB0), greyed by availability (sub_82291C58).
inline constexpr uint32_t kMainVtable = 0x82004910, kMainLayout = 396;
inline constexpr int32_t kMainFirst = 8;
// The reel / picture slot lists on the unit-307 base (sub_8229F6B8 keeps the row-list widget at page +452; sub_8229F3D0 sets 10 rows
// per page, the column is the page): row k is element 57 + k of the widget's layout W+16 (sub_8292BB10 highlights k = W+104 = row +48).
inline constexpr uint32_t kSlotsVtable = 0x820058F0, kSaveVtable = 0x820053E8, kReelVtable = 0x82005C48;
inline constexpr uint32_t kSlotsWidget = 452, kWidgetLayout = 16;
inline constexpr int32_t kSlotsFirst = 57, kSlotsPerPage = 10;
// The post-match bonus tally (ctor sub_829B4BF8, mixin +28): A (mixin slot 22 sub_829B4D40) continues.
inline constexpr uint32_t kBonusVtable = 0x82053BC0;
inline constexpr uint32_t kMixinOff = 28;
}  // namespace wwe2k14::mouse_replay
#pragma once
