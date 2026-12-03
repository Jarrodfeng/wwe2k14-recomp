#pragma once
// wwe2k14 - S113 LOGOSLOTS-A (docs\research\s113\LOGOSLOTS_A.md): the Create-a-Logo file's rules at any slot count, pure (no rex header,
// no hook, no cvar, no static), so tools\tests\logo_slots_file_test.cpp proves them on the host. The glue is src\logo_slots_file.h: with
// the run's count at 20 every hook there runs the game's own function; at 100 they run these, which do what the game's functions do over n
// slots instead of the 20 baked into them:
//   NewBlob      = sub_833D0978 (the new-file init)
//   SumSlots     = sub_833D0D10 (the Paint Tool's slot sums, date stamp of a changed slot, the trailing word)
//   CheckBlob    = sub_833D11A0 (the Paint Tool's file check)
//   StoreAllSums = sub_8341A528 (the picker / boot check's sums and trailing word)
//   PadFile: a file of m slots (the stock 20) read into an n-slot buffer is made the n-slot blob the game would hold (each new slot as the
//            new-file init makes it) in memory only; the file grows on disk when the game next saves it (or by our launchers, backup first).
// Bytes are the guest's (big-endian), addressed by host pointers.
#include <cstdint>
#include <cstring>

namespace wwe2k14::logo_slots_file {

inline constexpr uint32_t kMagic = 0x02A78E9A;  // blob word 0
inline constexpr uint32_t kVersion = 7;         // blob word 1, and each slot's creation header word (slot +8)
inline constexpr uint32_t kStockSlots = 20;     // the console's count (every file the stock game writes)
inline constexpr uint32_t kSlotBytes = 0x50468;
inline constexpr uint32_t kHeaderBytes = 8;
inline constexpr uint32_t kSumAt = 0x50464;   // a slot's stored sum
inline constexpr uint32_t kDateAt = 0x5045C;  // a slot's date: year (u16), month, day, hour, minute, second, weekday (Sunday = 1)

inline constexpr uint32_t SlotOffset(uint32_t i) { return kHeaderBytes + i * kSlotBytes; }
inline constexpr uint32_t TrailerOffset(uint32_t n) { return kHeaderBytes + n * kSlotBytes; }
inline constexpr uint32_t BlobBytes(uint32_t n) { return TrailerOffset(n) + 4; }
// (The holder's changed words: src\logo_slots.h HolderDirty, the one formula families A and B share.)

static_assert(BlobBytes(kStockSlots) == 0x64582C, "the stock blob (sub_833D0978 +0x14)");
static_assert(TrailerOffset(kStockSlots) == 0x645828, "the stock trailer (sub_833D0D10 +0x480)");

inline uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline uint32_t Be16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
inline uint32_t Le32(const uint8_t* p) { return uint32_t(p[3]) << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0]; }
inline void Put32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
inline void Put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }

// A slot's sum as sub_833D0D10 / sub_8341A528 add it (the same rule as src\launcher\logo_write.h LogoSlotSum, proved there against the
// game's own files): words +0x00..+0x2C and +0x38..+0x44, bytes +0x30..+0x37 sign-extended, the ARGB words, the TGA header fields, the
// palette words, the index bytes, the date. The stored sum (+0x50464) is not in it.
inline uint32_t SlotSum(const uint8_t* s) {
  uint32_t t = 0;
  for (uint32_t o = 0x00; o <= 0x2C; o += 4) t += Be32(s + o);
  for (uint32_t o = 0x38; o <= 0x44; o += 4) t += Be32(s + o);
  for (uint32_t o = 0x30; o < 0x38; ++o) t += uint32_t(int32_t(int8_t(s[o])));
  for (uint32_t o = 0x48; o < 0x40048; o += 4) t += Be32(s + o);
  const uint8_t* g = s + 0x40048;
  for (const uint32_t o : {0u, 1u, 2u, 7u, 16u, 17u}) t += g[o];
  for (const uint32_t o : {3u, 5u, 8u, 10u, 12u, 14u, 18u}) t += Be16(g + o);
  for (uint32_t o = 0x4005C; o < 0x4045C; o += 4) t += Be32(s + o);
  for (uint32_t o = 0x4045C; o < kDateAt; ++o) t += s[o];
  t += Be16(s + kDateAt);
  for (uint32_t o = kDateAt + 2; o < kSumAt; ++o) t += s[o];
  return t;
}

// The trailing word over n slots: the two header words plus every slot's sum from its bytes (used or free).
inline uint32_t Total(const uint8_t* blob, uint32_t n) {
  uint32_t t = Be32(blob) + Be32(blob + 4);
  for (uint32_t i = 0; i < n; ++i) t += SlotSum(blob + SlotOffset(i));
  return t;
}

struct Date {
  uint32_t year = 0;
  uint8_t month = 0, day = 0, hour = 0, minute = 0, second = 0, weekday = 0;  // weekday: Sunday = 1 (the game's +1 of the time fields)
};

inline void StampDate(uint8_t* s, const Date& d) {
  Put16(s + kDateAt, d.year);
  s[kDateAt + 2] = d.month, s[kDateAt + 3] = d.day, s[kDateAt + 4] = d.hour;
  s[kDateAt + 5] = d.minute, s[kDateAt + 6] = d.second, s[kDateAt + 7] = d.weekday;
}

// sub_833D0D10 over n slots. `write` (its r4): each slot whose changed word (dirty[i], big-endian) is set gets the date and its sum
// stored, then the trailing word is stored. Returns the total (the trailing word's value). dirty is read only when write is set.
inline uint32_t SumSlots(uint8_t* blob, uint32_t n, const uint8_t* dirty, bool write, const Date& now) {
  uint32_t total = Be32(blob) + Be32(blob + 4);
  for (uint32_t i = 0; i < n; ++i) {
    uint8_t* s = blob + SlotOffset(i);
    const bool stamp = write && dirty != nullptr && Be32(dirty + 4 * i) != 0;
    if (stamp) StampDate(s, now);
    const uint32_t sum = SlotSum(s);
    if (stamp) Put32(s + kSumAt, sum);
    total += sum;
  }
  if (write) Put32(blob + TrailerOffset(n), total);
  return total;
}

// sub_833D11A0 over n slots: the header words and the trailing word equal to the recomputed total.
inline bool CheckBlob(const uint8_t* blob, uint32_t n) {
  if (Be32(blob) != kMagic || Be32(blob + 4) != kVersion) return false;
  return Total(blob, n) == Be32(blob + TrailerOffset(n));
}

// sub_8341A528 over n slots: every slot's sum stored, the trailing word = the header words + the stored sums. Returns the trailing word.
inline uint32_t StoreAllSums(uint8_t* blob, uint32_t n) {
  uint32_t total = Be32(blob) + Be32(blob + 4);
  for (uint32_t i = 0; i < n; ++i) {
    uint8_t* s = blob + SlotOffset(i);
    Put32(s + kSumAt, SlotSum(s));
    total += Be32(s + kSumAt);
  }
  Put32(blob + TrailerOffset(n), total);
  return total;
}

// A slot as the game's new-file init leaves it (sub_833D0978 after its clear: sub_827D9FF8 on slot +8 zeroes 56 bytes and sets byte +40,
// then word 7 at slot +8): all zero but the creation header word 7 and byte +0x30 = 1. No date, no stored sum.
inline void FreshSlot(uint8_t* s) {
  std::memset(s, 0, kSlotBytes);
  Put32(s + 8, kVersion);
  s[0x30] = 1;
}

// sub_833D0978 over n slots: the blob cleared, the header words, every slot fresh. (No trailing word: the game's save sums it.)
inline void NewBlob(uint8_t* blob, uint32_t n) {
  std::memset(blob, 0, BlobBytes(n));
  Put32(blob, kMagic);
  Put32(blob + 4, kVersion);
  for (uint32_t i = 0; i < n; ++i) FreshSlot(blob + SlotOffset(i));
}

// A file of m slots (20 <= m < n; known by the size the read inflated: the save read's first block x 4, the boot reader's total) read into
// an n-slot buffer becomes the n-slot blob: slots m..n-1 fresh (slot m's first word, its used word, held the old trailing word: Create a
// Superstar would load a junk logo from it), then the n-slot trailing word: the total when the old trailing word matched the m slots,
// else the total + 1, so a file the game calls damaged is still called damaged (sub_833D11A0). Returns whether the old file passed its
// own check.
inline bool PadFile(uint8_t* blob, uint32_t m, uint32_t n) {
  const bool good = Be32(blob) == kMagic && Be32(blob + 4) == kVersion && Be32(blob + TrailerOffset(m)) == Total(blob, m);
  for (uint32_t i = m; i < n; ++i) FreshSlot(blob + SlotOffset(i));
  const uint32_t total = Total(blob, n);
  Put32(blob + TrailerOffset(n), good ? total : total + 1);
  return good;
}

// The slots a pad added are marked CHANGED in the Paint Tool's holder (the dirty words at the holder + logo_slots::HolderDirty(n), one
// big-endian word a slot), as the game's fresh-file path marks every slot of a new file (sub_833AFC90: sub_833D0C10(holder, i, 1) for
// each slot), so the game's own next save (sub_833D0D10 with r4) dates and sums each of them exactly as for a new file. Words 0..m-1 are
// left as they are.
inline void MarkAdded(uint8_t* dirty, uint32_t m, uint32_t n) {
  for (uint32_t i = m; i < n; ++i) Put32(dirty + 4 * i, 1);
}

// Which logo buffers the read task padded, and from how many slots, until the Paint Tool's check (sub_833D11A0, whose one caller is the
// Paint Tool's load and whose r3 is its holder, the read's destination) takes the record. A read into a buffer forgets its old record
// first, so a record never outlives the next read into the same address (the picker's or Create a Superstar's buffers are padded too but
// never checked by sub_833D11A0: their records are dropped by the next read there, or replaced).
struct PadRecords {
  uint32_t dest[8] = {}, from[8] = {};
  void Forget(uint32_t d) {
    for (size_t i = 0; i < 8; ++i)
      if (dest[i] == d) dest[i] = 0, from[i] = 0;
  }
  void Note(uint32_t d, uint32_t m) {
    Forget(d);
    for (size_t i = 0; i < 8; ++i)
      if (dest[i] == 0) {
        dest[i] = d, from[i] = m;
        return;
      }
    dest[0] = d, from[0] = m;  // full (eight padded buffers never checked): the oldest slot is reused
  }
  uint32_t Take(uint32_t d) {
    for (size_t i = 0; i < 8; ++i)
      if (dest[i] == d && d != 0) {
        const uint32_t m = from[i];
        dest[i] = 0, from[i] = 0;
        return m;
      }
    return 0;
  }
};

}  // namespace wwe2k14::logo_slots_file
