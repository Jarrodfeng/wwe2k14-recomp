// wwe2k14 - S113 LOGOSLOTS family D (docs\research\s113\LOGOSLOTS_D.md): Create a Superstar's logo loader with more than 20 logos.
// The pure part (no rex): where each loaded logo's entries live and how a fresh file buffer's slots are made, over a byte view of guest
// memory (big-endian words). The hooks that use it are src\logo_slots_cas.h; the unit is tools\tests\logo_slots_cas_test.cpp.
//
// The loader object (vtable 0x82007308; made by sub_822DF378 in a 0x1457A0-byte block, sub_822D2C78) keeps, per LOADED logo k (the order
// the slots are met, not the slot number), seven things in 20-entry tables laid end to end up to the object's last byte: the kind word
// (1 = 256 texture, 2 = 128 texture), the 256 and 128 texture objects, the TGA copy (0x10414 bytes), the slot number, the slot sum and
// the 56-byte creation header. Entries 0..19 stay where the game keeps them; entries 20.. live in one side block per object (made with
// the object, freed with it), so the object and every reader that the game compiled for 20 keep their layout.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace wwe2k14::logo_slots_cas {

// The object's fields (sub_822DF718, sub_822DFB20).
inline constexpr uint32_t kState = 16, kManager = 20, kBlob = 24, kLoaded = 28;
inline constexpr uint32_t kObjectBytes = 0x1457A0;  // sub_822D2C78 +0x484 / +0x6C8

// The in-object tables (sub_822DF718 +0x24C ((k+8)<<2), +0x23C ((k+48)<<2), +0x260 ((k+28)<<2), +0x298 (k*0x10414+272), +0x284
// ((k+332968)<<2), +0x2B4 ((k+332988)<<2), +0x2C8 (k*56+1332032)).
inline constexpr uint32_t kInObject = 20;
inline constexpr uint32_t kTypeAt = 32, kTex256At = 112, kTex128At = 192, kTgaAt = 272, kTgaBytes = 0x10414, kSlotAt = 1331872,
                          kSumAt = 1331952, kHeaderAt = 1332032, kHeaderBytes = 56;
static_assert(kTypeAt + 4 * kInObject == kTex256At && kTex256At + 4 * kInObject == kTex128At && kTex128At + 4 * kInObject == kTgaAt &&
                  kTgaAt + kTgaBytes * kInObject == kSlotAt && kSlotAt + 4 * kInObject == kSumAt && kSumAt + 4 * kInObject == kHeaderAt &&
                  kHeaderAt + kHeaderBytes * kInObject == kObjectBytes,
              "the seven 20-entry tables lie end to end and fill the object to its last byte");

// One side entry (loaded logo 21 and on): the TGA copy first (16-aligned), the header, then the five words.
inline constexpr uint32_t kSideTga = 0, kSideHeader = kTgaBytes, kSideType = kSideHeader + kHeaderBytes, kSideTex256 = kSideType + 4,
                          kSideTex128 = kSideType + 8, kSideSlot = kSideType + 12, kSideSum = kSideType + 16,
                          kSideStride = kSideType + 20;
static_assert(kSideStride % 16 == 0, "every side entry starts 16-aligned");

// The file buffer: 8 header bytes, then slots of 0x50468 (sub_833D0CD0). What the loader reads of slot s, from p = blob + s * kSlotBytes
// (sub_822DF718 +0x20C .. +0x2C8): +8 the used word, +16 the 56-byte creation header, +262224 the TGA copy (header, palette at +262244,
// index plane at +263268), +262236 its width (u16), +328812 the slot sum.
inline constexpr uint32_t kSlotBytes = 0x50468;
inline constexpr uint32_t kUsedAt = 8, kHeaderFrom = 16, kTgaFrom = 262224, kWidthAt = 262236, kPaletteAt = 262244, kIndexAt = 263268,
                          kSumFrom = 328812;

struct Entry {
  uint32_t type, tex256, tex128, slot, sum, header, tga;  // guest addresses
};
inline Entry InObjectEntry(uint32_t obj, uint32_t k) {
  return {obj + kTypeAt + 4 * k, obj + kTex256At + 4 * k, obj + kTex128At + 4 * k, obj + kSlotAt + 4 * k,
          obj + kSumAt + 4 * k,  obj + kHeaderAt + kHeaderBytes * k, obj + kTgaAt + kTgaBytes * k};
}
inline Entry SideEntry(uint32_t side, uint32_t k) {  // k >= kInObject
  const uint32_t e = side + (k - kInObject) * kSideStride;
  return {e + kSideType, e + kSideTex256, e + kSideTex128, e + kSideSlot, e + kSideSum, e + kSideHeader, e + kSideTga};
}
inline uint32_t SideBytes(uint32_t count) { return count > kInObject ? (count - kInObject) * kSideStride : 0; }

// Big-endian stores into HOST bytes (this file never maps a guest address: the hooks in logo_slots_cas.h hand it the host pointer of a
// block they got through rex::memory::GuestPtr, and the unit a plain buffer).
inline void PutBe32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
inline void PutBe16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }

// The TGA header every entry starts with (sub_822DF378 +0xB8..+0xE4: type 2, 32 bits a pixel, the rest 0); `tga` = the copy's host bytes.
inline void InitTgaHeader(uint8_t* tga) {
  static constexpr uint8_t kHeader[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 32, 0};
  std::memcpy(tga, kHeader, sizeof kHeader);
}

// sub_822DF628 over `slots` slots of the buffer whose host bytes start at `blob`: per slot, width and height 0 (+72 / +76 from the blob =
// slot +0x40 / +0x44) and the TGA copy's header defaults (type 2, 32 bits a pixel). The game's loop is the same stores at r11 = blob -
// 66567 + s * 0x50468 (+66643 ... +328808).
inline void InitBlobSlots(uint8_t* blob, uint32_t slots) {
  for (uint32_t s = 0; s < slots; ++s) {
    uint8_t* p = blob + size_t(s) * kSlotBytes;
    PutBe32(p + 76, 0), PutBe32(p + 72, 0);
    p[262224] = 0, p[262225] = 0, p[262226] = 2;
    PutBe16(p + 262227, 0), PutBe16(p + 262229, 0);
    p[262231] = 0;
    PutBe16(p + 262232, 0), PutBe16(p + 262234, 0), PutBe16(p + 262236, 0), PutBe16(p + 262238, 0);
    p[262240] = 32, p[262241] = 0;
  }
}

// How many loaded logos come from slots below `below` (the slots are met in order, so they are the first ones). `slot_of(k)` reads
// entry k's slot word.
template <typename SlotOf>
uint32_t LoadedBelow(uint32_t loaded, uint32_t below, SlotOf slot_of) {
  uint32_t k = 0;
  while (k < loaded && slot_of(k) < below) ++k;
  return k;
}

}  // namespace wwe2k14::logo_slots_cas
