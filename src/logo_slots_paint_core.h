// wwe2k14 - S113 LOGOSLOTS-B (docs\research\s113\LOGOSLOTS_B.md): the pure rules of the Create-a-Logo Paint Tool and its slot grid at
// more than 20 slots (the game side: src\logo_slots_paint.h; the switch: src\logo_slots.h). No hook, no guest memory here, and no cvar
// read (src\logo_slots.h only declares its two): the host unit tools\tests\logo_slots_paint_test.cpp builds this file with the rex stubs.
//
// What the game fixes at 20 in this family, and how each is laid out for N slots:
//   - the blob holder (sub_833B0650 allocates 0x695CE4 bytes, sub_833D1228 builds it): the blob of N slots, then ONE working slot
//     (sub_833D0BB0: +0x64582C), then N dirty words (sub_833D0C10: word 0x1A5725 = byte 0x695C94). Re-laid: HolderWorking / HolderDirty.
//   - the grid object (class 0x821BCBF8, sub_833AF170 allocates 392 bytes, ctor sub_833CF878): its changed-slot table of one word a slot
//     at +312 is the object's last field, so the object is allocated 312 + 4 N bytes and the table stays in place (GridBytes).
//   - in-object 20-entry tables that other fields follow: the save object's thumbnail words at +112 (+192 follows), the paint page's
//     two highlight tables at +15924 / +16004 (+16004 / +16084 follow). Slots 20..N-1 of those live in a SideTable keyed by the object.
//   - the page count (2) and the grid's page step at an edge ((page + 1) mod 2): StepPage over the page count.
#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>

#include "logo_slots.h"  // HolderDirty: the one holder formula, shared with family A (sub_833D0D10's hook, src\logo_slots_file.h)

namespace wwe2k14::logo_slots::paint {

inline constexpr uint32_t kConsole = 20;      // the console's slot count (logo_slots::kConsoleSlots; checked in logo_slots_paint.h)
inline constexpr uint32_t kMax = 100;         // the largest count (logo_slots::kMaxSlots)
inline constexpr uint32_t kSlot = 0x50468;    // one slot (sub_833D0CD0's stride)
inline constexpr uint32_t kHeader = 8;        // the blob's two header words
static_assert(kMax % kConsole == 0, "the holder build inits records 20 at a time (sub_822DF628)");

// The blob holder: the blob (header, N slots, the trailer word), the working slot, N dirty words.
inline constexpr uint32_t HolderWorking(uint32_t n) { return kHeader + n * kSlot + 4; }
using wwe2k14::logo_slots::HolderDirty;  // = HolderWorking(n) + kSlot (asserted below)
static_assert(HolderDirty(kMax) == HolderWorking(kMax) + kSlot && HolderDirty(kConsole) == HolderWorking(kConsole) + kSlot,
              "the dirty words follow the working slot");
inline constexpr uint32_t HolderBytes(uint32_t n) { return HolderDirty(n) + 4 * n; }
static_assert(HolderWorking(kConsole) == 0x64582C, "sub_833D0BB0 (the working slot)");
static_assert(HolderDirty(kConsole) == 0x695C94, "sub_833D0C10 (dirty word 0 = word 0x1A5725)");
static_assert(HolderBytes(kConsole) == 0x695CE4, "sub_833B0650 +0x1C0 (the holder's size)");
// The working slot's fields sub_833D1228 sets: width / height words, and the 18-byte TGA header (all 0 but +2 = 2, +16 = 32).
inline constexpr uint32_t kWorkWidth = 0x40, kWorkHeight = 0x44, kWorkTga = 0x40048, kTgaBytes = 18;
inline constexpr uint8_t kTgaType = 2, kTgaBits = 32;  // header +2 and +16
inline constexpr uint32_t kTgaTypeAt = 2, kTgaBitsAt = 16;

// The grid object (class 0x821BCBF8): fields up to +308, then the changed-slot table (one word a slot).
inline constexpr uint32_t kGridMarks = 312, kGridSave = 304, kGridPage = 308, kGridStep = 276;
inline constexpr uint32_t GridBytes(uint32_t n) { return kGridMarks + 4 * n; }
static_assert(GridBytes(kConsole) == 392, "sub_833AF170 +0x64 (the grid's size)");

// sub_82C2F5A8 takes 16-byte units (sub_833B0650 asks 0x695CF for 0x695CE4 bytes, sub_833AF170 25 for 392).
inline constexpr uint32_t Units(uint32_t bytes) { return (bytes + 15) / 16; }
static_assert(Units(0x695CE4) == 0x695CF && Units(392) == 25, "the units the game asks");

// The Paint Tool save object (vtable 0x821BA4F0).
inline constexpr uint32_t kSaveState = 28, kSaveHolder = 108, kSaveThumbs = 112;
// A thumbnail object (64 bytes, sub_822FF270): +20 non-zero = still loading (sub_833B08D8 state 38), +24 zero = not ready (sub_833AF478).
inline constexpr uint32_t kThumbBusy = 20, kThumbReady = 24, kThumbBytes = 64, kThumbDefault = 128;
// The paint page (vtable 0x821BA200).
inline constexpr uint32_t kPagePerPage = 15904, kPagePages = 15908, kPagePage = 15912, kPageCursor = 15916;
inline constexpr uint32_t kPageMarksA = 15924, kPageMarksB = 16004;
// The grid's page step (sub_833D08A0) reads these from its this (the grid's +28 subobject).
inline constexpr uint32_t kStepRow = 20, kStepRows = 24, kStepCol = 36, kStepCols = 40, kStepPage = 252, kStepPrevCol = 256,
                          kStepPageObj = 280;

// sub_833D08A0's edge test: the column wrapped from 0 to the last (-1, a page back) or from the last to 0 (+1); else 0.
inline int EdgeDir(int32_t prev_col, int32_t col, int32_t cols) {
  if (prev_col == 0 && col == cols - 1) return -1;
  if (prev_col == cols - 1 && col == 0) return 1;
  return 0;
}

// The page after a step of dir over `pages` pages, round both ways. The game's own rule, (page + 1) mod 2, is this one at 2 pages.
inline int32_t StepPage(int32_t page, int dir, int32_t pages) {
  if (pages <= 0) return page;
  const int32_t p = (page + dir) % pages;
  return p < 0 ? p + pages : p;
}

// A slot the game's 20-entry tables cannot hold: kConsole <= slot < n.
inline bool InSide(uint32_t slot, uint32_t n) { return slot >= kConsole && slot < n; }

// Slots kConsole..kMax-1 of a per-object 20-entry table, keyed by the object's guest address. Entries start at 0 (Reset at the
// object's construction, as the game clears its own 20).
class SideTable {
 public:
  using Row = std::array<uint32_t, kMax - kConsole>;
  uint32_t Get(uint32_t owner, uint32_t slot) const {
    if (slot < kConsole || slot >= kMax) return 0;
    const auto it = rows_.find(owner);
    return it == rows_.end() ? 0 : it->second[slot - kConsole];
  }
  void Set(uint32_t owner, uint32_t slot, uint32_t v) {
    if (slot < kConsole || slot >= kMax) return;
    rows_[owner][slot - kConsole] = v;
  }
  void Reset(uint32_t owner) { rows_[owner].fill(0); }
  // The row (all 0 when there is none) and the owner forgotten: the object's end.
  Row Take(uint32_t owner) {
    Row r{};
    const auto it = rows_.find(owner);
    if (it != rows_.end()) r = it->second, rows_.erase(it);
    return r;
  }
  size_t Owners() const { return rows_.size(); }

 private:
  std::unordered_map<uint32_t, Row> rows_;
};

}  // namespace wwe2k14::logo_slots::paint
