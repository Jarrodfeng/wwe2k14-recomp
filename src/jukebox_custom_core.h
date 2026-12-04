// wwe2k14 - S112 JUKEBOX: the CUSTOM MUSIC tab of OPTIONS > MUSIC JUKEBOX, the parts with no game in them (the catalogue of
// custom tracks, the rows the tab shows, the saved choice). Pure C++ (no hook, no guest memory, no cvar, no platform call):
// tools\music\jukebox_custom_test.cpp proves it on the host. The glue is src\jukebox_custom.h.
//
// What counts as a custom track (Jarrod, 2026-12-04: "detect any custom track, even one that's been added to replace a
// wrestler's song ... retroactively"): every song file the player already has in the mods folder, found by the rules the game
// already plays them by, so nothing has to be re-added:
//   - NEW SONGS   <mods>\music\new\<file>      (the 6001+ slots of src\music_slots.h)
//   - THEMES      <mods>\music\<id>.<ext>      (a replaced wrestler theme: src\entrance_music.h FindMusicUncached, id 1..5999)
//   - LIBRARY     <mods>\music\library\<file>  (USER PLAYLIST's songs: src\user_playlist.h LibraryDir)
// Its name: the song's own title tag as the launcher's import stored it (audio_import::LibraryCached, the title the launcher's
// MUSIC tab shows), else the file name; a theme with no title is "THEME <id>". No sidecar of ours is needed for the name.
//
// The choice: <user data>\music\jukebox_custom.txt, one key per line for each custom track that is ON (default: none, so a
// player who never opens the tab hears the game's own jukebox exactly). The game's 151-flag block in the save is never touched.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace wwe2k14::jukebox_custom {

enum class Kind { NewSong, Theme, Library };

struct Track {
  std::string key;   // "new:<file>", "theme:<id>", "library:<file>" (file = UTF-8 name): what the choice file stores
  std::string name;  // what the row shows (ShownName)
  std::string file;  // the file name (UTF-8) inside its folder
  Kind kind = Kind::NewSong;
  int id = 0;        // THEMES: the music id
};

// One row of the tab. key empty = the placeholder row (nothing found), which never turns on.
struct Row {
  std::string key, name;
  bool on = false;
};

// The game's row array in the main list holds 151 rows (sub_82B397B8 allocates 151 x 24 bytes there): the tab shows at most that.
inline constexpr size_t kMaxRows = 151;
// A row's track index (row +0) for our rows: 151 + k. The game's flag writer sub_827D8420 ignores an index >= 151, so a toggle on our
// tab never changes the 151-flag block (and so never the save, nor the leave check's "changes will be saved" question).
inline constexpr uint32_t kFirstRowIndex = 151;
// The longest name the game's own jukebox keeps (its row-name buffer is 55 bytes with the terminator, sub_82B397B8 / sub_82B394F8).
inline constexpr size_t kMaxName = 54;
inline constexpr const char* kPlaceholder = "NO CUSTOM MUSIC: ADD SONGS IN THE LAUNCHER'S MUSIC TAB";
inline constexpr const char* kTabTitle = "CUSTOM MUSIC";

inline std::string LowerAscii(std::string s) {
  for (auto& c : s) c = char(c >= 'A' && c <= 'Z' ? c + 32 : c);
  return s;
}

// The song extensions the game's players take (audio_import::kExts; kept in step by the unit test's list).
inline bool IsSongName(const std::string& file) {
  static const char* kExts[] = {".mp3", ".m4a", ".wav", ".flac", ".wma", ".aac", ".ogg", ".oga", ".opus", ".mp4"};
  if (file.empty() || file[0] == '.') return false;  // hidden / partial files (".incoming", "x.part" has no song extension)
  const size_t dot = file.rfind('.');
  if (dot == std::string::npos || dot == 0) return false;
  const std::string ext = LowerAscii(file.substr(dot));
  for (const char* e : kExts) {
    if (ext == e) return true;
  }
  return false;
}

inline std::string Stem(const std::string& file) {
  const size_t dot = file.rfind('.');
  return dot == std::string::npos ? file : file.substr(0, dot);
}

// A replaced theme's id from its file name ("343.mp3" -> 343), -1 for anything else (entrance_music.h plays music\<id>.<ext>;
// the new songs' own ids, 6001+, live in music\new\ and are not themes).
inline int ThemeId(const std::string& file) {
  if (!IsSongName(file)) return -1;
  const std::string s = Stem(file);
  if (s.empty() || s.size() > 4) return -1;
  int id = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return -1;
    id = id * 10 + (c - '0');
  }
  return id >= 1 && id < 6000 ? id : -1;
}

// What the game's menu font can draw: printable ASCII only (the game itself turns every byte >= 128 into '_' in its own row
// names, sub_82B394F8); runs of spaces folded; at most kMaxName characters.
inline std::string ShownName(const std::string& text) {
  std::string out;
  for (unsigned char c : text) {
    if (c == '_' || c == '\t') c = ' ';
    if (c < 32 || c > 126) continue;
    if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
    out += char(c);
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  if (out.size() > kMaxName) {
    out.resize(kMaxName);
    while (!out.empty() && out.back() == ' ') out.pop_back();
  }
  return out;
}

// The folder listings (file names, UTF-8) and the title lookup: title_of(kind, file) = the song's title tag, "" = none.
struct Listing {
  std::vector<std::string> new_songs, root, library;
};
using TitleFn = std::function<std::string(Kind, const std::string&)>;

inline std::vector<Track> BuildCatalogue(const Listing& l, const TitleFn& title_of) {
  auto sorted = [](std::vector<std::string> v) {
    std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) {
      const std::string la = LowerAscii(a), lb = LowerAscii(b);
      return la != lb ? la < lb : a < b;
    });
    return v;
  };
  auto name_for = [&](Kind k, const std::string& file, const std::string& fallback) {
    std::string t = title_of ? ShownName(title_of(k, file)) : std::string();
    if (t.empty()) t = ShownName(fallback);
    return t.empty() ? std::string("CUSTOM SONG") : t;
  };
  std::vector<Track> out;
  for (const auto& f : sorted(l.new_songs)) {
    if (!IsSongName(f)) continue;
    out.push_back({"new:" + f, name_for(Kind::NewSong, f, Stem(f)), f, Kind::NewSong, 0});
  }
  // One theme per id, the first file by the players' extension order (entrance_music.h FindMusicUncached walks kExts in order).
  std::vector<std::pair<int, std::string>> themes;
  static const char* kOrder[] = {".mp3", ".m4a", ".wav", ".flac", ".wma", ".aac", ".ogg", ".oga", ".opus", ".mp4"};
  auto rank = [](const std::string& f) {
    const std::string ext = LowerAscii(f.substr(f.rfind('.')));
    for (size_t i = 0; i < sizeof(kOrder) / sizeof(kOrder[0]); ++i) {
      if (ext == kOrder[i]) return int(i);
    }
    return 99;
  };
  for (const auto& f : l.root) {
    const int id = ThemeId(f);
    if (id < 0) continue;
    auto it = std::find_if(themes.begin(), themes.end(), [id](const auto& p) { return p.first == id; });
    if (it == themes.end()) themes.push_back({id, f});
    else if (rank(f) < rank(it->second)) it->second = f;
  }
  std::sort(themes.begin(), themes.end());
  for (const auto& [id, f] : themes) {
    out.push_back({"theme:" + std::to_string(id), name_for(Kind::Theme, f, "THEME " + std::to_string(id)), f, Kind::Theme, id});
  }
  for (const auto& f : sorted(l.library)) {
    if (!IsSongName(f)) continue;
    out.push_back({"library:" + f, name_for(Kind::Library, f, Stem(f)), f, Kind::Library, 0});
  }
  if (out.size() > kMaxRows) out.resize(kMaxRows);
  return out;
}

// ---- the saved choice: one key per line, '#' comments, blank lines ignored; CR / spaces at the ends trimmed ----
inline std::set<std::string> ParseChoices(const std::string& text) {
  std::set<std::string> on;
  size_t i = 0;
  while (i <= text.size()) {
    size_t j = text.find('\n', i);
    if (j == std::string::npos) j = text.size();
    std::string line = text.substr(i, j - i);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
    size_t k = 0;
    while (k < line.size() && (line[k] == ' ' || line[k] == '\t')) ++k;
    line = line.substr(k);
    if (!line.empty() && line[0] != '#' && line.size() <= 1024) on.insert(line);
    if (j == text.size()) break;
    i = j + 1;
  }
  return on;
}

inline std::string FormatChoices(const std::set<std::string>& on) {
  std::string s = "# wwe2k14 MUSIC JUKEBOX > CUSTOM MUSIC: one line per custom track that is ON (new:<file>, theme:<id>, library:<file>)\n";
  for (const auto& k : on) s += k + "\n";
  return s;
}

// The rows the tab shows: one per track (its saved state), or the one placeholder row when there is none.
inline std::vector<Row> PageRows(const std::vector<Track>& cat, const std::set<std::string>& on) {
  std::vector<Row> rows;
  for (const auto& t : cat) rows.push_back({t.key, t.name, on.count(t.key) != 0});
  if (rows.empty()) rows.push_back({"", kPlaceholder, false});
  return rows;
}

// The row a game track index (row +0) stands for, -1 = not one of ours.
inline int RowOfIndex(uint32_t index, size_t row_count) {
  if (index < kFirstRowIndex) return -1;
  const uint32_t k = index - kFirstRowIndex;
  return k < row_count ? int(k) : -1;
}

// A toggle seen on a row: the new saved set. The placeholder never turns on (returns false: the row must be shown OFF again).
inline bool ApplyToggle(std::set<std::string>& on, const Row& row, bool now_on) {
  if (row.key.empty()) return false;
  if (now_on) on.insert(row.key);
  else on.erase(row.key);
  return true;
}

// One row of the game's array as the page holds it after the game handled a press on our tab: its track index (row +0) and tick (+8).
struct PageRow {
  uint32_t index = 0;
  bool on = false;
};

// The saved set follows the page's ticks after the game ran its own A (one row) or LB / RB (tick / untick every row, sub_82B39D30 per
// row): every row of ours is read, so one rule serves all three. `off_again` gets the page positions to show OFF again (the placeholder,
// which never turns on). Returns true when the saved set changed (the caller saves it).
inline bool SyncFromPage(std::vector<Row>& rows, std::set<std::string>& on, const std::vector<PageRow>& page,
                         std::vector<size_t>* off_again) {
  bool changed = false;
  for (size_t p = 0; p < page.size(); ++p) {
    const int k = RowOfIndex(page[p].index, rows.size());
    if (k < 0) continue;
    Row& row = rows[size_t(k)];
    const bool was = !row.key.empty() && on.count(row.key) != 0;
    if (!ApplyToggle(on, row, page[p].on)) {
      if (page[p].on && off_again) off_again->push_back(p);
      continue;
    }
    if (was != page[p].on) changed = true;
    row.on = page[p].on;
  }
  return changed;
}

// The custom tracks that are ON and still exist (a key whose file is gone does not count, and is kept in the file).
inline size_t SelectedCount(const std::vector<Track>& cat, const std::set<std::string>& on) {
  size_t n = 0;
  for (const auto& t : cat) n += on.count(t.key) != 0;
  return n;
}

// The page after an LT (previous) / RT (next) press or a header arrow: two tabs, so either one turns to the other (they wrap).
inline int NextPage(int page) { return page == 0 ? 1 : 0; }

}  // namespace wwe2k14::jukebox_custom
