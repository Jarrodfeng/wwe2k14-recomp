// wwe2k14 - S113 LOGOSLOTS-C (docs\research\s113\LOGOSLOTS_C.md): the pure part of src\logo_slots_picker.h (no rex, no hook), so a host
// unit (tools\tests\logo_slots_picker_test.cpp) checks it. The logo picker class (vtable 0x82050C50, ctor sub_8299E930) sits on a generic
// save-slot picker base (vtable 0x82054440, ctor sub_829B8FA0) whose per-row tables hold 230 entries; the logo class itself bakes 20 into
// its item count (sub_8299C3D0), three slot walks and one 20-entry table of 70-byte row names at +38368 (sub_8299E8A0), followed by its
// own fields at +39768. Everything here is sized from wwe2k14::logo_slots (logo_slots.h): a higher fixed count is a constant change there.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "logo_slots.h"

namespace wwe2k14::logo_slots::picker {

inline constexpr uint32_t kVtable = 0x82050C50u;   // the logo picker class (sub_8299E930 stores it)
inline constexpr uint32_t kOffWork = 260;          // the working slot (one slot + a 70-byte name), sub_8299DFA8 / sub_8299E488
inline constexpr uint32_t kOffBlob = 264;          // the whole file's buffer, [0x839294F4]+4 (sub_8294E360)
inline constexpr uint32_t kOffSave = 276;          // the save-manager request object (sub_8290C4E0)
inline constexpr uint32_t kOffCount = 34908;       // the item count: 20 from sub_8299C3D0; pages = count / 10 (sub_829B81A0)
inline constexpr uint32_t kOffListKey = 34960;     // the 120-entry pointer list's empty key (sub_8299E488)
inline constexpr uint32_t kOffList = 34964;
inline constexpr uint32_t kListLen = 120;
inline constexpr uint32_t kOffUsed = 35924;        // per row: the slot's used word (sub_8299DCF0); 920 bytes cleared by sub_829B8FA0
inline constexpr uint32_t kOffStamp = 36844;       // per row: sub_8341A278 of the slot (sub_8299DD28); 920 bytes cleared by sub_829B8FA0
inline constexpr uint32_t kBaseRows = 230;         // the base's row tables (920 / 4; sub_8299C318 / sub_8299C370 walk 230)
inline constexpr uint32_t kOffSelA = 37836, kOffSelB = 37840;  // the selected slot = [+37840] + [+37836] (slot 11, sub_8299BB80)
inline constexpr uint32_t kOffNames = 38368;       // 20 row names of 70 bytes (sub_8299E8A0), then the class's fields at +39768
inline constexpr uint32_t kNameBytes = 70;
inline constexpr uint32_t kMgrWord = 0x839294F4u;  // the save-data buffer manager: +4 the logo buffer, +1420 "make a new file" flag
inline constexpr uint32_t kMgrNewFile = 1420;
inline constexpr uint32_t kBlobMagic = 0x02A78E9Au, kBlobVersion = 7;
inline constexpr uint32_t kConsoleBlob = 0x64582Cu;  // the size the game asks (BlobBytes(20))
inline constexpr uint32_t kSideNames = kMaxSlots - kConsoleSlots;  // the names past the class's own 20, kept beside it

// The highest count this class can take: the base's row tables (230) and whole pages (count / 10 drops a partial page).
inline constexpr uint32_t kPickerMaxSlots = kBaseRows / kPerPage * kPerPage;
static_assert(kMaxSlots <= kPickerMaxSlots, "the base's 230-row tables bound the picker's count");
static_assert(kMaxSlots % kPerPage == 0, "the page count is count / 10: a partial last page would not show");
static_assert(kNameBytes * kConsoleSlots == 1400, "sub_8299E8A0 clears 1400 bytes");

// The save-data manager's buffer (sub_8294E360, r4 bytes) for a run of n slots. The logo picker reads and writes its +264 buffer as a
// whole n-slot file, and two sizes reach it: 0x64582C (the logo screens sub_82968558 / sub_8296CB88) and 0xD00000 (13,631,488 = 41 slots:
// the second save-data controller's ctor sub_8296B8C8 and its state sub_8296A4D0; its picker state sub_8296B378 builds the logo picker
// on that buffer with no allocation of its own). A request that holds a console file but not n slots is raised to BlobBytes(n); any other
// (and every request at n = 20) is the game's.
inline constexpr uint32_t BufferBytes(uint32_t asked, uint32_t n) {
  return asked >= kConsoleBlob && asked < BlobBytes(n) ? BlobBytes(n) : asked;
}

// The stem of the class's row names: sub_8299E8A0 writes "%s %02d" (0x82050D38) with the text 21600 and the 1-based slot, bounded to
// 70 bytes. Row 0's text ends " 01"; the stem is what precedes it (the whole text when it does not end so, e.g. a cut-off one).
inline std::string NameStem(const char* row0, size_t bytes) {
  const size_t n = strnlen(row0, bytes);
  std::string s(row0, n);
  if (s.size() >= 3 && s.compare(s.size() - 3, 3, " 01") == 0) s.resize(s.size() - 3);
  return s;
}

// Row `slot` (0-based) as the game makes it: "%s %02d", at most 69 characters and the NUL, zero-padded to 70 bytes.
inline void MakeName(const std::string& stem, uint32_t slot, char out[kNameBytes]) {
  std::memset(out, 0, kNameBytes);
  std::snprintf(out, kNameBytes, "%s %02u", stem.c_str(), unsigned(slot + 1));
}

}  // namespace wwe2k14::logo_slots::picker
