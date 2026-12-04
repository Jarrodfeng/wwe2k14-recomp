// S112 JUKEBOX: the host proof of src\jukebox_custom_core.h (the CUSTOM MUSIC tab's catalogue, rows and saved choice).
//   pwsh -NoProfile -File tools\music\build_jukebox_custom_unit.ps1   (builds out\tools\jukebox_custom_test.exe and runs it)
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "src/audio_import/audio_import.h"  // kExts: the players' extensions (header part only)
#include "src/jukebox_custom_core.h"

using namespace wwe2k14::jukebox_custom;

static int g_fail = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);      \
      ++g_fail;                                                     \
    }                                                               \
  } while (0)

int main() {
  // The extensions are the players' own (audio_import::kExts), case-insensitive; hidden files and others are not songs.
  for (const char* e : audio_import::kExts) {
    CHECK(IsSongName(std::string("a") + e));
    std::string up = std::string("B") + e;
    for (auto& c : up) c = char(c >= 'a' && c <= 'z' ? c - 32 : c);
    CHECK(IsSongName(up));
  }
  CHECK(!IsSongName("slots.txt"));
  CHECK(!IsSongName(".hidden.mp3"));
  CHECK(!IsSongName("x.mp3.part"));
  CHECK(!IsSongName("noext"));

  // A replaced theme is music\<id>.<ext> with id 1..5999.
  CHECK(ThemeId("343.mp3") == 343);
  CHECK(ThemeId("0343.WAV") == 343);
  CHECK(ThemeId("6001.mp3") == -1);
  CHECK(ThemeId("0.mp3") == -1);
  CHECK(ThemeId("343a.mp3") == -1);
  CHECK(ThemeId("343.txt") == -1);
  CHECK(ThemeId("12345.mp3") == -1);

  // Names: printable ASCII, underscores as spaces, spaces folded, at most 54.
  CHECK(ShownName("My_Song  Remix ") == "My Song Remix");
  CHECK(ShownName("Beyonc\xC3\xA9") == "Beyonc");
  CHECK(ShownName(std::string(80, 'x')).size() == kMaxName);
  CHECK(ShownName("\x01\x02") == "");

  // The catalogue: NEW SONGS, then THEMES by id, then LIBRARY; titles first, then file names; one theme per id (extension order).
  Listing l;
  l.new_songs = {"b_song.mp3", "A_song.wav", "slots.txt", ".x.mp3"};
  l.root = {"343.wav", "343.mp3", "17.flac", "readme.txt", "6001.mp3"};
  l.library = {"lib.m4a"};
  auto titles = [](Kind k, const std::string& f) -> std::string {
    if (k == Kind::NewSong && f == "b_song.mp3") return "The Real Title";
    return "";
  };
  const auto cat = BuildCatalogue(l, titles);
  CHECK(cat.size() == 5);
  if (cat.size() == 5) {
    CHECK(cat[0].key == "new:A_song.wav" && cat[0].name == "A song");
    CHECK(cat[1].key == "new:b_song.mp3" && cat[1].name == "The Real Title");
    CHECK(cat[2].key == "theme:17" && cat[2].name == "THEME 17" && cat[2].id == 17);
    CHECK(cat[3].key == "theme:343" && cat[3].file == "343.mp3");
    CHECK(cat[4].key == "library:lib.m4a" && cat[4].name == "lib" && cat[4].kind == Kind::Library);
  }
  // A theme's title tag names it.
  auto theme_titles = [](Kind k, const std::string&) -> std::string { return k == Kind::Theme ? "Next Big Thing" : ""; };
  const auto cat2 = BuildCatalogue(Listing{{}, {"343.mp3"}, {}}, theme_titles);
  CHECK(cat2.size() == 1 && cat2[0].name == "Next Big Thing");
  // At most the game's 151 rows.
  Listing many;
  for (int i = 0; i < 300; ++i) many.new_songs.push_back("s" + std::to_string(1000 + i) + ".mp3");
  CHECK(BuildCatalogue(many, {}).size() == kMaxRows);

  // The choice file: comments, blanks, CR / spaces; FormatChoices -> ParseChoices is the same set.
  const auto on = ParseChoices("# head\r\nnew:A_song.wav\r\n\r\n  theme:343  \nlibrary:gone.mp3");
  CHECK(on.size() == 3 && on.count("new:A_song.wav") && on.count("theme:343") && on.count("library:gone.mp3"));
  CHECK(ParseChoices(FormatChoices(on)) == on);
  CHECK(ParseChoices("").empty());

  // Rows: saved state per track; a gone key does not count; nothing found = one placeholder that never turns on.
  auto rows = PageRows(cat, on);
  CHECK(rows.size() == 5 && rows[0].on && !rows[1].on && rows[3].on);
  CHECK(SelectedCount(cat, on) == 2);
  const auto empty = PageRows({}, on);
  CHECK(empty.size() == 1 && empty[0].key.empty() && !empty[0].on);
  std::set<std::string> s = on;
  CHECK(!ApplyToggle(s, empty[0], true) && s == on);
  CHECK(ApplyToggle(s, rows[1], true) && s.count("new:b_song.mp3"));
  CHECK(ApplyToggle(s, rows[1], false) && !s.count("new:b_song.mp3"));

  // Our rows' game index: 151 + k (the flag writer ignores >= 151); anything else is not ours.
  CHECK(RowOfIndex(151, 5) == 0 && RowOfIndex(155, 5) == 4);
  CHECK(RowOfIndex(156, 5) == -1 && RowOfIndex(150, 5) == -1 && RowOfIndex(0, 5) == -1);
  CHECK(kFirstRowIndex == 151);

  // The page's ticks after the game's own press on our tab: LB (tick every row) / RB (untick every row) / A (one row).
  {
    std::vector<Row> r = PageRows(cat, {});
    std::set<std::string> s2;
    std::vector<PageRow> page;
    for (size_t k = 0; k < r.size(); ++k) page.push_back({kFirstRowIndex + uint32_t(k), true});
    std::vector<size_t> off;
    CHECK(SyncFromPage(r, s2, page, &off) && s2.size() == cat.size() && off.empty() && r[4].on);  // LB: every custom track ON
    for (auto& p : page) p.on = false;
    CHECK(SyncFromPage(r, s2, page, &off) && s2.empty() && !r[0].on);  // RB: every custom track OFF
    page[2].on = true;
    CHECK(SyncFromPage(r, s2, page, &off) && s2.size() == 1 && s2.count(cat[2].key));  // A on one row
    CHECK(!SyncFromPage(r, s2, page, &off));  // nothing new: nothing to save
    // A key whose file is gone stays saved (retroactive: it is ON again when the file comes back).
    std::set<std::string> s3 = {"new:gone.mp3"};
    CHECK(SyncFromPage(r, s3, page, &off) && s3.count("new:gone.mp3") && s3.count(cat[2].key));
    // The placeholder (nothing found): LB ticks the game's row, it is shown OFF again and nothing is saved.
    std::vector<Row> ph = PageRows({}, {});
    std::set<std::string> s4;
    off.clear();
    CHECK(!SyncFromPage(ph, s4, {{kFirstRowIndex, true}}, &off) && s4.empty() && off.size() == 1 && off[0] == 0);
    // A game row (index < 151) is never ours.
    off.clear();
    CHECK(!SyncFromPage(r, s2, {{3, true}, {150, true}}, &off) && off.empty());
  }

  // Two tabs: LT (previous) and RT (next) both turn to the other.
  CHECK(NextPage(0) == 1 && NextPage(1) == 0);

  if (g_fail) {
    std::printf("jukebox_custom_test: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("jukebox_custom_test: all passed\n");
  return 0;
}
