// wwe2k14 - S112 GAPSEATS (docs\research\s112\GAPSEATS.md): an imported character in one of the game's unused "gap" roster ids
// (src\importer\gap_seats.h), beside the 397..499 seats.
//
// The game takes a roster id as a character only when two static tables name it, and the 165 gap ids are in neither:
//   * the load flag (u8[500] at 0x835DE760, read only by sub_822C0AD0): the chEtc row reader (sub_8342B740), the profile readers (sub_827F2DC8,
//     sub_827F2FA8) and the record getters (sub_82A2EE10 / sub_82A2EF38 / sub_82A2EFD0) skip an id without it;
//   * the valid-id list (u16[235] at 0x82006A00, read only by sub_822C0B18): its position is the "compact index" of the save's per-character
//     counters, -1 for a gap id, which sends the three stat functions (sub_827D7F78 / 7FF8 / 8078) to index 99 (created superstar 99's pair)
//     and the two crowd-sign offset functions (sub_8290BF80 / sub_8290BF18) to the raw id (another character's block; past the 336-block area
//     for ids 336 and up).
// For a gap id the frame offers as a seat this file answers: loaded (1); compact index 235 + its rank among the gaps (235..399, gap_seats.h
// kCompactBase: inside the 400-byte array, refused by the counters' and the stat pairs' own bounds but for the first gap); and the crowd-sign
// block 335 (gap_seats.h kSharedSignBlock: the one block no id reaches; every gap seat shares it, so nothing is read or written past the area).
// (S112 SIGNKEYS) The game still commits a Threads sign to this block, so the mapping stays; the pictures themselves are kept under the occupant's
// key (src\sign_store.h) and every read of an occupant of ours is answered from his key (his picture, else a blank: a gap seat's block is never adopted),
// so the sharing reaches nobody.
// Keyed on the frame's seat lines alone (seats::g_roster, published by superstars::Load before the game runs), as the 397..499 seats are loaded
// by the game whether anybody sits there or not. An id the frame does not offer runs the original.
// (S112 GAPSEATS review) The image's own list is checked against gap_seats.h once, by superstars::Load (ImageDiffers below, through
// superstars::g_gap_check): when they differ the gap seats leave the frame before anything reads it (seats::DropGapSeats: 397..499 only, a
// character on a gap seat held), so a gap id is a seat here only when the game's list is the one this file answers for.
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "importer/gap_seats.h"
#include "seats.h"

REX_EXTERN(__imp__sub_822C0AD0);
REX_EXTERN(__imp__sub_822C0B18);
REX_EXTERN(__imp__sub_8290BF18);
REX_EXTERN(__imp__sub_8290BF80);

namespace wwe2k14::seat_gaps {

namespace gs = importer::gap_seats;

constexpr uint32_t kValidList = 0x82006A00;  // u16[235], sorted (sub_822C0B18's loop: 235 entries from here)
constexpr int kValidCount = 235;
constexpr uint32_t kSignBytes = 2176;        // one crowd-sign picture (sub_8290BF80: ((block x 4) + n) x 2176)
constexpr uint32_t kSignPayload = 1790648;   // sub_8290BF18 = sub_8290BF80's offset + this (the save manager's buffer)

struct Table {
  std::array<int16_t, 500> compact{};  // id -> the compact index answered; -1 = not a gap seat of the frame
  int seats = 0;
};
// Built at the first ask (the game runs after superstars::Load published the roster; read-only afterwards).
inline const Table& Seats() {
  static const Table t = [] {
    Table r;
    r.compact.fill(-1);
    if (seats::g_roster.loaded)
      for (const seats::FrameSeat& s : seats::g_roster.frame.seats)
        if (const int k = gs::Rank(s.seat); k >= 0 && gs::kCompactBase + k < gs::kCompactCap) r.compact[size_t(s.seat)] = int16_t(gs::kCompactBase + k), ++r.seats;
    return r;
  }();
  return t;
}

// superstars::g_gap_check (set in Wwe2k14App::OnPostSetup, after the XEX image is loaded, before dlc::Install runs superstars::Load): "" when the
// image's valid-id list is the one gap_seats.h knows (gs::ValidListDiffers), else why not. Read once, from the loaded image.
inline std::string ImageDiffers() {
  std::vector<int> ids;
  uint8_t* base = REX_KERNEL_MEMORY()->virtual_membase();
  if (base && seats::Readable(kValidList, 2u * kValidCount))
    for (int i = 0; i < kValidCount; ++i) ids.push_back(int(seats::Be16(seats::P(base, kValidList + 2u * uint32_t(i)))));
  std::string why = gs::ValidListDiffers(ids);
  if (why.empty()) REXLOG_INFO("[wwe2k14][gapseats] the game's valid-id list agrees with the gap list: the frame's gap seats are answered (loaded, compact 235+)");
  return why;
}

// The compact index for `id` when it is a gap seat of the frame, else -1.
inline int CompactOf(uint32_t id_word) {
  const int32_t id = int32_t(id_word);
  if (id < 0 || id >= 500) return -1;
  return Seats().compact[size_t(id)];
}

// The crowd-sign offset of picture `n` of the shared block (sub_8290BF80's arithmetic, 32-bit).
inline uint32_t SignOffset(uint32_t n) { return (uint32_t(gs::kSharedSignBlock) * 4u + n) * kSignBytes; }

inline std::atomic<bool> g_said_flag{false}, g_said_compact{false}, g_said_sign{false};
inline void SayOnce(std::atomic<bool>& said, const char* what, uint32_t id, int64_t answer) {
  if (!said.exchange(true)) REXLOG_INFO("[wwe2k14][gapseats] {}: gap seat {} answered {} (first of the run)", what, id, answer);
}

}  // namespace wwe2k14::seat_gaps

// SKIP-ORIGINAL: a gap seat of the frame answers "loaded" (1); every other id runs the original (the table 0x835DE760)
REX_HOOK_RAW(sub_822C0AD0) {
  if (wwe2k14::seat_gaps::CompactOf(ctx.r3.u32) >= 0) {
    wwe2k14::seat_gaps::SayOnce(wwe2k14::seat_gaps::g_said_flag, "load flag (sub_822C0AD0)", ctx.r3.u32, 1);
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_822C0AD0(ctx, base);
}

// SKIP-ORIGINAL: a gap seat of the frame answers its compact index (235 + its rank); every other id runs the original (the list 0x82006A00)
REX_HOOK_RAW(sub_822C0B18) {
  if (const int c = wwe2k14::seat_gaps::CompactOf(ctx.r3.u32); c >= 0) {
    wwe2k14::seat_gaps::SayOnce(wwe2k14::seat_gaps::g_said_compact, "compact index (sub_822C0B18)", ctx.r3.u32, c);
    ctx.r3.u64 = uint64_t(c);
    return;
  }
  __imp__sub_822C0B18(ctx, base);
}

// SKIP-ORIGINAL: a gap seat's crowd-sign picture r5 is in the shared block 335 (the file offset); every other id (r4) runs the original
REX_HOOK_RAW(sub_8290BF80) {
  if (wwe2k14::seat_gaps::CompactOf(ctx.r4.u32) >= 0) {
    ctx.r3.u64 = wwe2k14::seat_gaps::SignOffset(ctx.r5.u32);
    wwe2k14::seat_gaps::SayOnce(wwe2k14::seat_gaps::g_said_sign, "crowd-sign offset (sub_8290BF80)", ctx.r4.u32, int64_t(ctx.r3.u64));
    return;
  }
  __imp__sub_8290BF80(ctx, base);
}

// SKIP-ORIGINAL: the same in the save manager's buffer (+ 1790648); every other id runs the original
REX_HOOK_RAW(sub_8290BF18) {
  if (wwe2k14::seat_gaps::CompactOf(ctx.r4.u32) >= 0) {
    ctx.r3.u64 = wwe2k14::seat_gaps::SignOffset(ctx.r5.u32) + wwe2k14::seat_gaps::kSignPayload;
    wwe2k14::seat_gaps::SayOnce(wwe2k14::seat_gaps::g_said_sign, "crowd-sign offset (sub_8290BF18)", ctx.r4.u32, int64_t(ctx.r3.u64));
    return;
  }
  __imp__sub_8290BF18(ctx, base);
}
