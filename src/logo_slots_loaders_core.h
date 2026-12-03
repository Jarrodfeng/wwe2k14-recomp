// wwe2k14 - S113 LOGOSLOTS-E (docs\research\s113\LOGOSLOTS_E.md): the pure part of the other logo loaders' slot count (no rex, no
// guest memory): the object layouts the hooks in src\logo_slots_loaders.h read, the "k-th used logo" rule the game's two slot maps
// (sub_833332F0 Create a Championship, sub_8337F788 Create an Arena) apply, and the arena logo strip's five positions (sub_833806D0).
// Host unit: tools\tests\logo_slots_loaders_test.cpp.
#pragma once

#include <cstdint>

namespace wwe2k14::logo_slots::loaders {

inline constexpr uint32_t kNone = 0xFFFFFFFFu;  // the maps' answer when no slot is used (their table is memset to -1)

// One loader task's words (byte offsets in the object). The game keeps 20 TGA-copy words at `tga` and 20 texture words at `tex`
// with other fields right after (the Championship's +224 flag, the Arena's +2768 flag); with more slots those tables move to one
// side block of guest memory per object: N TGA-copy words, then N texture words.
struct Loader {
  uint32_t mgr;        // the save manager (34632 bytes, sub_8290C4E0)
  uint32_t blob;       // the whole-file buffer
  uint32_t state;      // the loader's step 0..9
  uint32_t heap;       // the heap the whole step runs in
  uint32_t slot_heap;  // the heap each used slot's copies are made in
  uint32_t count;      // used slots counted by the walk
  uint32_t flag;       // 1 when every texture is filled
  uint32_t tga;        // the in-object 20-word TGA-copy table
  uint32_t tex;        // the in-object 20-word texture table
};
// Create a Championship's logo task (vtable 0x821B3A4C; ctor sub_83333A68, dtor sub_83333420, update sub_83333558).
inline constexpr Loader kTitle{44, 48, 52, 60, 56, 36, 224, 64, 144};
// Create an Arena's page (vtable 0x821B8250; ctor sub_83380428, dtor sub_833802B0, update sub_83380F60).
inline constexpr Loader kArena{2588, 2592, 2596, 2604, 2600, 2580, 2768, 2608, 2688};

// The loader steps a hook takes over (the rest run as the game's): 2 frees and makes the buffers, 6 walks the slots, 7 waits on the
// textures (sub_83333558 / sub_83380F60: the bdzf chain from +0x50; state s goes to the s-th target).
inline constexpr uint32_t kStepBuffers = 2, kStepWalk = 6, kStepWait = 7;

// Offsets in one slot (slot = blob + 8 + i * 0x50468; the used word at +0).
inline constexpr uint32_t kSlotTgaWidth = 0x40054;  // u16: 128 -> a 128x128 texture, else 256x256
inline constexpr uint32_t kSlotTgaCopy = 0x40048;   // the colour-mapped TGA copied whole (kTgaCopyBytes)
inline constexpr uint32_t kSlotPalette = 0x4005C;   // sub_822FF180's two sources
inline constexpr uint32_t kSlotIndices = 0x4045C;
inline constexpr uint32_t kTgaCopyBytes = 0x10414;
inline constexpr uint32_t kTextureObjectBytes = 64;
inline constexpr uint32_t kSaveManagerBytes = 34632;

// The arena page's words read by its logo strip and readers.
inline constexpr uint32_t kArenaMode = 2576;     // 26 = the CUSTOM LOGO list
inline constexpr uint32_t kArenaModeLogos = 26;
inline constexpr uint32_t kArenaCursor = 156;    // the chosen list position
inline constexpr uint32_t kArenaListCount = 160;  // positions in the list (the walk's count, copied at step 8)
inline constexpr uint32_t kArenaFirstIsOne = 148;
inline constexpr uint32_t kArenaNoSkip = 2772;
inline constexpr uint32_t kArenaUi = 36;
inline constexpr uint32_t kArenaInObjectTexIndex = 672;  // sub_833806D0 +0x2DC: [page + 4 (k + 672)] = the in-object texture word k
inline constexpr uint32_t kArenaStripReturn = 0x833809A4;  // the return address of sub_833806D0's one sub_8337F788 call

// The list class (vtable 0x8203CFD4, 128 bytes; ctor sub_8289D4B8, dtor body sub_8289CC90, update sub_8289D1A0).
inline constexpr uint32_t kListState = 24, kListMgr = 28, kListHeap = 36, kListBlob = 40, kListFreeing = 124;
inline constexpr uint32_t kListStepRead = 3, kListStepWalk = 5, kListStepWait = 6;
// Its readers by slot number (the in-object words, bound 20): sub_8289C358 (k) asks the list of the owner [0x83929488] (its +34160);
// sub_8289B130 (list, k) has-texture; sub_8289B158 (out, list, k) the texture pair, else the list's +16 / +20 words.
inline constexpr uint32_t kListOwnerGlobal = 0x83929488, kListOwnerList = 34160, kListFallback = 16;
// sub_8289B158 +0x1C..+0x60: slot k is shown from its texture word when k is below the slot count, the list is idle (0) or done (7) and
// the word is set (sub_8289B130 / sub_8289C358: the bound and the word only).
inline bool ListSlotShown(uint32_t k, uint32_t slots, uint32_t state, uint32_t tex) {
  return k < slots && (state == 7 || state == 0) && tex != 0;
}

// The fourth loader's holder (12 bytes: save manager, blob, 0): sub_83415720 keeps it at +96, sub_83416CB0 at +92 (and copies it to +88).
inline constexpr uint32_t kHolderAt15720 = 96, kHolderAt16CB0 = 92, kHolderCopy16CB0 = 88;
inline constexpr uint32_t kHolderUsers15720 = 32, kHolderUserPairs15720 = 7;  // sub_83415720 +0x12C: 7 pairs of words from +32

// The game's slot map, any slot count: position k (0-based) among the used slots in slot order, wrapping when k passes the
// number used; kNone when none is used. used(i) says whether slot i has a texture (the maps read the texture table).
template <class Used>
inline uint32_t UsedAt(uint32_t slots, Used used, uint32_t k) {
  uint32_t c = 0;
  for (uint32_t i = 0; i < slots; ++i) c += used(i) ? 1u : 0u;
  if (c == 0) return kNone;
  uint32_t want = k % c;
  for (uint32_t i = 0; i < slots; ++i) {
    if (!used(i)) continue;
    if (want == 0) return i;
    --want;
  }
  return kNone;
}

// The arena strip's five list positions around the cursor (sub_833806D0 +0x64..+0x1C0), as the game computes them; skip(k) is
// sub_822A1688's answer for position k (asked only when `adjust`, for the second and fourth position).
template <class Skip>
inline void StripPositions(int32_t cursor, int32_t count, bool first_is_one, bool adjust, Skip skip, int32_t out[5]) {
  const int32_t one = first_is_one ? 1 : 0;
  for (int32_t p = 0; p < 5; ++p) {
    int32_t v = cursor - 2 + p;
    if (first_is_one && v >= 0) v += one;
    if (count == 1) v = 0;
    else if (v < 0) v += count;
    else if (v >= count) v = v - count + one;
    out[p] = v;
  }
  if (!adjust) return;
  int32_t r = out[1];
  if (skip(r)) {
    do {
      --r;
      if (r < 0) r = count - 1;
    } while (skip(r));
    out[1] = r;
  }
  r = out[3];
  if (skip(r)) {
    do {
      ++r;
      if (r >= count) r = one;
    } while (skip(r));
    out[3] = r;
  }
}

// The strip's five image names' numbers ("thum_dummy%02d" at 0x821B5C78; sub_833806D0 +0x70..+0xA4) and the second
// position's extra image (index 20, "Point_dummy" at 0x821B81D8).
inline constexpr int32_t kStripNameNumber[5] = {7, 1, 2, 3, 9};
inline constexpr uint32_t kStripNameFormat = 0x821B5C78, kStripPointName = 0x821B81D8, kStripPointIndex = 20;

// sub_833806D0 +0x2B8..+0x2C4: the game sets a position's logo only for list positions below 20 (its 20-word table) and below the
// count; the hook sets the positions the game left blank.
inline bool StripNeedsUs(int32_t v, uint32_t count, uint32_t console_slots) {
  return uint32_t(v) >= console_slots && uint32_t(v) < count;
}

// The index sub_833806D0 is given for slot s so that its own read [page + 4 (index + 672)] lands on the side block's texture word s
// (all arithmetic mod 2^32, as the game's add / rlwinm).
inline uint32_t StripIndexFor(uint32_t page, uint32_t side, uint32_t slots, uint32_t s) {
  const uint32_t word = side + 4u * slots + 4u * s;
  return ((word - page) >> 2) - kArenaInObjectTexIndex;
}

// The units allocator's count for a byte size (sub_83415720: 12 -> 1, 0x64582C -> 0x64583, 34632 -> 2165).
inline constexpr uint32_t Units(uint32_t bytes) { return (bytes + 15u) / 16u; }

}  // namespace wwe2k14::logo_slots::loaders
