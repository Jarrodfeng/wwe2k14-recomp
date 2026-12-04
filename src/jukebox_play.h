// wwe2k14 - S112 JUKEPLAY: the custom tracks ticked on OPTIONS > MUSIC JUKEBOX > CUSTOM MUSIC play in the game's menus like ticked
// stock songs, and PLAY on that tab previews them (Jarrod, 2026-12-04: custom tracks ticked on the CUSTOM MUSIC tab play in the menus
// like ticked stock tracks). The decisions with no game in them are src\jukebox_play_core.h; the finding is
// docs\research\s112\JUKEPLAY.md. The tab itself is src\jukebox_custom.h (S112 JUKEBOX).
//
// The game's own USER PLAYLIST path does the playing (it is how the 360 played a Dashboard playlist in the menus):
//   - BUILD  sub_82ACD320 (the menu playlist from the jukebox block): while custom tracks are ON it reads OUR copy of the block, the
//            player's own flags with index 150 ON and our marker as its playlist name. The game's build then shuffles one index-150
//            entry among the stock songs and keeps a playing custom track like any kept song. The save's block is never written.
//   - PICK   sub_82ACD5D8: with n custom tracks ON, a stock entry is picked as index 150 with the chance SubstituteChance, so each ON
//            custom track plays as often as each ON stock song (one custom track: its one entry already weighs one song).
//   - PLAY   the 9998 track's playlist lookup carries our marker (src\user_playlist.h sub_82AF6538 hook -> NoteLookup); the Play that
//            follows plays ONE custom track (TakeFile: a random ON one, not the last again) on the USER PLAYLIST machine, single mode:
//            its end makes the XMP status idle and the game picks the next entry. The game's own track stop (a match, a mode, the
//            jukebox's preview) stops it through the XMP Stop hook, as before (S112 MODVICTORY's XMP calls stay ours).
//   - PREVIEW PLAY on our tab starts the game's own preview (the page's +8 / +600 states): sub_82936768 is told our row is playable
//            and the track it builds (sub_824F78F8) becomes a 9998 track whose name carries the row: the same 9998 path plays it.
//   - CHANGE a tick on our tab rebuilds the menu playlist from the saved block (sub_824F7080, the game's own rebuild call).
// Mods off, --wwe2k14_music_slots=false or --wwe2k14_user_playlist=false: every hook runs the original only.
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

#include "guest_read.h"
#include "jukebox_custom.h"
#include "jukebox_play_core.h"
#include "mods.h"
#include "user_playlist.h"

REX_EXTERN(__imp__sub_82ACD320);  // the menu playlist build (manager, jukebox block)
REX_EXTERN(__imp__sub_82ACD5D8);  // the menu playlist pick (manager, out track)
REX_EXTERN(__imp__sub_82936768);  // the jukebox's "can this song be previewed" (controller, index): 0 for an index >= 151
REX_EXTERN(__imp__sub_824F78F8);  // play one track on a music manager (manager index, track, ...): the jukebox preview's start
REX_EXTERN(sub_824F7080);          // (block): the game's rebuild of the menu playlist (audio manager +68 -> sub_82ACD320)

namespace wwe2k14::jukebox_play {

// The saved jukebox block: sub_827D9440 (the constant 0x83891878) + sub_827D8AA0 (+600904), what boot, profile load and the save
// manager pass to sub_824F7080.
inline constexpr uint32_t kProfileBlock = 0x83891878u + 600904u;
// Music manager words (sub_82ACD320 / sub_82ACD5D8 / sub_82ACC5D0): the block copy, the list, its count, the next position.
inline constexpr uint32_t kMgrBlock = 52, kMgrList = 376, kMgrCount = 980, kMgrNext = 284;
inline constexpr uint32_t kListRoom = 151;

inline std::atomic<size_t> g_build_n{0};   // custom tracks ON at the last build (0 = the game's build exactly)
inline std::atomic<int> g_pending{-1};     // the slot of the last playlist lookup that carried our name, -1 = none
inline std::atomic<int> g_preview_go{-1};  // the CUSTOM MUSIC row whose preview the page is starting (sub_82936768 -> sub_824F78F8)
inline std::string g_last_key;             // the custom track played last (under jukebox_custom::g_mutex)
inline uint32_t g_scratch = 0;             // our 232-byte copy of the block the build reads (guest heap, made once, game thread)

inline std::mt19937_64& Rng() {
  static std::mt19937_64 r{std::random_device{}()};
  return r;
}

// Custom tracks can be played: the tab's switch (mods + custom music) and the USER PLAYLIST player that plays them.
inline bool Serving() { return jukebox_custom::Active() && user_playlist::Enabled(); }

inline bool ReadBytes(uint8_t* base, uint32_t a, uint8_t* out, size_t n) {
  if (a < 0x1000 || !n || !GuestWordReadableFast(a & ~3u) || !GuestWordReadableFast((a + uint32_t(n) - 1) & ~3u)) return false;
  std::memcpy(out, rex::memory::GuestPtr(base, a), n);
  return true;
}
inline bool WriteBytes(uint8_t* base, uint32_t a, const uint8_t* in, size_t n) {
  if (a < 0x1000 || !n || !GuestWordReadableFast(a & ~3u) || !GuestWordReadableFast((a + uint32_t(n) - 1) & ~3u)) return false;
  std::memcpy(rex::memory::GuestPtr(base, a), in, n);
  return true;
}

inline std::filesystem::path MusicDir() { return mods::g_dir / "music"; }

// The catalogue's keys and files (no titles: nothing is shown here, so no tag cache is read).
inline std::vector<jukebox_custom::Track> Keys() {
  jukebox_custom::Listing l;
  l.new_songs = jukebox_custom::NamesIn(MusicDir() / "new");
  l.root = jukebox_custom::NamesIn(MusicDir());
  l.library = jukebox_custom::NamesIn(MusicDir() / "library");
  return jukebox_custom::BuildCatalogue(l, {});
}

inline std::filesystem::path FileOf(const jukebox_custom::Track& t) {
  using jukebox_custom::Kind;
  const std::filesystem::path f = mods::FromU8(t.file);
  return t.kind == Kind::NewSong ? MusicDir() / "new" / f : t.kind == Kind::Library ? MusicDir() / "library" / f : MusicDir() / f;
}

// The custom tracks that are ON and exist now (the choice file is read once, then kept by the tab).
inline std::vector<jukebox_custom::Track> OnTracks() {
  const std::vector<jukebox_custom::Track> cat = Keys();
  std::lock_guard lock(jukebox_custom::g_mutex);
  if (!jukebox_custom::g_loaded) jukebox_custom::LoadChoicesLocked();
  std::vector<jukebox_custom::Track> on;
  for (const auto& t : cat) {
    if (jukebox_custom::g_on.count(t.key)) on.push_back(t);
  }
  return on;
}

// src\user_playlist.h's playlist lookup hook: the name the game looks up (the 9998 track's 80 bytes, track +300).
inline void NoteLookup(uint8_t* base, uint32_t name) {
  uint8_t n[kNameSize];
  g_pending = ReadBytes(base, name, n, kNameSize) ? ParseMarker(n) : -1;
}

// src\user_playlist.h's Play hook: 0 = not a jukebox play; 1 = a jukebox play, *out = the file (empty = none to play).
inline int TakeFile(std::filesystem::path* out) {
  const int slot = g_pending.exchange(-1);
  if (slot < 0) return 0;
  out->clear();
  if (!Serving()) return 1;
  if (slot == int(kSlotRandom)) {
    const std::vector<jukebox_custom::Track> on = OnTracks();
    std::lock_guard lock(jukebox_custom::g_mutex);
    size_t last = size_t(-1);
    for (size_t i = 0; i < on.size(); ++i) {
      if (on[i].key == g_last_key) last = i;
    }
    const size_t i = PickTrack(on.size(), last, Rng()());
    if (i == size_t(-1)) {
      REXLOG_INFO("[wwe2k14][jukebox] menu music: no custom track is on any more");
      return 1;
    }
    g_last_key = on[i].key;
    *out = FileOf(on[i]);
    REXLOG_INFO("[wwe2k14][jukebox] menu music: custom track {} ({} on)", on[i].key, on.size());
    return 1;
  }
  std::string key;
  {
    std::lock_guard lock(jukebox_custom::g_mutex);
    const size_t k = size_t(slot - 1);
    if (k < jukebox_custom::g_rows.size()) key = jukebox_custom::g_rows[k].key;
  }
  if (key.empty()) return 1;
  for (const auto& t : Keys()) {
    if (t.key != key) continue;
    *out = FileOf(t);
    REXLOG_INFO("[wwe2k14][jukebox] CUSTOM MUSIC preview: {}", key);
    break;
  }
  return 1;
}

// A tick on the CUSTOM MUSIC tab changed the choice: the game's own rebuild of the menu playlist from the saved block (a playing song
// that is still in the list keeps playing; a custom track that is no longer on is stopped by the game's build, as a removed song).
inline void Rebuild(PPCContext& ctx, uint8_t* base) {
  jukebox_custom::CallGuest(ctx, base, sub_824F7080, kProfileBlock);
}

inline const bool g_wired = [] {
  user_playlist::g_jukebox_note = &NoteLookup;
  user_playlist::g_jukebox_take = &TakeFile;
  jukebox_custom::g_preview_ready = &Serving;
  jukebox_custom::g_choice_changed = &Rebuild;
  return true;
}();

}  // namespace wwe2k14::jukebox_play

// The menu playlist build: while custom tracks are ON, the game builds from our copy of the block (index 150 ON, our name).
REX_HOOK_RAW(sub_82ACD320) {
  using namespace wwe2k14::jukebox_play;
  const uint32_t mgr = ctx.r3.u32, src = ctx.r4.u32;
  size_t n = 0;
  if (src && Serving()) {
    try {
      n = OnTracks().size();
    } catch (...) {
      n = 0;
    }
  }
  uint8_t block[kBlockSize];
  if (n && !g_scratch) g_scratch = REX_KERNEL_MEMORY()->SystemHeapAlloc(uint32_t(kBlockSize));
  if (!n || !g_scratch || !ReadBytes(base, src, block, kBlockSize)) {
    g_build_n = 0;
    return __imp__sub_82ACD320(ctx, base);
  }
  PrepareBlock(block);
  std::memcpy(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(g_scratch), block, kBlockSize);
  g_build_n = n;
  ctx.r4.u64 = g_scratch;
  __imp__sub_82ACD320(ctx, base);
  static size_t last_n = 0, last_count = size_t(-1);
  const uint32_t count = wwe2k14::jukebox_custom::W(base, mgr + kMgrCount);
  if (n != last_n || count != last_count) {
    last_n = n, last_count = count;
    REXLOG_INFO("[wwe2k14][jukebox] menu playlist: {} stock song(s) and {} custom track(s) on", count ? count - 1 : 0, n);
  }
}

// The menu playlist pick: with 2 or more custom tracks ON, a stock entry is picked as the custom entry with the chance that gives every
// ON track (stock or custom) the same share; the list itself is put back at once.
REX_HOOK_RAW(sub_82ACD5D8) {
  using namespace wwe2k14::jukebox_play;
  using wwe2k14::jukebox_custom::Put;
  using wwe2k14::jukebox_custom::W;
  const uint32_t mgr = ctx.r3.u32;
  uint32_t at = 0, was = 0;
  const size_t n = g_build_n.load();
  if (n >= 2) {
    const uint32_t count = W(base, mgr + kMgrCount), p = W(base, mgr + kMgrNext);
    uint8_t name[kNameSize];
    if (count <= kListRoom && p < count && ReadBytes(base, mgr + kMgrBlock + uint32_t(kNameOffset), name, kNameSize) &&
        ParseMarker(name) == int(kSlotRandom)) {
      size_t stock = 0;
      for (uint32_t i = 0; i < count; ++i) stock += W(base, mgr + kMgrList + 4 * i) < kCustomIndex ? 1 : 0;
      was = W(base, mgr + kMgrList + 4 * p);
      if (was < kCustomIndex && std::uniform_real_distribution<double>(0.0, 1.0)(Rng()) < SubstituteChance(stock, n)) {
        at = mgr + kMgrList + 4 * p;
        Put(base, at, uint32_t(kCustomIndex));
      }
    }
  }
  __imp__sub_82ACD5D8(ctx, base);
  if (at) Put(base, at, was);
}

// The jukebox preview's "can this song be previewed": our tab's armed row is (its track is built as a 9998 one below).
// SKIP-ORIGINAL: the armed CUSTOM MUSIC row answers 1 (the original answers 0 for an index >= 151); every other index runs the original
REX_HOOK_RAW(sub_82936768) {
  using namespace wwe2k14;
  const int k = jukebox_custom::g_preview_row.load();
  if (k >= 0 && ctx.r4.u32 == jukebox_custom::kFirstRowIndex + uint32_t(k) && jukebox_custom::g_page.load() == 1 &&
      jukebox_play::Serving()) {
    jukebox_play::g_preview_go = k;
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_82936768(ctx, base);
}

// The preview's track start (the page's state 1 calls it right after the check above): our row's track is music id 9998 with our name.
REX_HOOK_RAW(sub_824F78F8) {
  using namespace wwe2k14::jukebox_play;
  const int k = g_preview_go.exchange(-1);
  if (k >= 0) {
    wwe2k14::jukebox_custom::g_preview_row = -1;
    const uint32_t t = ctx.r4.u32;
    const auto name = MarkerName(uint32_t(k) + 1);
    if (wwe2k14::jukebox_custom::Put(base, t, kMusicId) && wwe2k14::jukebox_custom::Put(base, t + 4, 0) &&
        WriteBytes(base, t + 8, name.data(), name.size())) {
      ctx.r5.u64 = 0;
    }
  }
  __imp__sub_824F78F8(ctx, base);
}
