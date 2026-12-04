// wwe2k14 - S112 JUKEPLAY: the menu music plays the custom tracks ticked on OPTIONS > MUSIC JUKEBOX > CUSTOM MUSIC, the parts with
// no game in them. Pure C++ (no hook, no guest memory, no cvar): tools\music\jukebox_play_test.cpp proves it on the host. The glue is
// src\jukebox_play.h; the finding is docs\research\s112\JUKEPLAY.md.
//
// How the game's menu music walks its jukebox (all [C], read in the listings):
//   - The playlist build sub_82ACD320(manager, block) copies the 232-byte jukebox block to manager+52, puts every index 0..150 whose
//     flag byte is 0 (ON) into the list at manager+376 (count +980, room for 151), shuffles it, and keeps the playing song.
//   - The manager's tick picks list[+284] (sub_82ACD5D8): index 150 with a non-zero playlist name at block+152 becomes music id 9998
//     with those 80 bytes attached; the track's prepare step hands the 80 bytes to the XMP playlist lookup (sub_82ACDAC8 ->
//     sub_82AF6730 -> sub_82AF6538, our "found" hook) and its start asks XMP Play (our src\user_playlist.h hook plays the file).
//   - A 9998 track has no 90 s countdown: it ends when the XMP status says not playing; then the tick picks the next entry.
// So one index-150 entry carrying OUR name (the marker below) makes the menus play one of our tracks with the game's own machinery.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace wwe2k14::jukebox_play {

inline constexpr size_t kBlockSize = 232;    // the jukebox block (sub_82ACD320 copies 232 bytes)
inline constexpr size_t kCustomIndex = 150;  // the custom-soundtrack entry of the 151 flags (sub_827D84C0: index >= 150)
inline constexpr size_t kNameOffset = 152;   // its 80-byte playlist name (sub_827D8578 = block + 152)
inline constexpr size_t kNameSize = 80;
inline constexpr uint32_t kMusicId = 9998;   // the music id of an index-150 pick (sub_82ACD5D8 +D8)

// Our playlist name: big-endian UTF-16 (the game tests its first u16 non-zero, sub_827D8780). Two private-use characters no Dashboard
// playlist name begins with, then the slot: 0 = a random ON custom track (the menu playlist), k + 1 = row k of the CUSTOM MUSIC tab
// (the PLAY preview of that row).
inline constexpr uint16_t kMark0 = 0xE04A, kMark1 = 0xE042;
inline constexpr uint32_t kSlotRandom = 0;

inline std::array<uint8_t, kNameSize> MarkerName(uint32_t slot) {
  std::array<uint8_t, kNameSize> n{};
  n[0] = uint8_t(kMark0 >> 8), n[1] = uint8_t(kMark0);
  n[2] = uint8_t(kMark1 >> 8), n[3] = uint8_t(kMark1);
  const uint16_t s = uint16_t(slot > 0xFFFE ? 0xFFFE : slot);
  n[4] = uint8_t(s >> 8), n[5] = uint8_t(s);
  return n;
}

// The slot a playlist name carries, -1 when it is not ours.
inline int ParseMarker(const uint8_t* name) {
  if (!name) return -1;
  const uint16_t a = uint16_t(name[0] << 8 | name[1]), b = uint16_t(name[2] << 8 | name[3]);
  if (a != kMark0 || b != kMark1) return -1;
  return int(uint16_t(name[4] << 8 | name[5]));
}

// The block the build reads when custom tracks are ON: the player's own block with index 150 ON and our name (the random slot), so the
// game's own build puts exactly one index-150 entry in the shuffle and keeps a playing custom track like any kept song.
inline void PrepareBlock(uint8_t* block) {
  block[kCustomIndex] = 0;
  const auto n = MarkerName(kSlotRandom);
  for (size_t i = 0; i < kNameSize; ++i) block[kNameOffset + i] = n[i];
}

// The weight. The game's list holds `stock` stock entries and our ONE index-150 entry, walked in a shuffled cycle. Each pick of a stock
// entry is turned into a custom pick with this chance, so over the walk custom tracks play n / (stock + n) of the time: each ON custom
// track as often as each ON stock song. (Per cycle: 1 + stock * q custom picks of stock + 1; q = (n - 1) / (stock + n) gives
// (1 + stock * q) / (stock + 1) = n / (stock + n).) One custom track needs no extra chance: its one entry already weighs one song.
inline double SubstituteChance(size_t stock, size_t n) {
  if (n < 2 || stock == 0) return 0.0;
  return double(n - 1) / double(stock + n);
}

// Which ON custom track plays (n of them): r is any random number. Never the last one again when another exists (`last` = its index,
// npos = none).
inline size_t PickTrack(size_t n, size_t last, uint64_t r) {
  if (n == 0) return size_t(-1);
  if (n == 1) return 0;
  if (last >= n) return size_t(r % n);
  size_t i = size_t(r % (n - 1));
  return i >= last ? i + 1 : i;
}

}  // namespace wwe2k14::jukebox_play
