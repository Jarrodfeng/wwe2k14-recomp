// wwe2k14 - GBF-6, a GAME BUG FIX (docs\GAME_BUG_FIXES.md; default, no toggle; Jarrod 2026-12-04: "Go for A"): this file departs
// from the original game on purpose. After the game's own stop of a music manager (sub_82ACCA50, the stop-all sub_82ACCC20), when the
// manager's XMP player still holds the USER PLAYLIST singleton 0x8392982C while the XMP music is idle and no live 9998 track of that
// manager still needs it, the game's own release sub_82AF66F0 runs. The game releases only from a stop that finds the music still
// playing, so a USER PLAYLIST that ended by itself (ours play one song: the jukebox's custom menu tracks, its PLAY preview, a wrestler's
// song; on the 360 a Dashboard playlist that ran out) left the word held, and every other player's USER PLAYLIST track then failed
// (the four managers: +68 menu, +72 / +76 / +80 entrances and the jukebox preview; the Create-an-Entrance editor's sub-player). The
// editor's sub-player needs no hook: its own stop step (sub_8334B4B0, the sub_82AF67B8 stop then sub_82AF66F0) and its destructor
// (sub_8334B420, when it holds the word) release it whatever the music does. The rule is src\music_singleton_core.h (host proof tools\music\music_singleton_test.cpp); the finding is
// docs\research\s112\JUKEPLAY.md (Review, R1).
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <atomic>
#include <cstdint>
#include <vector>

#include "guest_read.h"
#include "music_singleton_core.h"

REX_EXTERN(__imp__sub_82ACCA50);  // the music manager's track stop (manager, mode)
REX_EXTERN(__imp__sub_82ACCC20);  // the music manager's stop-all (manager, mode)
REX_EXTERN(sub_82AF6B90);         // the XMP player's state code (player, out): vtable 0x82060EC8 slot 15
REX_EXTERN(sub_82AF66F0);         // the XMP singleton's release (clears 0x8392982C)

namespace wwe2k14::music_singleton {

inline constexpr uint32_t kSingleton = 0x8392982C;
inline constexpr uint32_t kXmpPlayerVtable = 0x82060EC8;  // sub_82AF6D18
// Manager words: +8 the track list (its +4 = the first node; node +0 next, +8 the track), +32 the XMP player (sub_82ACC890 +104).
// Track words: +288 / +292 the id pair (0 / 9998 = USER PLAYLIST), +384 non-zero = done.
inline constexpr uint32_t kMgrList = 8, kMgrPlayer = 32;
inline constexpr uint32_t kTrackKind = 288, kTrackId = 292, kTrackDone = 384;
inline constexpr int kMaxTracks = 64;

inline uint32_t Rd(uint8_t* base, uint32_t a) {
  if (a < 0x1000 || (a & 3) || !GuestWordReadableFast(a)) return 0;
  const uint8_t* p = rex::memory::GuestPtr(base, a);
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

inline uint32_t Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t a0, uint32_t a1 = 0) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = a0, ctx.r4.u64 = a1;
  ctx.lr = 0;
  fn(ctx, base);
  const uint32_t r = ctx.r3.u32;
  ctx = saved;
  return r;
}

// After the game's stop of manager `mgr` (game thread).
inline void AfterStop(PPCContext& ctx, uint8_t* base, uint32_t mgr) {
  const uint32_t player = Rd(base, mgr + kMgrPlayer);
  const uint32_t holder = Rd(base, kSingleton);
  if (!player || Rd(base, player) != kXmpPlayerVtable || holder != player) return;
  std::vector<TrackView> tracks;
  uint32_t node = Rd(base, Rd(base, mgr + kMgrList) + 4);
  for (int i = 0; node && i < kMaxTracks; ++i, node = Rd(base, node)) {
    const uint32_t t = Rd(base, node + 8);
    if (!t) continue;
    tracks.push_back({Rd(base, t + kTrackDone) == 0, Rd(base, t + kTrackKind) == 0 && Rd(base, t + kTrackId) == kUserPlaylistId});
  }
  static const uint32_t out = REX_KERNEL_MEMORY()->SystemHeapAlloc(4u);  // the state code's out word (guest)
  if (!out || !GuestWordReadableFast(out)) return;
  if (Call(ctx, base, sub_82AF6B90, player, out) != 0) return;  // the status could not be read: left as the game leaves it
  const uint32_t code = Rd(base, out);
  if (!NeedsRelease(holder, player, code, tracks)) return;
  Call(ctx, base, sub_82AF66F0, player);
  static std::atomic<int> n{0};
  if (n.fetch_add(1) < 8) {
    REXLOG_INFO("[wwe2k14][music_singleton] USER PLAYLIST player {:08X} of manager {:08X} released after its music ended (GBF-6)", player,
                mgr);
  }
}

}  // namespace wwe2k14::music_singleton

// GBF-6 (the top of this file): after the game's own track stop, the release the game skips when the music already ended.
REX_HOOK_RAW(sub_82ACCA50) {
  const uint32_t mgr = ctx.r3.u32;
  __imp__sub_82ACCA50(ctx, base);
  const uint64_t r3 = ctx.r3.u64;
  wwe2k14::music_singleton::AfterStop(ctx, base, mgr);
  ctx.r3.u64 = r3;
}

// GBF-6: the same after the game's stop-all.
REX_HOOK_RAW(sub_82ACCC20) {
  const uint32_t mgr = ctx.r3.u32;
  __imp__sub_82ACCC20(ctx, base);
  const uint64_t r3 = ctx.r3.u64;
  wwe2k14::music_singleton::AfterStop(ctx, base, mgr);
  ctx.r3.u64 = r3;
}
