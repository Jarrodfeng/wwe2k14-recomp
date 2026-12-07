// S111 TEXDUMP (dev / test only, default off): "the game painted it, ours lost it" against "the game never painted it" in ONE run. Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// Pure: std + assets::Texture only; the unit tools\scene\tex_dump_unit.cpp runs THIS code.
//
//   --wwe2k14_tex_dump=NAME[,NAME...]      texture names (case-insensitive: caa_m_toronB, rin_pos01, rin_pos03)
//   --wwe2k14_tex_dump_frame=N             (default 0) a name is taken only at a model build (ours) / a created arena's set build (game) at or after guest frame N
// Once per name, side and PICTURE (a changed picture under the same name is written again: a created arena's set is first built when the paint store has tried every entry once, often
// before the game's paint, and the paint reaches us through a set REBUILD; at most kMaxPicsPerSide a name and side), the files go to <captures>\NNN_pPID\texdump\ (the folder holds a
// `.gitignore` of `*`: captures\ itself is not gitignored and these are the game's pictures):
//   NAME_ours.png   the image OUR renderer is handed (front_end.cpp AddModelImpl: the texture as given to MakeTexture, level 0, decoded here to RGBA; its line says NOT UPLOADED when
//                   MakeTexture refused it). NAME_ours_2.png ... a later, different picture of that name
//   NAME_game.png   the GAME's picture at the same set build (rf_c_core.cpp EnsureArenaImpl, after car_paint.h Apply: the stage texture list's picture of that name AS THE PAINT STORE
//                   HOLDS IT: read from guest memory at a frame latch, re-read after the game's unlock flush, not read again at the dump; converted by the same FormatOf and decoded by the
//                   SAME DecodeRgba as ours). So a fault of the store's reader looks like "the game never painted it": the line names the snapshot's latch take and a failed last re-read
//   texdump.txt     one line per picture and side: the picture's number, its content hash (equal hashes = the same bytes on both sides), the guest frame, format, size, mips, bytes, where
//                   it was taken; and one `mat` line per distinct draw that samples the name (shader pair + the material's constants)
//   The announce desk's two objects of one name (S111 CLAIMCLASH, docs\research\s111\DESKROAD.md): for ji_top / ji_bl the game holds TWO pictures, and only one is sampled. The desk samples its LIVE KEY
//   (the weapon-manager model's texture key, which the category table's weapon walk sub_822B2E98 paints: rf_props.cpp, weapon 7 / 6 / 107 / 106 / 104 / 105); the stage list's copy is not touched when a desk
//   is placed. So these names are dumped as NAME_game_list.png (the stage list, rf_c_core.cpp) and NAME_game_key.png (the desk's key, rf_props.cpp); every other name keeps NAME_game.png. Each
//   texdump.txt line says which one the desk samples.
// The decode is the one path for both sides, so a difference between the two PNGs is a difference in the pictures, never in the decoder.
//
// S111 TEXFIND: the name `*` = EVERY texture of every scene model built (ours) / every texture of a created arena's set that the paint store holds (game) inside the frame window
// [--wwe2k14_tex_dump_frame, --wwe2k14_tex_dump_end) (end 0 = no end). So ONE run holds every picture the screen could have drawn, each with its texdump.txt line (the model label in the
// line's tail; the `mat` line carries shader / part = slot); `q texfind NEEDLE.png DUMPDIR` then finds where a known picture (a logo) sits. The cap so a run cannot fill the disk:
// --wwe2k14_tex_dump_max=N (default kAllDefaultMax = 300) pictures, and kAllMaxBytes (1.5 GiB) of PNG bytes, whichever comes first; one `CAP reached` line, then nothing more is taken.
// A per-name list has no cap; the end frame applies to it too when set (Wanted), and with --wwe2k14_tex_dump_end 0 (the default) it behaves exactly as before. A draw's `mat` line is
// formatted only while its name has room (WantedMat: with `*` every draw of the window asks).
#pragma once
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <string>

#include "../diag_log.h"   // S115 DIAGLOG: the dump's lines reach the run log in the game
#include <utility>
#include <vector>

#include "../assets/asset_model.h"

namespace rdr_scene::texdump {

// Test only (tools\scene\tex_dump_unit.cpp): 1 swap_rb (the decode swaps the red and blue channels: the old BGRA-as-RGBA slip); 2 content_ignored (a name is taken once per side
// whatever its picture: the old rule, the painted rebuild is lost); 3 no_ignore (the dump folder gets no .gitignore); 4 no_end (the end frame is ignored); 5 no_cap (the `*` picture and
// byte caps are ignored); 6 mat_ungated (WantedMat does not look at the name's `mat` line count).
inline int g_plant = 0;
inline constexpr int kMaxPicsPerSide = 4;
inline constexpr int kMatLinesPerName = 12;
inline constexpr uint64_t kAllDefaultMax = 300, kAllMaxBytes = 1536ull << 20;   // the `*` caps (pictures; PNG bytes)

struct Config {
  std::vector<std::string> names;   // lowercased
  uint64_t frame = 0;
  std::filesystem::path dir;
  bool all = false;           // `*` in the list: every texture
  uint64_t frame_end = 0;     // 0 = no end; else a name is taken only below this guest frame
  uint64_t max_pics = kAllDefaultMax;   // `*` only: the picture cap (0 = the default)
};
using SourceFn = bool (*)(Config&);   // src\tex_dump_cvars.h registers the reader of the cvars; called once, lazily (the cvars are parsed by then)
inline std::atomic<SourceFn> g_source{nullptr};
inline std::atomic<const std::atomic<uint64_t>*> g_frame{nullptr};   // the guest frame clock (null = frame 0 always)

namespace detail {
struct State {
  std::mutex mu;
  Config cfg;
  std::set<std::string> done;   // "name|side|content hash", "name|game|missing why" and "name|mat|line"
  std::map<std::string, int> pics;   // "name|side" -> the pictures written
  std::map<std::string, int> mats;   // "name" -> its `mat` lines written
  std::set<std::pair<uint64_t, uint64_t>> keys;   // (holder, picture hash) of the desk keys taken (FirstKey; S114 CLEANUP: was a function-local static in rf_props.cpp)
  uint64_t total_pics = 0, total_bytes = 0;   // `*` caps
  std::atomic<bool> capped{false};
  bool dir_ready = false;
  std::atomic<int> state{0};    // 0 not read, 1 off, 2 on
};
inline State& S() {
  static State s;
  return s;
}
inline std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
inline std::string FileSafe(const std::string& s) {
  std::string o = s;
  for (char& c : o)
    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.')) c = '_';
  return o;
}
inline void Load() {
  State& s = S();
  std::lock_guard<std::mutex> lk(s.mu);
  if (s.state.load() != 0) return;
  Config c;
  const SourceFn f = g_source.load();
  const bool ok = f && f(c) && !c.names.empty();
  if (ok) {
    c.all = std::find(c.names.begin(), c.names.end(), "*") != c.names.end();
    if (!c.max_pics) c.max_pics = kAllDefaultMax;
    s.cfg = std::move(c);
  }
  s.state.store(ok ? 2 : 1);
}
}  // namespace detail

// The comma list -> lowercased names (empty items dropped).
inline std::vector<std::string> ParseNames(const std::string& list) {
  std::vector<std::string> out;
  size_t at = 0;
  while (at <= list.size()) {
    size_t e = list.find(',', at);
    if (e == std::string::npos) e = list.size();
    std::string n = list.substr(at, e - at);
    while (!n.empty() && (n.front() == ' ' || n.front() == '\t')) n.erase(n.begin());
    while (!n.empty() && (n.back() == ' ' || n.back() == '\t')) n.pop_back();
    if (!n.empty()) out.push_back(detail::Lower(n));
    at = e + 1;
  }
  return out;
}

// The desk's two objects of one name (see the header): the sides a dump of ji_top / ji_bl is written under, and the words that say which one the desk samples.
inline constexpr const char* kSideGame = "game";
inline constexpr const char* kSideGameList = "game_list";
inline constexpr const char* kSideGameKey = "game_key";
inline bool IsDeskName(const std::string& name) {
  const std::string n = detail::Lower(name);
  return n == "ji_top" || n == "ji_bl";
}
// The side of the stage-list picture: game_list for the desk's names (the desk does not sample it), game for every other name.
inline const char* GameListSide(const std::string& name) { return IsDeskName(name) ? kSideGameList : kSideGame; }
inline std::string ListNote(const std::string& name) {
  return IsDeskName(name) ? "STAGE-LIST COPY, NOT what the desk samples (the desk samples its live key: " + detail::FileSafe(detail::Lower(name)) + "_game_key.png); " : std::string();
}
inline std::string DeskKeyNote(int weapon) { return "the desk's LIVE KEY of weapon " + std::to_string(weapon) + ": the picture the desk SAMPLES (the stage-list copy is " + std::string(kSideGameList) + ")"; }

// One atomic load while off.
inline bool Active() {
  detail::State& s = detail::S();
  if (s.state.load(std::memory_order_acquire) == 0) detail::Load();
  return s.state.load(std::memory_order_acquire) == 2;
}
inline bool Wanted(const std::string& name) {
  if (!Active()) return false;
  detail::State& s = detail::S();
  const std::string n = detail::Lower(name);
  if (s.cfg.all) {
    if (s.capped.load(std::memory_order_relaxed) || n.empty()) return false;
  } else if (std::find(s.cfg.names.begin(), s.cfg.names.end(), n) == s.cfg.names.end()) {
    return false;
  }
  const std::atomic<uint64_t>* fr = g_frame.load();
  const uint64_t now = fr ? fr->load(std::memory_order_relaxed) : 0;
  if (s.cfg.frame_end && g_plant != 4 && now >= s.cfg.frame_end) return false;
  return !s.cfg.frame || (fr && now >= s.cfg.frame);
}

// ---- decode: level 0 of an assets::Texture -> RGBA8 -------------------------------------------------------------------------------------------------------------------------------------------------
inline void Put565(uint16_t c, uint8_t* o) {
  const uint32_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
  o[0] = uint8_t((r << 3) | (r >> 2)), o[1] = uint8_t((g << 2) | (g >> 4)), o[2] = uint8_t((b << 3) | (b >> 2)), o[3] = 255;
}
inline void BcColour(const uint8_t* b, uint8_t pal[4][4], bool one_bit_alpha) {
  const uint16_t c0 = uint16_t(b[0] | b[1] << 8), c1 = uint16_t(b[2] | b[3] << 8);
  Put565(c0, pal[0]), Put565(c1, pal[1]);
  for (int k = 0; k < 3; ++k) {
    if (c0 > c1 || !one_bit_alpha) pal[2][k] = uint8_t((2 * pal[0][k] + pal[1][k]) / 3), pal[3][k] = uint8_t((pal[0][k] + 2 * pal[1][k]) / 3);
    else pal[2][k] = uint8_t((pal[0][k] + pal[1][k]) / 2), pal[3][k] = 0;
  }
  pal[2][3] = 255, pal[3][3] = (one_bit_alpha && c0 <= c1) ? 0 : 255;
}
// false + why when the texture cannot be decoded (unknown format, data shorter than level 0).
inline bool DecodeRgba(const assets::Texture& t, std::vector<uint8_t>& rgba, std::string& why) {
  using F = assets::TexFormat;
  const uint32_t w = t.width, h = t.height;
  if (!w || !h || w > 8192 || h > 8192) return why = "size " + std::to_string(w) + "x" + std::to_string(h), false;
  rgba.assign(size_t(w) * h * 4, 0);
  const uint8_t* d = t.data.data();
  const size_t n = t.data.size();
  if (t.format == F::kR8G8B8A8 || t.format == F::kB8G8R8A8) {
    if (n < size_t(w) * h * 4) return why = "data shorter than level 0", false;
    for (size_t i = 0; i < size_t(w) * h; ++i) {
      const bool bgra = t.format == F::kB8G8R8A8;
      rgba[4 * i] = d[4 * i + (bgra ? 2 : 0)], rgba[4 * i + 1] = d[4 * i + 1], rgba[4 * i + 2] = d[4 * i + (bgra ? 0 : 2)], rgba[4 * i + 3] = d[4 * i + 3];
    }
  } else if (t.format == F::kB4G4R4A4) {
    if (n < size_t(w) * h * 2) return why = "data shorter than level 0", false;
    for (size_t i = 0; i < size_t(w) * h; ++i) {
      const uint32_t v = d[2 * i] | d[2 * i + 1] << 8;
      rgba[4 * i] = uint8_t(((v >> 8) & 15) * 17), rgba[4 * i + 1] = uint8_t(((v >> 4) & 15) * 17), rgba[4 * i + 2] = uint8_t((v & 15) * 17), rgba[4 * i + 3] = uint8_t((v >> 12) * 17);
    }
  } else if (t.format == F::kBC1 || t.format == F::kBC2 || t.format == F::kBC3) {
    const size_t bs = t.format == F::kBC1 ? 8 : 16, bw = (w + 3) / 4, bh = (h + 3) / 4;
    if (n < bw * bh * bs) return why = "data shorter than level 0", false;
    for (size_t by = 0; by < bh; ++by)
      for (size_t bx = 0; bx < bw; ++bx) {
        const uint8_t* b = d + (by * bw + bx) * bs;
        const uint8_t* cb = t.format == F::kBC1 ? b : b + 8;
        uint8_t pal[4][4];
        BcColour(cb, pal, t.format == F::kBC1);
        uint8_t al[8] = {};
        if (t.format == F::kBC3) {
          al[0] = b[0], al[1] = b[1];
          for (int i = 2; i < 8; ++i) al[i] = b[0] > b[1] ? uint8_t(((8 - i) * b[0] + (i - 1) * b[1]) / 7) : i < 6 ? uint8_t(((6 - i) * b[0] + (i - 1) * b[1]) / 5) : (i == 6 ? 0 : 255);
        }
        const uint32_t ci = cb[4] | cb[5] << 8 | cb[6] << 16 | uint32_t(cb[7]) << 24;
        uint64_t ab = 0;
        if (t.format == F::kBC3)
          for (int i = 0; i < 6; ++i) ab |= uint64_t(b[2 + i]) << (8 * i);
        for (int py = 0; py < 4; ++py)
          for (int px = 0; px < 4; ++px) {
            const size_t x = bx * 4 + size_t(px), y = by * 4 + size_t(py);
            if (x >= w || y >= h) continue;
            const int k = py * 4 + px;
            uint8_t* o = &rgba[(y * w + x) * 4];
            std::memcpy(o, pal[(ci >> (2 * k)) & 3], 4);
            if (t.format == F::kBC2) o[3] = uint8_t(((b[k / 2] >> (4 * (k & 1))) & 15) * 17);
            if (t.format == F::kBC3) o[3] = al[(ab >> (3 * k)) & 7];
          }
      }
  } else {
    return why = "format " + std::to_string(int(t.format)) + " not decoded", false;
  }
  if (g_plant == 1)
    for (size_t i = 0; i < size_t(w) * h; ++i) std::swap(rgba[4 * i], rgba[4 * i + 2]);
  return true;
}

// ---- PNG (RGBA8, stored deflate blocks: no compressor needed, a dev file) ----------------------------------------------------------------------------------------------------------------------
inline uint32_t Crc32(const uint8_t* p, size_t n, uint32_t crc = 0) {
  static const std::vector<uint32_t> tab = [] {
    std::vector<uint32_t> t(256);
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  crc = ~crc;
  for (size_t i = 0; i < n; ++i) crc = tab[(crc ^ p[i]) & 255] ^ (crc >> 8);
  return ~crc;
}
inline void PutBe32(std::vector<uint8_t>& o, uint32_t v) { o.push_back(uint8_t(v >> 24)), o.push_back(uint8_t(v >> 16)), o.push_back(uint8_t(v >> 8)), o.push_back(uint8_t(v)); }
inline void PngChunk(std::vector<uint8_t>& o, const char* tag, const std::vector<uint8_t>& body) {
  PutBe32(o, uint32_t(body.size()));
  const size_t at = o.size();
  o.insert(o.end(), tag, tag + 4);
  o.insert(o.end(), body.begin(), body.end());
  PutBe32(o, Crc32(o.data() + at, o.size() - at));
}
inline std::vector<uint8_t> EncodePng(const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h) {
  std::vector<uint8_t> raw;
  raw.reserve(size_t(h) * (size_t(w) * 4 + 1));
  for (uint32_t y = 0; y < h; ++y) raw.push_back(0), raw.insert(raw.end(), rgba.begin() + size_t(y) * w * 4, rgba.begin() + size_t(y + 1) * w * 4);
  std::vector<uint8_t> z = {0x78, 0x01};
  for (size_t at = 0; at < raw.size() || at == 0;) {
    const size_t n = std::min<size_t>(65535, raw.size() - at);
    const bool last = at + n >= raw.size();
    z.push_back(last ? 1 : 0), z.push_back(uint8_t(n)), z.push_back(uint8_t(n >> 8)), z.push_back(uint8_t(~n)), z.push_back(uint8_t((~n) >> 8));
    z.insert(z.end(), raw.begin() + at, raw.begin() + at + n);
    at += n;
    if (last) break;
  }
  uint32_t a = 1, b = 0;
  for (uint8_t c : raw) a = (a + c) % 65521, b = (b + a) % 65521;
  PutBe32(z, b << 16 | a);
  std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A}, ihdr;
  PutBe32(ihdr, w), PutBe32(ihdr, h);
  ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});
  PngChunk(out, "IHDR", ihdr), PngChunk(out, "IDAT", z), PngChunk(out, "IEND", {});
  return out;
}
inline bool WritePng(const std::filesystem::path& path, const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h) {
  const std::vector<uint8_t> png = EncodePng(rgba, w, h);
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
  return bool(f);
}

inline const char* FormatName(assets::TexFormat f) {
  using F = assets::TexFormat;
  return f == F::kBC1 ? "BC1" : f == F::kBC2 ? "BC2" : f == F::kBC3 ? "BC3" : f == F::kB4G4R4A4 ? "B4G4R4A4" : f == F::kB8G8R8A8 ? "B8G8R8A8" : f == F::kR8G8B8A8 ? "R8G8B8A8" : "unknown";
}

namespace detail {
// Under S().mu: the folder, once, with a .gitignore of `*` (the folder ignores itself: captures\ is not gitignored).
inline void EnsureDir() {
  State& s = S();
  if (s.dir_ready) return;
  std::error_code ec;
  std::filesystem::create_directories(s.cfg.dir, ec);
  if (g_plant != 3) {
    std::ofstream g(s.cfg.dir / ".gitignore", std::ios::binary | std::ios::trunc);
    if (g) g << "*\n";
  }
  s.dir_ready = true;
}
inline void AppendLine(const std::string& line) {
  wwe2k14::diag::Print("%s", line.c_str());
  EnsureDir();
  std::ofstream f(S().cfg.dir / "texdump.txt", std::ios::app);
  if (f) f << line << "\n";
}
inline uint64_t ContentHash(const std::vector<uint8_t>& d) {
  uint64_t h = 1469598103934665603ull;
  for (uint8_t c : d) h = (h ^ c) * 1099511628211ull;
  return h;
}
}  // namespace detail

// Once per name, side ("ours" / "game") and picture (its bytes), at most kMaxPicsPerSide a name and side: the PNG and the text line. `note` = where it was taken (the model's label /
// the stage list). Returns true when written now; `file_out` (optional) then receives the PNG's file name (S112 PLATEEVID: the event-prop census line names it, prop_draw_census.h).
inline bool Dump(const char* side, const assets::Texture& t, const std::string& note, std::string* file_out = nullptr) {
  if (!Active()) return false;
  detail::State& s = detail::S();
  const std::string n = detail::Lower(t.name);
  char hx[24];
  std::snprintf(hx, sizeof hx, "%016llx", static_cast<unsigned long long>(detail::ContentHash(t.data)));
  std::lock_guard<std::mutex> lk(s.mu);
  if (s.cfg.all && s.capped.load()) return false;
  int& count = s.pics[n + "|" + side];
  if (count >= kMaxPicsPerSide || !s.done.insert(n + "|" + side + "|" + (g_plant == 2 ? std::string() : std::string(hx))).second) return false;
  const int k = ++count;
  detail::EnsureDir();
  if (s.cfg.all && g_plant != 5) {   // the `*` caps: pictures and PNG bytes (the PNG of a texture is w * h * 4 here: stored blocks)
    const uint64_t png_bytes = uint64_t(t.width) * t.height * 4 + 1024;
    if (s.total_pics >= s.cfg.max_pics || s.total_bytes + png_bytes > kAllMaxBytes) {
      s.capped.store(true);
      detail::AppendLine("[texdump] CAP reached: " + std::to_string(s.total_pics) + " pictures, " + std::to_string(s.total_bytes >> 20) + " MiB of PNG (cap " + std::to_string(s.cfg.max_pics) +
                         " pictures / " + std::to_string(kAllMaxBytes >> 20) + " MiB): nothing more is taken (raise --wwe2k14_tex_dump_max)");
      return false;
    }
    ++s.total_pics, s.total_bytes += png_bytes;
  }
  std::vector<uint8_t> rgba;
  std::string why;
  const std::filesystem::path png = s.cfg.dir / (detail::FileSafe(n) + "_" + side + (k > 1 ? "_" + std::to_string(k) : std::string()) + ".png");
  const bool ok = DecodeRgba(t, rgba, why) && WritePng(png, rgba, t.width, t.height);
  const std::atomic<uint64_t>* fr = g_frame.load();
  const std::string out = ok ? "-> " + png.filename().string() : "NOT WRITTEN: " + why;
  char b[640];
  std::snprintf(b, sizeof b, "[texdump] %s %s: picture %d content %s frame %llu format %s %ux%u mips %u faces %u bytes %zu %s (%s)", side, n.c_str(), k, hx,
                static_cast<unsigned long long>(fr ? fr->load(std::memory_order_relaxed) : 0), FormatName(t.format), t.width, t.height, std::max(1u, t.mips), t.faces, t.data.size(), out.c_str(),
                note.c_str());
  detail::AppendLine(b);
  if (ok && file_out) *file_out = png.filename().string();
  return ok;
}
// A name the game side could not give at a set build (not in the stage list, a failed read): one line per name and reason (a later build that has the picture still dumps it).
inline void NoteGameMissing(const std::string& name, const std::string& why) {
  if (!Active()) return;
  detail::State& s = detail::S();
  const std::string n = detail::Lower(name);
  std::lock_guard<std::mutex> lk(s.mu);
  if (s.cfg.all && why.compare(0, 10, "not in the") == 0) return;   // `*`: every texture of the model is asked; the ones the stage list never held are the rule, not news
  if (!s.done.insert(n + "|game|missing " + why).second) return;
  detail::AppendLine("[texdump] game " + n + ": NO PICTURE (" + why + ")");
}
// The draw's gate before it formats a `mat` line (front_end.cpp FrontEnd::Record): Wanted, and the name still has room for a line (with `*` every draw of the window is wanted; a full
// name then costs one lookup, not a format).
inline bool WantedMat(const std::string& name) {
  if (!Wanted(name)) return false;
  if (g_plant == 6) return true;
  detail::State& s = detail::S();
  std::lock_guard<std::mutex> lk(s.mu);
  const auto it = s.mats.find(detail::Lower(name));
  return it == s.mats.end() || it->second < kMatLinesPerName;
}
// One line per distinct draw that samples a wanted name (the shader pair and the material's constants, as the draw is fed), at most kMatLinesPerName a name.
inline void NoteMat(const std::string& name, const std::string& line) {
  if (!Active()) return;
  detail::State& s = detail::S();
  const std::string n = detail::Lower(name);
  std::lock_guard<std::mutex> lk(s.mu);
  int& have = s.mats[n];   // a count a name (S111 TEXFIND: a scan of `done` per draw is too slow with `*`)
  if (have >= kMatLinesPerName || !s.done.insert(n + "|mat|" + line).second) return;
  ++have;
  detail::AppendLine("[texdump] mat " + n + ": " + line);
}
// The desk's live key (rf_props.cpp ApplyWeaponRows): true the first time a holder shows a picture (its content hash), so the key is copied and hashed for Dump once,
// not every frame. Under the dump's own lock (the props may be built on more than one thread).
inline bool FirstKey(uint64_t holder, uint64_t hash) {
  detail::State& s = detail::S();
  std::lock_guard<std::mutex> lk(s.mu);
  return s.keys.insert({holder, hash}).second;
}

}  // namespace rdr_scene::texdump
