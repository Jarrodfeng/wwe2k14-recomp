// S112 VICTORYTHEME2: unit of src\entrance_theme_core.h (a custom theme answers the game's own entrance theme post and ends at
// the game's own stop, with that stop's fade) and of the sequence rule music::EntranceShouldStop (src\music_player.h, no match
// clock). No game, no SDK.
//   pwsh -NoProfile -File tools\audio\build_entrance_theme_unit.ps1
//   out\tools\entrance_theme_unit.exe                 -> exit 0, every check passes
//   out\tools\entrance_theme_unit.exe --plant NAME    -> exit 1 (the planted regression must be caught), NAME one of:
//     fade_short       every stop of the game fades 20 ms (the old player stop) instead of the stop action's own fade
//     blank_post       the name blanked at the post as at the prepare: the entrance post never reaches us, ours never starts
//     answer_any_lr    a theme post from any call site is answered (a stock site would be swallowed)
//     stop_any_object  a game-object stop on another emitter ends ours
#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/entrance_theme_core.h"
#include "../../src/music_player.h"

namespace et = wwe2k14::entrance_theme;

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
static const char* Pending(const char* kept) { return g_plant == "blank_post" ? "" : kept; }
static et::PostDecision EmitterPost(uint32_t lr, const char* name, uint32_t emitter, const char* pending, const et::Song& ours) {
  if (g_plant == "answer_any_lr") lr = et::kRetActionPost;
  et::PostDecision d = et::OnEmitterPost(lr, name, emitter, Pending(pending), ours);
  if (g_plant == "stop_any_object" && et::StopScopeOf(name) == et::StopScope::GameObject) d.stop_ours = ours.id >= 0;
  return d;
}
static uint32_t FadeMs(const char* name) {
  const uint32_t ms = et::StopFadeMs(name);
  return g_plant == "fade_short" && ms ? 20 : ms;
}

static void TestNames() {
  std::printf("[names] theme ids and stop scopes\n");
  CHECK(et::ThemeId("Play_MUS_0343_0_0") == 343, "Play_MUS_0343_0_0 -> 343");
  CHECK(et::ThemeId("Play_MUS_6001_0_0") == 6001, "a new song's id");
  CHECK(et::ThemeId("Enable_Music_Reverb") == -1 && et::ThemeId("Play_MUS_") == -1, "not a theme");
  CHECK(et::StopScopeOf("Stop_All_Audio") == et::StopScope::All && et::StopScopeOf("Stop_All_Audio_Short") == et::StopScope::All,
        "Stop_All_Audio / _Short stop all (action 0x0104)");
  CHECK(et::StopScopeOf("Stop_All_Audio_GameObject") == et::StopScope::GameObject &&
            et::StopScopeOf("Stop_All_Audio_GameObject_Short") == et::StopScope::GameObject,
        "the _GameObject stops are per game object (action 0x0105)");
  CHECK(et::StopScopeOf("Stop_All_SFX") == et::StopScope::None && et::StopScopeOf("Stop_All_Commentary") == et::StopScope::None,
        "SFX / commentary stops do not end a theme");
}

// The entrance: the music command expands the name, keeps it (pending) and posts it on G_MUS through slot 2.
static void TestEntrance() {
  std::printf("[entrance] the music command's post starts ours; the scene's Stop_All_Audio ends it\n");
  const char* theme = "Play_MUS_0343_0_0";
  const uint32_t gmus = 0x40A01000, other = 0x40A02000;
  const et::Song none;
  et::PostDecision d = EmitterPost(et::kRetActionPost, theme, gmus, theme, none);
  CHECK(d.act == et::Act::Answer && d.start && !d.stop_ours, "the G_MUS post of a kept theme is answered and starts ours");
  const et::Song ours{343, gmus};
  d = EmitterPost(et::kRetActionPost, theme, gmus, theme, ours);
  CHECK(d.act == et::Act::Answer && !d.start && !d.stop_ours, "the same theme posted again keeps the song (no restart)");
  d = EmitterPost(et::kRetActionPost, "Play_MUS_0324_0_0", gmus, "", ours);
  CHECK(d.act == et::Act::Original && d.stop_ours, "another wrestler's stock theme: the game's post runs and ours ends");
  d = EmitterPost(et::kRetActionPost, "Stop_All_Audio", other, "", ours);
  CHECK(d.act == et::Act::Original && d.stop_ours, "Stop_All_Audio posted anywhere ends ours (stop all)");
  d = EmitterPost(0x82AD8E48, "Stop_All_Audio_GameObject", gmus, "", ours);
  CHECK(d.stop_ours, "a game-object stop on our emitter (emitter slot 3 / 4 or the script) ends ours");
  d = EmitterPost(et::kRetActionPost, "Stop_All_Audio_GameObject", other, "", ours);
  CHECK(!d.stop_ours, "a game-object stop on another emitter (e.g. G_STORY) does not");
  d = EmitterPost(0x82AD8D44, theme, gmus, theme, none);
  CHECK(d.act == et::Act::Original, "the same name posted from another call site (the manager's slot 1) is not answered");
  d = EmitterPost(et::kRetActionPost, "Enable_Music_Reverb", gmus, theme, ours);
  CHECK(d.act == et::Act::Original && !d.stop_ours, "the reverb switch the command posts first runs as the game's");
  // the global post (no emitter of the name): answered only without an end callback (a WAITPOST post is the game's)
  d = et::OnGlobalPost(et::kRetActionGlobal, theme, 0, Pending(theme), none);
  CHECK(d.act == et::Act::Answer && d.start, "the command's global post of a kept theme is answered");
  d = et::OnGlobalPost(et::kRetActionGlobal, theme, 0x82AF0B28, Pending(theme), none);
  CHECK(d.act == et::Act::Original, "a WAITPOST post (end callback) is not answered");
  d = et::OnGlobalPost(et::kRetActionGlobal, "Stop_All_Audio", 0, "", ours);
  CHECK(d.stop_ours && d.act == et::Act::Original, "the scene's global Stop_All_Audio (phases 6 / 7) ends ours");
}

// The game's stop fades (Game_Sound_E_S.pck: each stop action's TransitionTime, linear), and the sequence rule: no match clock (a
// song in seq 9 plays on until the game's own stop, as the game's theme does in scene 3002; the report's winner song is never cut
// on its first frame).
static void TestFadeAndRule() {
  std::printf("[fade] each stop fades as the game's stop action does; the sequence rule has no clock\n");
  CHECK(FadeMs("Stop_All_Audio") == 2000, "Stop_All_Audio fades 2000 ms (action 0x0104, TransitionTime 2000)");
  CHECK(FadeMs("Stop_All_Audio_Short") == 200 && FadeMs("Stop_All_Audio_GameObject_Short") == 200, "the _Short stops fade 200 ms");
  CHECK(FadeMs("Stop_All_Audio_GameObject") == 500, "Stop_All_Audio_GameObject fades 500 ms (action 0x0105)");
  CHECK(FadeMs("Play_MUS_0324_0_0") == 0 && FadeMs("Stop_All_SFX") == 0, "another theme's post / not a stop: the player's short stop");
  using wwe2k14::music::EntranceShouldStop;
  CHECK(!EntranceShouldStop(true, true, 9, 9), "a seq-9 song plays on in seq 9 (mix on): the game's stop ends it");
  CHECK(!EntranceShouldStop(false, true, 9, 9), "a seq-9 song plays on in seq 9 (mix off)");
  CHECK(EntranceShouldStop(true, true, 11, 9), "it stops when its sequence is left");
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i) {
    if (!std::strcmp(argv[i], "--plant")) g_plant = argv[i + 1];
  }
  if (!g_plant.empty()) std::printf("PLANTED: %s (this run must FAIL)\n", g_plant.c_str());
  TestNames();
  TestEntrance();
  TestFadeAndRule();
  std::printf("%d passed, %d failed: %s\n", g_pass, g_fail, g_fail ? "FAIL" : "PASS");
  return g_fail ? 1 : 0;
}
