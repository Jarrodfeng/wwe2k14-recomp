// S112 JUKEPLAY: the host proof of src\jukebox_play_core.h (the menu music's custom-track marker, block and weight) and of the USER
// PLAYLIST machine's PlayFile / jukebox stop rule (src\user_playlist_core.h).
//   pwsh -NoProfile -File tools\music\build_jukebox_play_unit.ps1   (builds out\tools\jukebox_play_test.exe and runs it)
// The weight is checked by walking the game's playlist cycle as sub_82ACD320 / sub_82ACC5D0 / sub_82ACD5D8 do (one shuffled list of
// the stock entries plus ONE index-150 entry, walked to the end, reshuffled), with our substitution at each pick. Two planted twins of
// the weight must FAIL the same share check: the game's one entry alone (no substitution) and the share itself used as the chance.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "src/jukebox_play_core.h"
#include "src/user_playlist_core.h"

using namespace wwe2k14::jukebox_play;
namespace up = wwe2k14::user_playlist;

static int g_fail = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);      \
      ++g_fail;                                                     \
    }                                                               \
  } while (0)

using ChanceFn = double (*)(size_t, size_t);

// The share of picks that are custom tracks over `cycles` walks of the game's list.
static double Share(size_t stock, size_t n, ChanceFn chance, uint64_t seed, int cycles) {
  std::mt19937_64 r(seed);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  std::vector<size_t> list;
  for (size_t i = 0; i < stock; ++i) list.push_back(i);
  list.push_back(kCustomIndex);
  size_t custom = 0, picks = 0;
  for (int c = 0; c < cycles; ++c) {
    std::shuffle(list.begin(), list.end(), r);
    for (size_t e : list) {
      ++picks;
      if (e == kCustomIndex || u(r) < chance(stock, n)) ++custom;
    }
  }
  return double(custom) / double(picks);
}

static double TwinOneEntry(size_t, size_t) { return 0.0; }                                  // planted: the game's one entry only
static double TwinShareAsChance(size_t s, size_t n) { return double(n) / double(s + n); }  // planted: the share used as the chance

struct FakePlayer : up::PlayerIf {
  std::vector<std::string> log;
  bool Start(const std::filesystem::path& f, uint32_t, float) override {
    log.push_back("start " + f.filename().string());
    return f.filename().string() != "refused.mp3";
  }
  void Stop() override { log.push_back("stop"); }
  void Pause(bool) override {}
  void SetVolume(float) override {}
};

int main() {
  // --- the marker: ours round-trips, any other name is not ours
  for (uint32_t slot : {0u, 1u, 7u, 151u}) {
    const auto n = MarkerName(slot);
    CHECK(ParseMarker(n.data()) == int(slot));
    CHECK((n[0] | n[1]) != 0);  // the game's "a playlist is chosen" test (sub_827D8780: first u16 non-zero)
  }
  {
    uint8_t zero[kNameSize] = {};
    CHECK(ParseMarker(zero) == -1);
    uint8_t mix[kNameSize] = {0, 'M', 0, 'i', 0, 'x'};  // a Dashboard playlist "Mix" (UTF-16 BE)
    CHECK(ParseMarker(mix) == -1);
    CHECK(ParseMarker(nullptr) == -1);
  }

  // --- the block the build reads: index 150 ON with our name, every other byte the player's own
  {
    uint8_t b[kBlockSize];
    for (size_t i = 0; i < kBlockSize; ++i) b[i] = uint8_t(i * 7 + 1);
    uint8_t keep[kBlockSize];
    std::copy(b, b + kBlockSize, keep);
    PrepareBlock(b);
    CHECK(b[kCustomIndex] == 0);
    CHECK(ParseMarker(b + kNameOffset) == int(kSlotRandom));
    for (size_t i = 0; i < kBlockSize; ++i) {
      if (i == kCustomIndex || (i >= kNameOffset && i < kNameOffset + kNameSize)) continue;
      CHECK(b[i] == keep[i]);
    }
  }

  // --- the weight: every ON track (stock or custom) gets the same share of the menu's picks
  CHECK(SubstituteChance(20, 1) == 0.0);
  CHECK(SubstituteChance(0, 5) == 0.0);
  struct Case {
    size_t stock, n;
  };
  const Case cases[] = {{20, 5}, {149, 3}, {1, 4}, {10, 1}, {40, 40}, {0, 3}};
  for (const Case& c : cases) {
    const double want = double(c.n) / double(c.stock + c.n);
    const double got = Share(c.stock, c.n, SubstituteChance, 1234 + c.stock, 400000 / int(c.stock + 1) + 2000);
    if (std::fabs(got - want) > 0.01) std::printf("  share stock %zu custom %zu: %.4f, want %.4f\n", c.stock, c.n, got, want);
    CHECK(std::fabs(got - want) <= 0.01);
  }
  // Only custom tracks ticked: every pick is a custom one.
  CHECK(Share(0, 3, SubstituteChance, 9, 1000) == 1.0);

  // --- planted twins: the same share check must FAIL them
  {
    const double want = 5.0 / 25.0;
    const double one = Share(20, 5, TwinOneEntry, 77, 20000);
    const double over = Share(20, 5, TwinShareAsChance, 78, 20000);
    const bool caught_one = std::fabs(one - want) > 0.01, caught_over = std::fabs(over - want) > 0.01;
    std::printf("planted twin 1 (one entry only): share %.4f, want %.4f: %s\n", one, want, caught_one ? "caught" : "NOT caught");
    std::printf("planted twin 2 (share as chance): share %.4f, want %.4f: %s\n", over, want, caught_over ? "caught" : "NOT caught");
    CHECK(caught_one);
    CHECK(caught_over);
  }

  // --- which custom track: never the last one again when another is on; every one is reached
  CHECK(PickTrack(0, size_t(-1), 5) == size_t(-1));
  CHECK(PickTrack(1, 0, 5) == 0);
  {
    std::set<size_t> seen;
    for (uint64_t r = 0; r < 200; ++r) {
      const size_t i = PickTrack(4, 2, r);
      CHECK(i < 4 && i != 2);
      seen.insert(i);
      seen.insert(PickTrack(4, size_t(-1), r));
    }
    CHECK(seen.size() == 4);
  }

  // --- the machine plays one file that is not in its list, single mode: its end = Idle (the game then picks its next entry)
  {
    FakePlayer p;
    up::Machine m(p, [](const std::filesystem::path& f) { return f.filename().string() != "gone.mp3"; });
    m.SetSongs({"lib/a.mp3", "lib/b.mp3"});
    CHECK(m.PlayFile("mods/music/new/x.mp3") == 0);
    CHECK(m.state() == up::State::Playing);
    CHECK(m.current() == std::filesystem::path("mods/music/new/x.mp3"));
    CHECK(m.SongCount() == 2);  // the library list is not touched (the picker reads it)
    m.OnSongEnded(m.token(), true);
    CHECK(m.state() == up::State::Idle);
    CHECK(m.PlayFile("gone.mp3") == 1);
    CHECK(m.state() == up::State::Idle);
    CHECK(m.PlayFile("refused.mp3") == 1);
    CHECK(m.state() == up::State::Idle);
  }

  // --- the frame rule: a jukebox track is the game's to stop (launch_match stops the menu music before it switches to the match
  // sequence), never the frame's, in any sequence (the match's included); a wrestler's / the editor's song keeps its sequence rule
  CHECK(up::FrameStop(true, 3, 9) == up::StopWhy::None);
  CHECK(up::FrameStop(true, -1, 9) == up::StopWhy::None);
  CHECK(up::FrameStop(true, 3, 25) == up::StopWhy::None);
  CHECK(up::FrameStop(false, 25, 9) == up::StopWhy::SequenceLeft);
  CHECK(up::FrameStop(false, 25, 25) == up::StopWhy::None);
  CHECK(up::FrameStop(false, -1, 3) == up::StopWhy::SequenceLeft);

  if (g_fail) {
    std::printf("jukebox_play_test: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("jukebox_play_test: all passed\n");
  return 0;
}
