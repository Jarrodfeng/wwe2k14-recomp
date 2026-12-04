// GBF-6 (S112 JUKEPLAY review R1): the host proof of src\music_singleton_core.h. The game's rules on the XMP singleton word are
// modelled (claim / owner / release, a 9998 prepare and start) and walked through the cases the hook meets after the game's own stop.
// Two planted twins must fail the same checks: the game's behaviour (no release after a stop that found the music ended) and a release
// that ignores a prepared 9998 track of the same manager.
//   pwsh -NoProfile -File tools\music\build_music_singleton_unit.ps1   (builds out\tools\music_singleton_test.exe and runs it)
#include <cstdio>
#include <vector>

#include "src/music_singleton_core.h"

using namespace wwe2k14::music_singleton;

static int g_fail = 0;
#define CHECK(c)                                               \
  do {                                                         \
    if (!(c)) {                                                \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); \
      ++g_fail;                                                \
    }                                                          \
  } while (0)

using ReleaseFn = bool (*)(uint32_t, uint32_t, uint32_t, const std::vector<TrackView>&);

static bool TwinGame(uint32_t, uint32_t, uint32_t, const std::vector<TrackView>&) { return false; }  // planted: the game's own gap
static bool TwinNoLiveCheck(uint32_t holder, uint32_t player, uint32_t code, const std::vector<TrackView>&) {  // planted: ignores tracks
  return player && holder == player && !(code & kPlayingBit);
}

constexpr uint32_t kMenu = 0x40001000, kPreview = 0x40002000, kEditor = 0x40003000;
constexpr uint32_t kIdle = 1, kPlaying = 8, kPaused = 72;

// The game's stop of a manager whose player is `p` (it released only with bit 8), then our check.
static void StopThenCheck(Singleton& s, uint32_t p, uint32_t code, const std::vector<TrackView>& tracks, ReleaseFn rel) {
  if (s.Owns(p) && (code & kPlayingBit)) s.Release();  // sub_82ACCA50 +12C..+138: the player's Stop, then the release
  if (rel(s.word, p, code, tracks)) s.Release();
}

// Case 1: the menu's custom track ends by itself, the game stops it with the music idle; then the preview manager (and the editor)
// prepare a 9998 track. True = the other player could prepare.
static bool NaturalEndThenOther(ReleaseFn rel, uint32_t other) {
  Singleton s;
  if (!s.Prepare(kMenu)) return false;
  StopThenCheck(s, kMenu, kIdle, {{false, true}}, rel);  // the ended track: marked dead by the stop (+68)
  return s.Prepare(other);
}

// Case 2: the menu plays a stock song; its next pick is the custom entry: the 9998 track is prepared (claims), then the start stops the
// stock song (sub_82ACDCE8 +A4) and starts the 9998 track only if the menu's player still owns the word (+158). True = it started.
static bool PreparedThenStart(ReleaseFn rel) {
  Singleton s;
  if (!s.Prepare(kMenu)) return false;
  StopThenCheck(s, kMenu, kIdle, {{false, false}, {true, true}}, rel);  // the stock song stopped; the 9998 track live, prepared
  return s.Owns(kMenu);
}

int main() {
  // --- the rule
  CHECK(NeedsRelease(kMenu, kMenu, kIdle, {}));
  CHECK(NeedsRelease(kMenu, kMenu, kIdle, {{false, true}, {true, false}}));
  CHECK(!NeedsRelease(kMenu, kMenu, kPlaying, {}));
  CHECK(!NeedsRelease(kMenu, kMenu, kPaused, {}));
  CHECK(!NeedsRelease(kPreview, kMenu, kIdle, {}));  // another player holds it: not this manager's to release
  CHECK(!NeedsRelease(0, kMenu, kIdle, {}));
  CHECK(!NeedsRelease(0, 0, kIdle, {}));
  CHECK(!NeedsRelease(kMenu, kMenu, kIdle, {{true, true}}));

  // --- the cases, with the fix
  CHECK(NaturalEndThenOther(NeedsRelease, kPreview));
  CHECK(NaturalEndThenOther(NeedsRelease, kEditor));
  CHECK(PreparedThenStart(NeedsRelease));
  {  // a stop while the music plays: the game's own release, ours does nothing more
    Singleton s;
    CHECK(s.Prepare(kMenu));
    StopThenCheck(s, kMenu, kPlaying, {{false, true}}, NeedsRelease);
    CHECK(s.word == 0);
    CHECK(s.Prepare(kPreview));
  }

  // --- planted twins: the same checks must fail them
  const bool twin_game = !NaturalEndThenOther(TwinGame, kPreview);
  const bool twin_live = !PreparedThenStart(TwinNoLiveCheck);
  std::printf("planted twin 1 (the game: no release after a stop that found the music ended): %s\n",
              twin_game ? "caught (the preview's 9998 prepare fails)" : "NOT caught");
  std::printf("planted twin 2 (release ignoring a prepared 9998 track): %s\n",
              twin_live ? "caught (the menu's 9998 start fails)" : "NOT caught");
  CHECK(twin_game);
  CHECK(twin_live);

  if (g_fail) {
    std::printf("music_singleton_test: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("music_singleton_test: all passed\n");
  return 0;
}
