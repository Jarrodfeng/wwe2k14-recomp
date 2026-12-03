// wwe2k14 launcher - S113 LOGOWRITE (docs\research\s113\LOGOWRITE.md): pictures written straight into the Create-a-Logo save
// (00PaintTool.pt\SaveData.Dat) the way the game writes its own logos, so an import needs no game run. Both launchers use it (the PC's
// Mods -> Logos, src\launcher\app\logos.inc; the phone's MODS > LOGOS, src\launcher_mobile\logos_group.inc). Format: docs\systems\save_logos.md.
//
// What the game derives and this file computes the same way (LOGOWRITE section 1): each slot's sum (stored at slot +0x50464) and the
// file's trailing word (the header words plus every slot's sum), the save date (UTC, with the weekday), the time stamp in the creation
// header, the header's constants, the 256-colour palette copy the other modes read, and the 4 "ZLIB" blocks of the save device.
// The game checks one thing when its Create-a-Logo grid loads the file: the header words and the trailing word against the sums. A file
// that fails makes the game say the logo data is damaged and offer to start a new one (every logo lost). So WriteLogosSafely checks the
// save before it touches it, backs it up, writes beside it and renames, reads it back, runs the same check, and puts the backup back when
// the check fails. The game must be closed (it holds the whole file in memory and its next save rewrites it): the callers refuse while it runs.
//
// Needs stb_image.h included before this header (logo_save_core.h's rule: ReadLogoBlob inflates with it; LoadLogoPicture decodes with it).

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unordered_map>
#include <vector>

#include "../importer/deflate.h"  // ZlibCompress: a standard zlib stream (the game inflates any)
#include "../logo_fit.h"          // FitContain: the picture inside the square at its own shape
#include "logo_save_core.h"
#include "logo_slots_run.h"  // S113 LOGOSLOTS-F: WithLogoSlots, BackupBeforeLogoSlots (both launchers)

namespace launcher {

inline constexpr uint32_t kLogoMagic = 0x02A78E9A;            // blob word 0 (the game's file check wants it)
inline constexpr uint32_t kLogoVersion = 7;                   // blob word 1
inline constexpr size_t kLogoTrailerAt = kLogoBlobBytes - 4;  // the trailing word
inline constexpr size_t kLogoBlocks = 4;                      // the game writes the blob as 4 equal "ZLIB" blocks
inline constexpr const char* kNoLogoFileText =
    "Open CREATIONS > LOGO in the game once and answer YES when it offers to create the Custom Logo data, then come back. "
    "Nothing was imported.";

namespace logo_write {
inline uint32_t Be16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
inline void Put32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
inline void Put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }
inline void PutLe32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v), p[1] = uint8_t(v >> 8), p[2] = uint8_t(v >> 16), p[3] = uint8_t(v >> 24); }
inline uint8_t* Slot(std::vector<uint8_t>& b, int i) { return b.data() + kLogoHeaderBytes + size_t(i) * kLogoSlotBytes; }
inline const uint8_t* Slot(const std::vector<uint8_t>& b, int i) { return b.data() + kLogoHeaderBytes + size_t(i) * kLogoSlotBytes; }
inline std::tm Utc(std::time_t t) {
  std::tm tm{};
#if defined(_WIN32)
  gmtime_s(&tm, &t);
#else
  gmtime_r(&t, &tm);
#endif
  return tm;
}
}  // namespace logo_write

// The game's slot sum (stored at slot +0x50464): a 32-bit add, wrapping, of the slot's words +0x00..+0x2C and +0x38..+0x44, its bytes
// +0x30..+0x37 sign-extended, every word of the 256x256 ARGB buffer (+0x48), the colour-mapped TGA header's fields (+0x40048), the 256
// palette words (+0x4005C), every byte of the 64 KB index plane (+0x4045C) and the date (+0x5045C: the year word and 6 bytes). The stored
// sum itself is not in it. (LOGOWRITE section 1a; proved against the game's own files by tools\tests\logo_write_test.cpp.)
inline uint32_t LogoSlotSum(const uint8_t* s) {
  using logo_core::Be32;
  using logo_write::Be16;
  uint32_t t = 0;
  for (size_t o = 0x00; o <= 0x2C; o += 4) t += Be32(s + o);
  for (size_t o = 0x38; o <= 0x44; o += 4) t += Be32(s + o);
  for (size_t o = 0x30; o < 0x38; ++o) t += uint32_t(int32_t(int8_t(s[o])));
  for (size_t o = 0x48; o < 0x40048; o += 4) t += Be32(s + o);
  const uint8_t* g = s + 0x40048;
  for (const int o : {0, 1, 2, 7, 16, 17}) t += g[o];
  for (const int o : {3, 5, 8, 10, 12, 14, 18}) t += Be16(g + o);
  for (size_t o = 0x4005C; o < 0x4045C; o += 4) t += Be32(s + o);
  for (size_t o = 0x4045C; o < 0x5045C; ++o) t += s[o];
  t += Be16(s + 0x5045C);
  for (size_t o = 0x5045E; o < 0x50464; ++o) t += s[o];
  return t;
}

// The file's trailing word as the game computes it: the two header words plus every slot's sum (from its bytes, used or free).
inline uint32_t LogoTotal(const std::vector<uint8_t>& b) {
  uint32_t t = logo_core::Be32(b.data()) + logo_core::Be32(b.data() + 4);
  const int n = LogoSlotCount(b.size());  // (S113 LOGOSLOTS: the file's own count)
  for (int i = 0; i < n; ++i) t += LogoSlotSum(logo_write::Slot(b, i));
  return t;
}
inline void LogoTrailer(std::vector<uint8_t>& b) { logo_write::Put32(b.data() + b.size() - 4, LogoTotal(b)); }

// The game's own file check (its Create-a-Logo grid runs it on load) plus each slot in `slots`: its stored sum equals its bytes' sum.
// "" = passes, else what failed.
inline std::string CheckLogoBlob(const std::vector<uint8_t>& b, const std::vector<int>& slots) {
  using logo_core::Be32;
  const int n = LogoSlotCount(b.size());
  if (!n) return "the logo save is " + std::to_string(b.size()) + " bytes, not a whole number of logo slots";
  if (Be32(b.data()) != kLogoMagic || Be32(b.data() + 4) != kLogoVersion) return "the logo save's header words are not the game's";
  if (Be32(b.data() + b.size() - 4) != LogoTotal(b)) return "the logo save's trailing word does not match its contents";
  for (const int i : slots) {
    if (i < 0 || i >= n) return "slot " + std::to_string(i + 1) + " is out of range";
    if (Be32(logo_write::Slot(b, i) + 0x50464) != LogoSlotSum(logo_write::Slot(b, i)))
      return "logo " + std::to_string(i + 1) + "'s stored sum does not match its contents";
  }
  return "";
}

// The 256-colour copy the other modes read (Create a Superstar, Championship, Arena: palette[index]). Exact when the picture has 256
// colours or fewer; otherwise our median cut over A, R, G, B (each box split at its widest channel's weighted median, entry = the box's
// weighted mean) and each pixel takes its nearest entry. Nothing in the game compares this copy with the ARGB picture (LOGOWRITE section 5).
struct LogoPalette {
  std::array<uint32_t, 256> argb{};  // ARGB words, unused entries 0
  std::vector<uint8_t> index;        // one per pixel
  int used = 0;
  bool exact = false;
};
inline LogoPalette MakeLogoPalette(const std::vector<uint32_t>& px) {
  LogoPalette p;
  p.index.resize(px.size());
  std::unordered_map<uint32_t, uint32_t> count;
  std::vector<uint32_t> order;  // the distinct colours, first seen first
  for (const uint32_t c : px)
    if (count[c]++ == 0) order.push_back(c);
  std::unordered_map<uint32_t, uint8_t> to;
  if (order.size() <= 256) {
    for (size_t k = 0; k < order.size(); ++k) p.argb[k] = order[k], to[order[k]] = uint8_t(k);
    p.used = int(order.size()), p.exact = true;
  } else {
    struct Col {
      uint32_t c, n;
    };
    std::vector<Col> cols;
    cols.reserve(order.size());
    for (const uint32_t c : order) cols.push_back({c, count[c]});
    auto chan = [](uint32_t c, int k) { return int((c >> (24 - 8 * k)) & 255u); };  // k: 0 A, 1 R, 2 G, 3 B
    struct Range {
      size_t a, b;
    };
    std::vector<Range> boxes{{0, cols.size()}};
    while (boxes.size() < 256) {
      int best = -1, best_k = 0, best_span = 0;
      for (size_t bi = 0; bi < boxes.size(); ++bi) {
        if (boxes[bi].b - boxes[bi].a < 2) continue;
        for (int k = 0; k < 4; ++k) {
          int lo = 255, hi = 0;
          for (size_t i = boxes[bi].a; i < boxes[bi].b; ++i) lo = std::min(lo, chan(cols[i].c, k)), hi = std::max(hi, chan(cols[i].c, k));
          if (hi - lo > best_span) best = int(bi), best_k = k, best_span = hi - lo;
        }
      }
      if (best < 0) break;
      const Range r = boxes[size_t(best)];
      std::sort(cols.begin() + std::ptrdiff_t(r.a), cols.begin() + std::ptrdiff_t(r.b),
                [&](const Col& x, const Col& y) { return chan(x.c, best_k) < chan(y.c, best_k); });
      uint64_t total = 0, run = 0;
      for (size_t i = r.a; i < r.b; ++i) total += cols[i].n;
      size_t m = r.a + 1;
      for (size_t i = r.a; i + 1 < r.b; ++i) {
        run += cols[i].n;
        m = i + 1;
        if (run * 2 >= total) break;
      }
      boxes[size_t(best)] = {r.a, m};
      boxes.push_back({m, r.b});
    }
    for (size_t bi = 0; bi < boxes.size(); ++bi) {
      uint64_t sum[4] = {0, 0, 0, 0}, n = 0;
      for (size_t i = boxes[bi].a; i < boxes[bi].b; ++i) {
        for (int k = 0; k < 4; ++k) sum[k] += uint64_t(chan(cols[i].c, k)) * cols[i].n;
        n += cols[i].n;
      }
      uint32_t c = 0;
      for (int k = 0; k < 4; ++k) c = c << 8 | uint32_t(n ? (sum[k] + n / 2) / n : 0);
      p.argb[bi] = c;
    }
    p.used = int(boxes.size());
    for (const uint32_t c : order) {
      int best = 0;
      int64_t best_d = -1;
      for (int e = 0; e < p.used; ++e) {
        int64_t d = 0;
        for (int k = 0; k < 4; ++k) {
          const int64_t x = chan(c, k) - chan(p.argb[size_t(e)], k);
          d += x * x;
        }
        if (best_d < 0 || d < best_d) best = e, best_d = d;
      }
      to[c] = uint8_t(best);
    }
  }
  for (size_t i = 0; i < px.size(); ++i) p.index[i] = to[px[i]];
  return p;
}

// One slot of `blob` made as the game makes a logo painted on a free slot and accepted at `now` (LOGOWRITE sections 1b-1c, 3): used 1,
// header word 7, the time stamp (u64 seconds since 1970 at +0x28), the bytes +0x30 / +0x34 = 1, size x size, the ARGB picture (packed, the
// rest of the buffer 0), the TGA header, palette and index plane, the UTC date with weekday + 1, and the slot sum. `rgba` = size x size
// straight-alpha RGBA. The caller updates the trailing word (LogoTrailer). "" or the reason.
inline std::string WriteLogoSlot(std::vector<uint8_t>& blob, int i, const std::vector<uint8_t>& rgba, int size, std::time_t now) {
  using logo_write::Put16;
  using logo_write::Put32;
  const int count = LogoSlotCount(blob.size());
  if (!count) return "the logo save has an unexpected size";
  if (i < 0 || i >= count) return "no logo slot " + std::to_string(i + 1);
  if (size != 128 && size != 256) return "a logo is 128 or 256 pixels";
  const size_t n = size_t(size) * size_t(size);
  if (rgba.size() != n * 4) return "the picture is not " + std::to_string(size) + "x" + std::to_string(size);
  uint8_t* s = logo_write::Slot(blob, i);
  std::memset(s, 0, kLogoSlotBytes);
  Put32(s, 1);
  Put32(s + 0x08, kLogoVersion);
  const uint64_t secs = uint64_t(int64_t(now));
  Put32(s + 0x28, uint32_t(secs >> 32)), Put32(s + 0x2C, uint32_t(secs));
  s[0x30] = 1, s[0x34] = 1;
  Put32(s + 0x40, uint32_t(size)), Put32(s + 0x44, uint32_t(size));
  std::vector<uint32_t> px(n);
  for (size_t p = 0; p < n; ++p) {
    px[p] = uint32_t(rgba[p * 4 + 3]) << 24 | uint32_t(rgba[p * 4]) << 16 | uint32_t(rgba[p * 4 + 1]) << 8 | rgba[p * 4 + 2];
    Put32(s + 0x48 + p * 4, px[p]);
  }
  uint8_t* g = s + 0x40048;  // colour-mapped TGA: map type 1, image type 1, 256 entries of 32 bits, size x size, 8 bits a pixel
  g[1] = 1, g[2] = 1, g[7] = 32, g[16] = 8;
  Put16(g + 5, 256), Put16(g + 12, uint32_t(size)), Put16(g + 14, uint32_t(size));
  const LogoPalette pal = MakeLogoPalette(px);
  for (size_t k = 0; k < 256; ++k) Put32(s + 0x4005C + k * 4, pal.argb[k]);
  std::memcpy(s + 0x4045C, pal.index.data(), n);
  const std::tm tm = logo_write::Utc(now);
  Put16(s + 0x5045C, uint32_t(tm.tm_year + 1900));
  s[0x5045E] = uint8_t(tm.tm_mon + 1), s[0x5045F] = uint8_t(tm.tm_mday), s[0x50460] = uint8_t(tm.tm_hour);
  s[0x50461] = uint8_t(tm.tm_min), s[0x50462] = uint8_t(tm.tm_sec), s[0x50463] = uint8_t(tm.tm_wday + 1);
  Put32(s + 0x50464, LogoSlotSum(s));
  return "";
}

// The blob as the game's file: 4 equal blocks, each "ZLIB", the bytes 12 30 00 00, the packed and full sizes (little-endian), a zlib
// stream. Written beside `file` and renamed over it, so a write that stops half way leaves the old file. "" or the reason.
inline std::string WriteLogoFile(const fs::path& file, const std::vector<uint8_t>& blob) {
  if (!LogoSlotCount(blob.size())) return "the logo save has an unexpected size";
  const size_t part = blob.size() / kLogoBlocks;
  std::vector<uint8_t> out;
  for (size_t k = 0; k < kLogoBlocks; ++k) {
    const size_t a = part * k, b = k + 1 == kLogoBlocks ? blob.size() : a + part;
    const std::vector<uint8_t> z = importer::deflate::ZlibCompress(std::vector<uint8_t>(blob.begin() + std::ptrdiff_t(a), blob.begin() + std::ptrdiff_t(b)));
    uint8_t h[16] = {'Z', 'L', 'I', 'B', 0x12, 0x30, 0, 0};
    logo_write::PutLe32(h + 8, uint32_t(z.size())), logo_write::PutLe32(h + 12, uint32_t(b - a));
    out.insert(out.end(), h, h + 16);
    out.insert(out.end(), z.begin(), z.end());
  }
  fs::path tmp = file;
  tmp += ".tmp";
  std::error_code ec;
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
    if (!f) {
      f.close();
      fs::remove(tmp, ec);
      return "can't write the logo save";
    }
  }
  if (fs::file_size(tmp, ec) != out.size()) {
    fs::remove(tmp, ec);
    return "the logo save was not written whole";
  }
  fs::rename(tmp, file, ec);
  if (ec) {
    fs::remove(tmp, ec);
    return "can't replace the logo save (" + ec.message() + ")";
  }
  return "";
}

// A picture file (PNG; the phone hands over the PNG Android made) as size x size RGBA fitted inside the square at its own shape,
// see-through around it (logo_fit.h FitContain). False with `err`.
inline bool LoadLogoPicture(const fs::path& file, int size, std::vector<uint8_t>& rgba, std::string& err) {
  std::ifstream in(file, std::ios::binary);
  const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (bytes.empty()) return err = "can't read the picture", false;
  int w = 0, h = 0, n = 0;
  unsigned char* px = stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &n, 4);
  if (!px) return err = "can't read the picture (not a PNG?)", false;
  rgba = wwe2k14::logo_fit::FitContain(px, w, h, size, size);
  stbi_image_free(px);
  if (rgba.empty()) return err = "can't scale the picture", false;
  return true;
}

struct LogoPicture {
  int slot = 0;               // 0-based, a free slot of the file (LogoSlotCount bounds it)
  int size = 256;             // 128 or 256
  std::vector<uint8_t> rgba;  // size x size RGBA (LoadLogoPicture)
  fs::path from;              // the picked file (for the messages)
};
struct LogoWriteResult {
  bool ok = false;
  int written = 0;
  std::string detail;  // what happened, for the player
  fs::path backup;     // the backup made before the write (empty: none made)
};

// ---- S113 LOGODEL (docs\research\s113\LOGODEL.md): a logo deleted as the game's own grid DELETE deletes it.
// The game resets the ONE slot in place to a fresh slot and marks it changed (sub_833AF570 -> sub_833D0C28); no other slot moves (the only
// whole-slot copy is the COPY command's). Its next save stamps the changed slot's date and stores its sum (sub_833D0D10). So a freed slot is:
// all zero, +0x08 = 7, byte +0x30 = 1, the UTC date of the delete with weekday + 1, the slot sum; every other slot stays byte for byte. The
// game does not check whether a superstar, title or arena wears the logo before it deletes it, and neither does this. The caller updates the
// trailing word (LogoTrailer). "" or the reason.
inline std::string FreeLogoSlot(std::vector<uint8_t>& blob, int i, std::time_t now) {
  using logo_write::Put16;
  using logo_write::Put32;
  const int count = LogoSlotCount(blob.size());  // (S113 LOGOSLOTS: the file's own count)
  if (!count) return "the logo save has an unexpected size";
  if (i < 0 || i >= count) return "no logo slot " + std::to_string(i + 1);
  uint8_t* s = logo_write::Slot(blob, i);
  std::memset(s, 0, kLogoSlotBytes);
  Put32(s + 0x08, kLogoVersion);
  s[0x30] = 1;
  const std::tm tm = logo_write::Utc(now);
  Put16(s + 0x5045C, uint32_t(tm.tm_year + 1900));
  s[0x5045E] = uint8_t(tm.tm_mon + 1), s[0x5045F] = uint8_t(tm.tm_mday), s[0x50460] = uint8_t(tm.tm_hour);
  s[0x50461] = uint8_t(tm.tm_min), s[0x50462] = uint8_t(tm.tm_sec), s[0x50463] = uint8_t(tm.tm_wday + 1);
  Put32(s + 0x50464, LogoSlotSum(s));
  return "";
}

// S113 LOGOSLOTS: the blob grown to `slots` slots (a stock 20-slot file made ready for a game that takes more). The old slots keep every
// byte; each new slot is a fresh slot as the game's own new file holds it: its new-file init (sub_833D0978) clears the slot and sets
// creation header word 0 = 7 and byte +0x30 = 1, the fresh-file path marks every slot changed (sub_833AFC90) and its save then dates and
// sums each changed slot (sub_833D0D10). That is FreeLogoSlot's slot, dated `now`. Then the trailing word. "" or the reason.
// Called by WriteLogosSafely when an import needs a slot past the file's count and the launcher's logo slot setting allows it (grow_to,
// S113 LOGOSLOTS-F): a game at 20 (an older version of the recomp, a 360) cannot open a grown file (LOGOSLOTS-A: its boot reader copies the
// whole file unbounded), so every start of ours takes at least the file's count (logo_slots_run.h PrepareLogoSlotsRun).
inline std::string UpgradeLogoBlob(std::vector<uint8_t>& blob, int slots, std::time_t now) {
  const int n = LogoSlotCount(blob.size());
  if (!n) return "the logo save has an unexpected size";
  if (slots < n || slots > kLogoSlotsMax) return "can't grow " + std::to_string(n) + " logo slots to " + std::to_string(slots);
  if (slots == n) return "";
  blob.insert(blob.end() - 4, size_t(slots - n) * kLogoSlotBytes, uint8_t(0));
  for (int i = n; i < slots; ++i)
    if (const std::string e = FreeLogoSlot(blob, i, now); !e.empty()) return e;
  LogoTrailer(blob);
  return "";
}

// The safety path for a changed `blob` (already checked), used by every write (WriteLogosSafely, DeleteLogosSafely): a backup of the save
// under `backup_root` first, the file written beside the save and renamed over it, read back and run through the game's check plus each of
// `slots`; on a failed read-back the backup's logo file is put back at once. `fail` starts each failure text ("Not imported", "Not deleted").
// "" = written, else the player's text; `backup` = the backup made. test_fault 1 (the tests only) damages the written file before the
// read-back, to prove the put-back.
inline std::string CommitLogoBlob(const fs::path& backup_root, const LogoSave& save, const std::vector<uint8_t>& blob, const std::vector<int>& slots,
                                  const std::string& why, const std::string& fail, fs::path& backup, int test_fault = 0) {
  fs::path made;
  if (const std::string e = MakeBackupIn(backup_root, save.title_dir, why, &made); !e.empty())
    return fail + ": the backup failed (" + e + "); nothing was changed.";
  backup = made;
  if (const std::string e = WriteLogoFile(save.file, blob); !e.empty()) return fail + ": " + e + ". Your logo save was not changed.";
  if (test_fault == 1) {  // (the test's damaged write: one byte of the first block's stream flipped)
    std::fstream f(save.file, std::ios::binary | std::ios::in | std::ios::out);
    f.seekg(40);
    const int c = f.get();
    f.seekp(40);
    f.put(char(c ^ 0x5A));
  }
  std::vector<uint8_t> back;
  std::string rerr;
  const std::string bad = !ReadLogoBlob(save.file, back, rerr) ? rerr
                          : back != blob                       ? "the file read back differs from what was written"
                                                               : CheckLogoBlob(back, slots);
  if (bad.empty()) return "";
  std::error_code ec;
  const fs::path saved = made / kTitleId / fs::relative(save.file, save.title_dir, ec);
  if (!ec) fs::copy_file(saved, save.file, fs::copy_options::overwrite_existing, ec);
  std::ifstream x(saved, std::ios::binary), y(save.file, std::ios::binary);
  const bool same = !ec && std::string((std::istreambuf_iterator<char>(x)), {}) == std::string((std::istreambuf_iterator<char>(y)), {});
  return fail + ": the written logo save failed the game's check when read back (" + bad + "). " +
         (same ? std::string("Your logo save was put back from the backup.")
               : "Putting the backup back FAILED: restore the newest backup below before you play.");
}

// The whole import: the save checked as the game checks it, every picture written into its free slot (of the file's own count), the
// trailing word recomputed, the file written through CommitLogoBlob (backup, write beside and rename, read back and check, put back on a
// failure). `test_fault` = 1 (logo_write_test.cpp only) damages the written file before the read-back, to prove the put-back.
// `grow_to` (S113 LOGOSLOTS-F: the launcher's logo slot setting): when a picture's slot lies past the file's own count and within grow_to,
// the blob is first grown to grow_to slots (UpgradeLogoBlob: every old byte kept) and the grown file is what goes through CommitLogoBlob
// (the backup first holds the smaller file). 0 = never grow.
inline LogoWriteResult WriteLogosSafely(const fs::path& backup_root, const LogoSave& save, const std::vector<LogoPicture>& pics,
                                        std::time_t now, int test_fault = 0, int grow_to = 0) {
  LogoWriteResult r;
  if (!save.logos_file) return r.detail = kNoLogoFileText, r;
  std::vector<uint8_t> blob;
  std::string err;
  if (!ReadLogoBlob(save.file, blob, err)) return r.detail = "Can't read your logo save (" + err + "); nothing was changed.", r;
  if (const std::string e = CheckLogoBlob(blob, {}); !e.empty())
    return r.detail = "Your logo save does not pass the game's own check (" + e + "); nothing was changed.", r;
  const int had = LogoSlotCount(blob.size());
  int need = 0;
  for (const LogoPicture& p : pics) need = std::max(need, p.slot + 1);
  const bool grow = need > had && need <= grow_to;
  if (grow)
    if (const std::string e = UpgradeLogoBlob(blob, grow_to, now); !e.empty()) return r.detail = "Not imported: " + e + "; nothing was changed.", r;
  std::vector<int> slots;
  for (const LogoPicture& p : pics) {
    if (p.slot < 0 || p.slot >= LogoSlotCount(blob.size()) || logo_core::Be32(logo_write::Slot(blob, p.slot)) != 0 ||
        std::find(slots.begin(), slots.end(), p.slot) != slots.end())
      return r.detail = "Logo slot " + std::to_string(p.slot + 1) + " is not free; nothing was changed.", r;
    if (const std::string e = WriteLogoSlot(blob, p.slot, p.rgba, p.size, now); !e.empty())
      return r.detail = "Not imported: " + e + "; nothing was changed.", r;
    slots.push_back(p.slot);
  }
  LogoTrailer(blob);
  if (const std::string e = CheckLogoBlob(blob, slots); !e.empty()) return r.detail = "Not imported (" + e + "); nothing was changed.", r;
  const std::string why = grow ? "before logo import (logo file grown to " + std::to_string(grow_to) + " slots)" : std::string("before logo import");
  if (const std::string e = CommitLogoBlob(backup_root, save, blob, slots, why, "Not imported", r.backup, test_fault); !e.empty())
    return r.detail = e, r;
  r.ok = true, r.written = int(slots.size());
  for (const LogoPicture& p : pics)
    r.detail += "Logo " + std::to_string(p.slot + 1) + " (" + logo_core::Str(p.from.filename()) + "): written, " + std::to_string(p.size) +
                "x" + std::to_string(p.size) + "\n";
  if (grow)
    r.detail += "Your logo file now has " + std::to_string(grow_to) + " slots (it had " + std::to_string(had) +
                "): an older version of the recomp or a 360 cannot open it (it can crash at start). The backup made first holds the " +
                std::to_string(had) + "-slot file.\n";
  return r;
}

// DELETE LOGO: each slot in `slots` (0-based, used) freed in place (FreeLogoSlot), the trailing word recomputed, the file written through
// CommitLogoBlob. Every other logo keeps its slot and its bytes. `written` = the slots freed.
inline LogoWriteResult DeleteLogosSafely(const fs::path& backup_root, const LogoSave& save, const std::vector<int>& slots, std::time_t now,
                                         int test_fault = 0) {
  LogoWriteResult r;
  if (!save.logos_file) return r.detail = "There is no logo save yet: nothing to delete.", r;
  std::vector<uint8_t> blob;
  std::string err;
  if (!ReadLogoBlob(save.file, blob, err)) return r.detail = "Can't read your logo save (" + err + "); nothing was changed.", r;
  if (const std::string e = CheckLogoBlob(blob, {}); !e.empty())
    return r.detail = "Your logo save does not pass the game's own check (" + e + "); nothing was changed.", r;
  std::vector<int> done;
  for (const int i : slots) {
    if (i < 0 || i >= LogoSlotCount(blob.size()) || logo_core::Be32(logo_write::Slot(blob, i)) == 0 ||
        std::find(done.begin(), done.end(), i) != done.end())
      return r.detail = "Logo " + std::to_string(i + 1) + " is not in your save; nothing was changed.", r;
    if (const std::string e = FreeLogoSlot(blob, i, now); !e.empty()) return r.detail = "Not deleted: " + e + "; nothing was changed.", r;
    done.push_back(i);
  }
  if (done.empty()) return r.detail = "Nothing to delete.", r;
  LogoTrailer(blob);
  if (const std::string e = CheckLogoBlob(blob, done); !e.empty()) return r.detail = "Not deleted (" + e + "); nothing was changed.", r;
  if (const std::string e = CommitLogoBlob(backup_root, save, blob, done, "before logo delete", "Not deleted", r.backup, test_fault); !e.empty())
    return r.detail = e, r;
  r.ok = true, r.written = int(done.size());
  for (const int i : done) r.detail += "Logo " + std::to_string(i + 1) + ": deleted, its slot is free. The other logos keep their places.\n";
  return r;
}

}  // namespace launcher
