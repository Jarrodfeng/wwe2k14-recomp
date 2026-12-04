// S112 VICTORYMGR: unit of src\victory_theme_core.h (a custom theme the game's music manager plays answers the manager where the
// sound engine would). No game, no SDK. A small model of one manager track (its +388 / +404 states as sub_82ACDAC8, sub_82ACDCE8,
// sub_82ACC720 / sub_82ACCFC8, sub_82ACCA50 and sub_82ACE400 move them) runs a theme of ours from prepare to free.
//   pwsh -NoProfile -File tools\audio\build_victory_theme_unit.ps1
//   out\tools\victory_theme_unit.exe                 -> exit 0, every check passes
//   out\tools\victory_theme_unit.exe --plant NAME    -> exit 1 (the planted regression must be caught), NAME one of:
//     exists_any_lr      the event-exists test is answered at any call site (the entrance's sub_82ACFDE0 test would be swallowed)
//     post_any_lr        a theme post from any call site is answered (another emitter user's post would be swallowed)
//     engine_ids         our playing ids are small numbers like the engine's (they would reach sub_82AD8F38's +444 mark)
//     stop_any_emitter   a game-object stop on another emitter ends ours
//     no_fade            the stop cuts at once instead of the event's own fade
//     unprepare_any      every unprepare is answered (a stock theme's media would never be released)
//     no_remap           the manager path skips the imported superstars' remap (an import's victory theme stays silent)
//     reverb_ignored     our song keeps the arena room when the game posts Bypass_Music_Reverb (a menu song would ring)
//     seq_backstop       the backstop ignores the game's track (a menu song the track still plays would be cut)
//     emitter_left_busy  our song's end leaves the emitter's +380 at 1 (playing) where the game's end callback sets 3 / 5
#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/victory_theme_core.h"

namespace vt = wwe2k14::victory_theme;

static std::string g_plant;
static int g_fail = 0, g_pass = 0;
#define CHECK(c, msg)                   \
  do {                                  \
    if (c) {                            \
      ++g_pass;                         \
    } else {                            \
      ++g_fail;                         \
      std::printf("  FAIL: %s\n", msg); \
    }                                   \
  } while (0)

// The decisions as the hooks make them, with the planted regression applied.
static bool Exists(uint32_t lr, bool song) { return g_plant == "exists_any_lr" ? song : vt::AnswerExists(lr, song); }
static bool Post(uint32_t lr, bool song, uint32_t ready) { return g_plant == "post_any_lr" ? song && ready : vt::AnswerPost(lr, song, ready); }
static uint32_t MakeId(uint32_t n) { return g_plant == "engine_ids" ? n : vt::MakeId(n); }
static bool Ours(uint32_t id) { return vt::IsOurId(id); }
static int Fade(const char* name, uint32_t emitter, const vt::Song& s) {
  if (g_plant == "stop_any_emitter" && s.id) return int(wwe2k14::entrance_theme::StopFadeMs(name));
  const int ms = vt::StopFadeFor(name, emitter, s);
  return g_plant == "no_fade" && ms > 0 ? 0 : ms;
}
// The imported superstars' remap as src\superstars.h RemapMusic does it, for one seat: 0398 -> 0100.
static int FakeRemap(char* buf, size_t cap) {
  if (cap < 14 || std::strncmp(buf, "Play_MUS_0398", 13) != 0 || (buf[13] >= '0' && buf[13] <= '9')) return -1;
  std::memcpy(buf + 9, "0100", 4);
  return 100;
}
static vt::Theme Remapped(char* name, size_t cap) { return vt::ManagerTheme(name, cap, g_plant == "no_remap" ? nullptr : &FakeRemap); }
static bool Dry(int reverb) { return g_plant == "reverb_ignored" ? false : vt::DryFor(reverb); }
static bool Keeps(uint32_t s408, uint32_t s388, uint32_t id) { return g_plant == "seq_backstop" ? false : vt::TrackKeepsOurs(s408, s388, id); }
static int64_t EndState(uint32_t cur, bool live) { return g_plant == "emitter_left_busy" ? -1 : vt::EmitterStateAtEnd(cur, live); }

static void TestReverb() {
  std::printf("[reverb] our song follows the game's music reverb switch\n");
  CHECK(vt::ReverbOf("Bypass_Music_Reverb") == 0 && vt::ReverbOf("Enable_Music_Reverb") == 1 && vt::ReverbOf("Stop_All_Audio") == -1,
        "the two reverb events (sub_82ACDCE8 posts one before every theme post)");
  CHECK(Dry(vt::ReverbOf("Bypass_Music_Reverb")), "Bypass_Music_Reverb (the menu playlist): our song plays dry");
  CHECK(!Dry(vt::ReverbOf("Enable_Music_Reverb")), "Enable_Music_Reverb: our song goes through the arena room");
  CHECK(!Dry(-1), "no reverb post seen yet: the owner's default (the arena room)");
}

static void TestBackstop() {
  std::printf("[backstop] our song lives as long as the game's track plays it\n");
  const uint32_t id = vt::MakeId(3);
  CHECK(Keeps(id, 3, id) && Keeps(id, 4, id), "track +408 ours, +388 playing (3) or stopping (4): kept (a menu song across 3 -> 75 too)");
  CHECK(!vt::TrackKeepsOurs(id, 6, id) && !vt::TrackKeepsOurs(id, 8, id), "ended (6) or failed (8): ours stops");
  CHECK(!vt::TrackKeepsOurs(0x12345678, 3, id), "the track's memory holds another id (freed, reused): ours stops");
  CHECK(!vt::TrackKeepsOurs(0, 3, 0), "nothing of ours: nothing kept");
}

static void TestEmitterEnd() {
  std::printf("[emitter] our song's end marks the emitter as the engine's end callback does\n");
  CHECK(EndState(1, false) == 3, "ended by itself (+380 1 from our post): 3");
  CHECK(EndState(4, false) == 5, "ended after a stop (+380 4 from the stop post): 5");
  CHECK(EndState(1, true) == -1, "another post on that emitter still live: +380 left alone");
}
static bool Unprepare(uint32_t lr, bool ours) { return g_plant == "unprepare_any" ? true : vt::AnswerUnprepare(lr, ours); }

static void TestNames() {
  std::printf("[names] theme ids\n");
  CHECK(vt::ThemeId("Play_MUS_0343_0_0") == 343, "Play_MUS_0343_0_0 -> 343");
  CHECK(vt::ThemeId("Play_MUS_6001_0_3") == 6001, "a new song's id");
  CHECK(vt::ThemeId("Bypass_Music_Reverb") == -1 && vt::ThemeId("Play_MUS_") == -1, "not a theme");
}

static void TestRemap() {
  std::printf("[remap] an imported superstar's manager theme is his entrance wrestler's\n");
  char a[64] = "Play_MUS_0398_0_0";
  const vt::Theme t = Remapped(a, sizeof(a));
  CHECK(t.id == 100 && t.from == 398 && !std::strcmp(a, "Play_MUS_0100_0_0"), "seat 398 -> 0100, rewritten in place (the name the builder copies out)");
  char b[64] = "Play_MUS_0343_0_0";
  const vt::Theme u = Remapped(b, sizeof(b));
  CHECK(u.id == 343 && u.from == -1 && !std::strcmp(b, "Play_MUS_0343_0_0"), "a roster theme is left alone");
  char c[64] = "Play_MUS_6001_0_0";
  CHECK(vt::ManagerTheme(c, sizeof(c), nullptr).id == 6001, "no remap function (no superstars): the name's own id");
}

static void TestSites() {
  std::printf("[sites] each answer only at the manager's own call site\n");
  CHECK(Exists(vt::kRetExists1, true) && Exists(vt::kRetExists2, true) && Exists(vt::kRetExists3, true), "the three name-builder tests");
  CHECK(!Exists(vt::kRetExists1, false), "no song of ours: the engine's index answers");
  CHECK(!Exists(0x82ACFF64, true), "the entrance name expansion's test (sub_82ACFDE0, return 0x82ACFF64) stays the engine's");
  CHECK(vt::AnswerPrepare(vt::kRetPrepare, true) && !vt::AnswerPrepare(vt::kRetPost, true), "the prepare only from sub_82ACDAC8");
  CHECK(Post(vt::kRetPost, true, 1), "the manager's post of a theme of ours");
  CHECK(!Post(0x82AEAB94, true, 1), "emitter slot 1 from sub_82AEAAF8 stays the engine's");
  CHECK(!Post(vt::kRetPost, true, 0), "an emitter that is not ready keeps the game's answer (8)");
  CHECK(Unprepare(vt::kRetUnprepare, true) && !Unprepare(vt::kRetUnprepare, false), "only an unprepare whose prepare ours answered");
  for (const auto& s : vt::kSites) CHECK(s.ret && s.func, "kSites rows are filled");
}

static void TestIds() {
  std::printf("[ids] our playing ids never look like the engine's\n");
  bool all = true;
  for (uint32_t n = 0; n < 200000; n += 997) all = all && Ours(MakeId(n)) && MakeId(n) != vt::kIdBase;
  CHECK(all, "every id we hand out carries kIdBase's top half and is never kIdBase itself");
  CHECK(!Ours(1) && !Ours(0x00012345) && !Ours(0), "engine ids (a counter from 1) are not ours");
}

static void TestStops() {
  std::printf("[stops] the game's stop posts and their fades\n");
  const vt::Song s{vt::MakeId(1), 0x40001000};
  CHECK(Fade("Stop_All_Audio_GameObject", 0x40001000, s) == 500, "Stop_All_Audio_GameObject on our emitter: 500 ms");
  CHECK(Fade("Stop_All_Audio_GameObject_Short", 0x40001000, s) == 200, "Stop_All_Audio_GameObject_Short on our emitter: 200 ms");
  CHECK(Fade("Stop_All_Audio", 0x40002000, s) == 2000, "Stop_All_Audio on any emitter: 2000 ms");
  CHECK(Fade("Stop_All_Audio", 0, s) == 2000, "a sound scene's global Stop_All_Audio (sub_82AA63A0, no emitter): 2000 ms");
  CHECK(Fade("Stop_All_Audio_Short", 0x40002000, s) == 200, "Stop_All_Audio_Short anywhere: 200 ms");
  CHECK(Fade("Stop_All_Audio_GameObject", 0x40002000, s) < 0, "a game-object stop on another emitter leaves ours");
  CHECK(Fade("Stop_All_Audio_GameObject", 0, s) < 0, "a game-object stop with no emitter leaves ours");
  CHECK(Fade("Play_MUS_0343_0_0", 0x40001000, s) < 0 && Fade("Bypass_Music_Reverb", 0, s) < 0, "a post that is no stop leaves ours");
  CHECK(Fade("Stop_All_Audio_GameObject", 0x40001000, vt::Song{}) < 0, "nothing of ours plays: nothing to stop");
  CHECK(vt::FadeGain(0, 500) == 1.0f && vt::FadeGain(250, 500) > 0.49f && vt::FadeGain(250, 500) < 0.51f && vt::FadeGain(500, 500) == 0.0f,
        "linear fade (the events' curve 4)");
}

// One manager track, as the game moves it, with ours answering.
static void TestTrack() {
  std::printf("[track] a theme of ours from prepare to free\n");
  vt::Tracks tracks;
  const uint32_t T = 0x40005000, E = 0x40001000;
  vt::TrackState t{0, 0};
  // sub_82ACDAC8: +388 = 1, then the manager's prepare (answered) -> the callback's success.
  t.s388 = 1;
  bool ok = vt::AnswerPrepare(vt::kRetPrepare, true);
  if (ok) t = vt::AfterPrepare(t), tracks.Add(T);
  CHECK(ok && t.s388 == 2 && t.s404 == 1, "prepared: +388 = 2, +404 = 1 (sub_82AF6F28 with result 1)");
  // sub_82ACE400 -> sub_82ACDCE8: +388 2 -> 3, the post answered with our id.
  vt::Song song;
  if (Post(vt::kRetPost, true, 1)) t.s388 = 3, song = {MakeId(7), E};
  CHECK(t.s388 == 3 && Ours(song.id), "posted: state 3 with a playing id of ours");
  // sub_82ACC720 / sub_82ACCFC8 ask emitter slot 14 every frame: 3 while ours plays, 5 once it ended.
  CHECK(vt::StillPlaying(song.id, song, true) == 1, "still playing while our song plays");
  CHECK(vt::StillPlaying(song.id, song, false) == 0, "ended when our song ended by itself");
  CHECK(vt::StillPlaying(vt::MakeId(6), song, true) == 0, "an older id of ours is ended");
  // sub_82ACCA50: +388 = 4 and emitter slot 3 with r4 = 1 -> our fade.
  t.s388 = 4;
  CHECK(Fade("Stop_All_Audio_GameObject", E, song) == 500, "the manager's stop fades ours over the event's 500 ms");
  // sub_82ACE400: +388 = 6, the unprepare (answered) -> 7, +404 = 0, then the track is freed.
  t.s388 = 6;
  ok = Unprepare(vt::kRetUnprepare, tracks.Take(T));
  if (ok) t = vt::AfterUnprepare(t);
  CHECK(ok && t.s388 == 7 && t.s404 == 0, "unprepared: +388 = 7, +404 = 0: the track can be freed");
  CHECK(!Unprepare(vt::kRetUnprepare, tracks.Take(T)), "a second unprepare of the same track is the engine's");
  CHECK(!Unprepare(vt::kRetUnprepare, tracks.Take(0x40009000)), "a stock theme's unprepare (prepare not ours) is the engine's");
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (!std::strcmp(argv[i], "--plant")) g_plant = argv[i + 1];
  if (!g_plant.empty()) std::printf("planted: %s\n", g_plant.c_str());
  TestNames();
  TestRemap();
  TestReverb();
  TestBackstop();
  TestEmitterEnd();
  TestSites();
  TestIds();
  TestStops();
  TestTrack();
  std::printf("%d passed, %d failed: %s\n", g_pass, g_fail, g_fail ? "FAIL" : "PASS");
  return g_fail ? 1 : 0;
}
