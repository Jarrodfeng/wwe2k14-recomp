// wwe2k14 - S112 JUKEBOX: a second tab, CUSTOM MUSIC, on OPTIONS > MUSIC JUKEBOX (Jarrod, 2026-12-04: "a second tab to the music
// jukebox page, using the games own lb rb page system ... look exactly the same as the first one ... hold specifically custom
// tracks added ... Second tab should just read CUSTOM MUSIC"). The decisions with no game in them are src\jukebox_custom_core.h.
// The finding is docs\research\s112\JUKEBOX.md.
//
// The jukebox page is the class MusicJukeBoxMain (vtable 0x82065560, built by sub_82B390D8). Its list is one array of 24-byte rows
// at this+16 (count this+24, cursor this+28, first shown this+32), built by sub_82B397B8: in the main list (this+12 == 0) the array
// holds 151 rows, one per jukebox song the game has (row +0 the song's index in the 151-flag block, +4 the name, +8 ON, +12 1 for
// the USER PLAYLIST entry, +16 / +20 used only by the USER PLAYLIST sub-list). The page draws the rows from +4 / +8 / +12 only
// (sub_82B388B8), and a choice flips +8 and passes +0 to the flag writer sub_827D8420, which ignores an index >= 151.
//
// So the CUSTOM MUSIC tab is the same page with the same rows: after the game builds its list, our rows are written into its array
// (index 151 + k, our name, our saved ON), and the page draws, scrolls and ticks them exactly as its own. The block in the save is
// never touched (index >= 151), so the leave check's "your changes will be saved" question and the save are the game's own, and our
// choice is saved to <user data>\music\jukebox_custom.txt the moment the game ticks a row of ours. LB / RB keep the game's own
// meaning on both tabs (tick every row / untick every row, sub_82B39D30 per row: on our tab every custom track, saved the same way).
// The tab turns on the TRIGGERS (Jarrod, 2026-12-04 19:5x: RT = next tab, LT = previous tab), read where the game reads its own
// presses: after the page's command records ran (sub_82B584F8, the page's running update), the raw press test sub_82B44F40 with
// the logical buttons 14 / 15 (bits 0x400 / 0x800 of the page input's press word). The header arrows (lane JUKEMOUSE) call the same
// SwitchPage. On our tab the PLAY button (CB_InputSub2) previews the cursor's track through the game's own preview (S112 JUKEPLAY,
// src\jukebox_play.h; dropped on the placeholder row or with no player). The sub-header "Music Tracks" (text 41266, element
// sub_header_2) reads CUSTOM MUSIC while our tab shows.
//
// Mods off, or --wwe2k14_music_slots=false: every hook calls the original only (the game's jukebox exactly).
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "audio_import/audio_import.h"  // LibraryCached: the title the launcher's import stored
#include "guest_read.h"
#include "jukebox_custom_core.h"
#include "mods.h"
#include "music_slots.h"  // Active (the custom-music switch), CacheDir
#include "seat_card.h"    // seat_card::detail::WriteAtomic (temp file + rename: a crash mid-write never leaves a cut choice file)

REX_EXTERN(__imp__sub_82B3AAB8);  // the page's enter (vtable slots 5 / 22 tail here)
REX_EXTERN(__imp__sub_82B396E0);  // the page's deleting destructor (slot 0)
REX_EXTERN(__imp__sub_82B397B8);  // the list builder
REX_EXTERN(__imp__sub_82B3A4B8);  // the page's input (slot 32)
REX_EXTERN(__imp__sub_82B584F8);  // a UIPR page's command records, run on each running update (page slot 6, sub_82B4AB60 +69C)
REX_EXTERN(sub_82B44F40);          // (page, logical button 0..23): the raw press test of the page input's press word ([[page+924]+56])
REX_EXTERN(sub_82B393C0);          // the page's button legend refresh (this, 0): the game calls it after every list change
REX_EXTERN(sub_82B45B08);          // (page object, press bit): the menu sound of a press (sub_82B140D0's tail)

namespace wwe2k14::jukebox_custom {

inline constexpr uint32_t kVtable = 0x82065560;    // MusicJukeBoxMain
inline constexpr uint32_t kTextMusicTracks = 41266;  // "Music Tracks", the sub-header the page always shows (sub_82B388B8)
// LT / RT: the logical buttons of sub_82B44F40 (entries 14 / 15 test bits 10 / 11 = 0x400 / 0x800 of the press word) and the press
// values its sound takes (sub_823BCFD8 gives 256, 512, 1024 and 2048 one code: LT / RT sound as the game's LB / RB do).
inline constexpr uint32_t kLogicalLt = 14, kLogicalRt = 15;
inline constexpr uint32_t kPressLt = 1024, kPressRt = 2048;

inline std::atomic<uint32_t> g_obj{0};  // the jukebox page that is open (its enter seen, its destructor not yet), 0 = none
inline std::atomic<int> g_page{0};      // 0 = the game's MUSIC JUKEBOX tab, 1 = CUSTOM MUSIC
inline std::atomic<uint32_t> g_visit{0};  // counts the page's enters: a new visit even when the game reuses the frame's address (S112 JUKEHEAD review)
inline std::atomic<uint32_t> g_turns{0};      // counts the tab turns (SwitchPage); the header flashes the pressed arrow (S112 JUKEARROWS)
inline std::atomic<uint32_t> g_turn_press{0}; // the last turn's press: kPressLt = the left arrow, kPressRt = the right
inline std::mutex g_mutex;              // the rows, the choice, the names (game thread only, but the text hook may be asked elsewhere)
inline std::vector<Row> g_rows;         // what the CUSTOM MUSIC tab shows now (row k = game index 151 + k)
inline std::set<std::string> g_on;      // the saved choice
inline bool g_loaded = false;
inline std::filesystem::path g_root;    // the user data root (Install)
inline std::map<std::string, uint32_t> g_guest_names;  // shown name -> guest string (kept: the rows point at them)
// S112 JUKEPLAY (src\jukebox_play.h sets them): whether a custom track can be played now (the PLAY preview), and the menu playlist's
// rebuild after the choice changed on our tab. Null = playback is not built in: PLAY is dropped, nothing is rebuilt.
inline bool (*g_preview_ready)() = nullptr;
inline void (*g_choice_changed)(PPCContext& ctx, uint8_t* base) = nullptr;
inline std::atomic<int> g_preview_row{-1};  // the row k whose PLAY preview the page is starting (-1 = none)

inline void Install(const std::filesystem::path& user_data_root) { g_root = user_data_root; }

inline bool Active() { return music_slots::Active() && !g_root.empty(); }

inline std::filesystem::path ChoicesPath() { return g_root / "music" / "jukebox_custom.txt"; }

// ---- guest words (big-endian), every access checked ----
inline bool Rd(uint8_t* base, uint32_t a, uint32_t* out) {
  if (a < 0x1000 || (a & 3) || !GuestWordReadableFast(a)) return false;
  const uint8_t* p = rex::memory::GuestPtr(base, a);
  *out = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
  return true;
}
inline uint32_t W(uint8_t* base, uint32_t a) {
  uint32_t v = 0;
  return Rd(base, a, &v) ? v : 0;
}
inline bool Put(uint8_t* base, uint32_t a, uint32_t v) {
  if (a < 0x1000 || (a & 3) || !GuestWordReadableFast(a)) return false;
  uint8_t* p = rex::memory::GuestPtr(base, a);
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
  return true;
}
inline std::string Str(uint8_t* base, uint32_t a, size_t max) {
  std::string s;
  for (size_t i = 0; i < max; ++i) {
    if (((a + i) & 3) == 0 && !GuestWordReadableFast(a + uint32_t(i))) break;
    if (i == 0 && !GuestWordReadableFast(a & ~3u)) break;
    const char c = char(*rex::memory::GuestPtr(base, a + uint32_t(i)));
    if (!c) break;
    s += c;
  }
  return s;
}

inline uint32_t CallGuest(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t a0, uint32_t a1 = 0) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = a0, ctx.r4.u64 = a1;
  ctx.lr = 0;
  fn(ctx, base);
  const uint32_t r = ctx.r3.u32;
  ctx = saved;
  return r;
}

// The guest copy of a shown name (printable ASCII already), made once and kept (a row points at it while the page lives).
inline uint32_t GuestNameLocked(const std::string& s) {
  uint32_t& g = g_guest_names[s];
  if (!g) {
    g = REX_KERNEL_MEMORY()->SystemHeapAlloc(uint32_t(s.size() + 1));
    if (g) std::memcpy(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(g), s.c_str(), s.size() + 1);
  }
  return g;
}

// The action's name (the input's own read: type +0 = 0 -> name at +4, 1 -> +8, 2 -> +16), "" when there is none.
inline std::string ActionName(uint8_t* base, uint32_t act) {
  uint32_t type = 0, name = 0;
  if (!Rd(base, act, &type) || type > 2) return {};
  if (!Rd(base, act + (type == 0 ? 4u : type == 1 ? 8u : 16u), &name) || !name) return {};
  return LowerAscii(Str(base, name, 32));
}

// ---- the files ----
inline std::vector<std::string> NamesIn(const std::filesystem::path& dir) {
  std::vector<std::string> out;
  try {
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
      if (e.is_regular_file(ec)) out.push_back(mods::U8(e.path().filename()));
    }
  } catch (...) {
  }
  return out;
}

inline void LoadChoicesLocked() {
  g_loaded = true;
  try {
    std::ifstream in(ChoicesPath(), std::ios::binary);
    if (!in) return;
    std::string text(64 << 10, '\0');
    in.read(text.data(), std::streamsize(text.size()));
    text.resize(size_t(std::max<std::streamsize>(0, in.gcount())));
    g_on = ParseChoices(text);
  } catch (...) {
    g_on.clear();
  }
}

inline void SaveChoicesLocked() {
  try {
    std::error_code ec;
    std::filesystem::create_directories(ChoicesPath().parent_path(), ec);
    std::string err;
    if (!seat_card::detail::WriteAtomic(ChoicesPath(), FormatChoices(g_on), &err)) REXLOG_WARN("[wwe2k14][jukebox] {}", err);
  } catch (...) {
    REXLOG_WARN("[wwe2k14][jukebox] could not write the custom music choice");
  }
}

// The catalogue now (the folders are small; the titles come from the launcher's cache sidecars, no decoding).
inline std::vector<Track> ScanCatalogue() {
  const std::filesystem::path music = mods::g_dir / "music";
  Listing l;
  l.new_songs = NamesIn(music / "new");
  l.root = NamesIn(music);
  l.library = NamesIn(music / "library");
  const std::filesystem::path cache = music_slots::CacheDir();
  auto title_of = [&](Kind k, const std::string& file) -> std::string {
    try {
      const std::filesystem::path dir = k == Kind::NewSong ? music / "new" : k == Kind::Library ? music / "library" : music;
      const audio_import::Song s = audio_import::LibraryCached(dir / mods::FromU8(file), cache);
      return s.title == Stem(file) ? std::string() : s.title;  // LibraryCached falls back to the file name: that is ours to choose
    } catch (...) {
      return {};
    }
  };
  return BuildCatalogue(l, title_of);
}

// Our rows into the game's array (after its builder ran). False = no array to write (the page then stays on the game's tab).
inline bool OverlayRowsLocked(uint8_t* base, uint32_t self) {
  const uint32_t arr = W(base, self + 16), cap = W(base, self + 20);
  if (!arr || cap == 0) return false;
  const size_t n = std::min<size_t>({g_rows.size(), size_t(cap), kMaxRows});
  for (size_t k = 0; k < n; ++k) {
    const uint32_t r = arr + 24u * uint32_t(k);
    if (!GuestWordReadableFast(r) || !GuestWordReadableFast(r + 20)) return false;
    Put(base, r, kFirstRowIndex + uint32_t(k));
    Put(base, r + 4, GuestNameLocked(g_rows[k].name));
    Put(base, r + 8, g_rows[k].on ? 1u : 0u);
    Put(base, r + 12, 0);
    Put(base, r + 16, 0);  // the main list never owns a name here (only the USER PLAYLIST sub-list does): nothing leaks
    Put(base, r + 20, 0);
  }
  Put(base, self + 24, uint32_t(n));
  Put(base, self + 28, 0);
  Put(base, self + 32, 0);
  return true;
}

inline bool PageIsOurs(uint8_t* base, uint32_t self) {
  return Active() && self && self == g_obj.load() && W(base, self) == kVtable;
}

// Turn the tab (LT / RT on the page, the header arrows by mouse / touch): the other tab, its list rebuilt, the legend refreshed,
// the press's sound (press = kPressLt / kPressRt, or any press value sub_823BCFD8 knows).
inline void SwitchPage(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t press) {
  const int page = NextPage(g_page.load());
  size_t shown = 0, on = 0;
  if (page == 1) {
    std::lock_guard lock(g_mutex);
    if (!g_loaded) LoadChoicesLocked();
    const std::vector<Track> cat = ScanCatalogue();
    g_rows = PageRows(cat, g_on);
    shown = cat.size(), on = SelectedCount(cat, g_on);
  }
  g_page = page;
  g_turn_press = press;
  g_turns.fetch_add(1);
  CallGuest(ctx, base, __imp__sub_82B397B8, self);  // the game's own list (page 0 = as it was, with its unsaved ticks: they live in this+52)
  if (page == 1) {
    std::lock_guard lock(g_mutex);
    if (!OverlayRowsLocked(base, self)) {
      g_page = 0;
      REXLOG_WARN("[wwe2k14][jukebox] CUSTOM MUSIC: the page has no row array; the game's tab stays");
      CallGuest(ctx, base, __imp__sub_82B397B8, self);
    }
  }
  CallGuest(ctx, base, sub_82B393C0, self, 0);
  if (const uint32_t owner = W(base, self + 4)) CallGuest(ctx, base, sub_82B45B08, owner, press);
  if (g_page.load() == 1) REXLOG_INFO("[wwe2k14][jukebox] CUSTOM MUSIC tab: {} custom track(s), {} on", shown, on);
  else REXLOG_INFO("[wwe2k14][jukebox] MUSIC JUKEBOX tab");
}

// After the game handled A (one row) or LB / RB (every row) on our tab: the saved choice follows the rows' +8, saved at once.
inline bool AfterTicks(uint8_t* base, uint32_t self) {
  const uint32_t arr = W(base, self + 16), count = W(base, self + 24);
  if (!arr) return false;
  std::vector<PageRow> page;
  for (uint32_t p = 0; p < count && p < kMaxRows; ++p) {
    uint32_t index = 0, tick = 0;
    if (!Rd(base, arr + 24u * p, &index) || !Rd(base, arr + 24u * p + 8, &tick)) break;
    page.push_back({index, tick != 0});
  }
  std::lock_guard lock(g_mutex);
  std::vector<size_t> off_again;
  const bool changed = SyncFromPage(g_rows, g_on, page, &off_again);
  for (size_t p : off_again) Put(base, arr + 24u * uint32_t(p) + 8, 0);  // the placeholder row never turns on
  if (!changed) return false;
  SaveChoicesLocked();
  REXLOG_INFO("[wwe2k14][jukebox] CUSTOM MUSIC: {} on", g_on.size());
  return true;
}

// S112 JUKEPLAY: PLAY on our tab previews the cursor's track through the game's own preview (src\jukebox_play.h). False = nothing to
// preview (the placeholder row, or no player to serve it): the press is dropped as before.
inline bool ArmPreview(uint8_t* base, uint32_t self) {
  if (!g_preview_ready || !g_preview_ready()) return false;
  const uint32_t arr = W(base, self + 16), count = W(base, self + 24), cur = W(base, self + 28);
  if (!arr || cur >= count) return false;
  std::lock_guard lock(g_mutex);
  const int k = RowOfIndex(W(base, arr + 24u * cur), g_rows.size());
  if (k < 0 || g_rows[size_t(k)].key.empty()) return false;
  g_preview_row = k;
  return true;
}

// The text hook (src\gfx_menu.h): "Music Tracks" reads CUSTOM MUSIC while our tab shows; 0 = the game's own text.
inline uint32_t TabTextFor(uint8_t* base, uint32_t text_id) {
  if (text_id != kTextMusicTracks || g_page.load() != 1) return 0;
  const uint32_t self = g_obj.load();
  if (!PageIsOurs(base, self)) return 0;
  std::lock_guard lock(g_mutex);
  return GuestNameLocked(kTabTitle);
}

}  // namespace wwe2k14::jukebox_custom

// The page's enter: a new jukebox opens on the game's tab.
REX_HOOK_RAW(sub_82B3AAB8) {
  wwe2k14::jukebox_custom::g_obj = ctx.r3.u32;
  wwe2k14::jukebox_custom::g_page = 0;
  ++wwe2k14::jukebox_custom::g_visit;
  __imp__sub_82B3AAB8(ctx, base);
}

// The page's destructor: forget it.
REX_HOOK_RAW(sub_82B396E0) {
  if (ctx.r3.u32 == wwe2k14::jukebox_custom::g_obj.load()) {
    wwe2k14::jukebox_custom::g_obj = 0;
    wwe2k14::jukebox_custom::g_page = 0;
  }
  __imp__sub_82B396E0(ctx, base);
}

// The list builder: on our tab, our rows replace the game's in its own array (any rebuild the game asks for keeps our tab).
REX_HOOK_RAW(sub_82B397B8) {
  using namespace wwe2k14::jukebox_custom;
  const uint32_t self = ctx.r3.u32;
  __imp__sub_82B397B8(ctx, base);
  if (g_page.load() != 1 || !PageIsOurs(base, self) || W(base, self + 12) != 0) return;
  std::lock_guard lock(g_mutex);
  if (!OverlayRowsLocked(base, self)) g_page = 0;
}

// The page's input on our tab (main list, not busy): A / LB / RB run the game's own handler (it flips one row / ticks every row /
// unticks every row; its flag writer ignores our indexes), then the saved choice follows the rows (and the menu playlist is rebuilt,
// S112 JUKEPLAY); PLAY (CB_InputSub2) runs the game's own preview for a row armed by ArmPreview (src\jukebox_play.h turns the preview's
// track into the custom one). The game's tab: the original only.
// SKIP-ORIGINAL: PLAY on the CUSTOM MUSIC tab is dropped when there is nothing to preview (the placeholder, or no player); every other press runs the original
REX_HOOK_RAW(sub_82B3A4B8) {
  using namespace wwe2k14::jukebox_custom;
  const uint32_t self = ctx.r3.u32, act = ctx.r4.u32;
  if (g_page.load() != 1 || !PageIsOurs(base, self) || W(base, self + 8) == 1 || W(base, self + 12) != 0) {
    return __imp__sub_82B3A4B8(ctx, base);
  }
  const std::string name = ActionName(base, act);
  if (name == "cb_inputsub2" && !ArmPreview(base, self)) {
    ctx.r3.u64 = self;
    return;
  }
  const bool ticks = name == "cb_inputdecision" || name == "cb_inputl1" || name == "cb_inputr1";
  __imp__sub_82B3A4B8(ctx, base);
  if (ticks && AfterTicks(base, self) && g_choice_changed) g_choice_changed(ctx, base);
}

// A UIPR page's command records (every page, each running update): after the game ran them, on the open jukebox (main list, not
// busy) LT turns to the previous tab, RT to the next. The page is the frame's owner (sub_82B55968 sends the page's events to the
// frame [page+1056]); its input object is page+924, the one sub_82B44F40 reads.
REX_HOOK_RAW(sub_82B584F8) {
  using namespace wwe2k14::jukebox_custom;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_82B584F8(ctx, base);
  const uint32_t self = g_obj.load();
  if (!self || W(base, page + 1056) != self || !PageIsOurs(base, self)) return;
  if (W(base, self + 8) != 0 || W(base, self + 12) != 0) return;
  const bool lt = CallGuest(ctx, base, sub_82B44F40, page, kLogicalLt) != 0;
  const bool rt = CallGuest(ctx, base, sub_82B44F40, page, kLogicalRt) != 0;
  if (lt != rt) SwitchPage(ctx, base, self, lt ? kPressLt : kPressRt);
}
