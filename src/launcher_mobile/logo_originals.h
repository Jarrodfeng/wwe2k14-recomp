// wwe2k14 phone launcher - S113 ANDLOGO (docs\research\s113\ANDLOGO.md; Jarrod 2026-12-02: "The originals should be named "2K14_LOGO1" and
// so on, and then yeah their original format, jpeg, PNG, whatever it was"). Each imported logo's picked file, its bytes unchanged, is kept in
// the player's files folder (UserFolder.java item "logos") as 2K14_LOGO<N>.<its own extension>. N is the logo's slot in the game's
// Create-a-Logo save, 1-20 (the number the LOGOS grid shows on its tile); the grid names it for the logo in that slot only while the slot
// holds the picture it was kept for (Print / FindFor below). A slot is only
// imported into while it is free, so an earlier 2K14_LOGO<N> there belongs to a logo that was deleted or restored away since: it is renamed
// 2K14_LOGO<N>_replaced_<stamp>.<ext>, never overwritten. Pure (std only): tools\tests\logo_phone_test.cpp runs it on the PC.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace mlauncher::logo_originals {

namespace fs = std::filesystem;

// A path as UTF-8 (never path::string(): on Windows it throws for a name outside the code page).
inline std::string Str(const fs::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}

inline std::string Stem(int slot1) { return "2K14_LOGO" + std::to_string(slot1); }

// The original kept for slot `slot1` (1-20): dir/2K14_LOGO<N>.<any extension>; empty when there is none.
inline fs::path Find(const fs::path& dir, int slot1) {
  std::error_code ec;
  const std::string stem = Stem(slot1);
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    if (!e.is_regular_file(ec)) continue;
    const fs::path n = e.path().filename();
    if (Str(n.stem()) == stem && !n.extension().empty()) return e.path();
  }
  return {};
}

// Copies `src` (the picked file) in as dir/2K14_LOGO<N><ext> (ext = ".jpeg", ".png" ...: the picked file's own). An earlier original of the
// slot is renamed first (2K14_LOGO<N>_replaced_<stamp><its ext>, then _2, _3 ... if that name is taken). Returns "" or why not; on a failure
// nothing of an earlier original is lost.
inline std::string Keep(const fs::path& src, const fs::path& dir, int slot1, const std::string& ext, const std::string& stamp) {
  std::error_code ec;
  if (!fs::is_regular_file(src, ec)) return "the picked file is gone";
  fs::create_directories(dir, ec);
  if (!fs::is_directory(dir, ec)) return "can't make the folder " + Str(dir);
  const std::string stem = Stem(slot1);
  for (fs::path old = Find(dir, slot1); !old.empty(); old = Find(dir, slot1)) {
    const std::string oext = Str(old.extension());
    fs::path aside = dir / fs::u8path(stem + "_replaced_" + stamp + oext);
    for (int k = 2; fs::exists(aside, ec) && k < 1000; ++k) aside = dir / fs::u8path(stem + "_replaced_" + stamp + "_" + std::to_string(k) + oext);
    fs::rename(old, aside, ec);
    if (ec) return "can't move the earlier " + Str(old.filename()) + " aside (" + ec.message() + ")";
  }
  const fs::path dst = dir / fs::u8path(stem + ext), part = dir / fs::u8path(stem + ext + ".part");
  fs::remove(part, ec);
  fs::copy_file(src, part, ec);
  if (ec) {
    fs::remove(part, ec);
    return "can't copy " + Str(src.filename()) + " (" + ec.message() + ")";
  }
  fs::rename(part, dst, ec);
  if (ec) {
    fs::remove(part, ec);
    return "can't name it " + Str(dst.filename()) + " (" + ec.message() + ")";
  }
  return "";
}

// ---- Which logo an original belongs to (S113 ANDLOGO review finding 5). A slot number alone does not say it: a logo deleted in the game frees
// its slot, and a logo painted there later is not the picture that 2K14_LOGO<N> was kept for. So when an import's logo is saved, its slot's
// picture print (the save's pixels, as ReadLogoSave decodes them) is recorded beside the slot (prints file: "<slot 1-20>\t<print hex>" a
// line, the newest import of a slot only), and the grid names the original only while the slot still holds that same picture.
inline uint64_t Print(const std::vector<uint8_t>& rgba, int w, int h) {
  uint64_t x = 1469598103934665603ull;  // FNV-1a 64
  auto mix = [&](uint8_t b) { x = (x ^ b) * 1099511628211ull; };
  for (int k = 0; k < 4; ++k) mix(uint8_t(uint32_t(w) >> (8 * k))), mix(uint8_t(uint32_t(h) >> (8 * k)));
  for (uint8_t b : rgba) mix(b);
  return rgba.empty() ? 0 : (x ? x : 1);
}
inline std::map<int, uint64_t> ReadPrints(const fs::path& file) {
  std::map<int, uint64_t> m;
  std::ifstream in(file);
  for (std::string l; std::getline(in, l);) {
    const size_t t = l.find('\t');
    if (t == std::string::npos) continue;
    const int slot1 = std::atoi(l.substr(0, t).c_str());
    const uint64_t p = std::strtoull(l.substr(t + 1).c_str(), nullptr, 16);
    if (slot1 >= 1 && p) m[slot1] = p;
  }
  return m;
}
// Records `print` as slot `slot1`'s imported picture (written whole through a .part file). Returns "" or why not.
inline std::string SavePrint(const fs::path& file, int slot1, uint64_t print) {
  std::map<int, uint64_t> m = ReadPrints(file);
  m[slot1] = print;
  std::error_code ec;
  const fs::path part = fs::path(file).concat(".part");
  {
    std::ofstream out(part, std::ios::trunc);
    char hex[24];
    for (const auto& [s, p] : m) std::snprintf(hex, sizeof hex, "%llx", (unsigned long long)p), out << s << '\t' << hex << '\n';
    if (!out) return "can't write " + Str(part.filename());
  }
  fs::rename(part, file, ec);
  return ec ? "can't name it " + Str(file.filename()) + " (" + ec.message() + ")" : std::string();
}
// S113 LOGODEL: forgets slot `slot1`'s recorded import (its logo was deleted); the other slots' prints are kept and the kept original
// 2K14_LOGO<N> itself stays in the player's folder (the next import into the slot moves it aside). "" or why not.
inline std::string DropPrint(const fs::path& file, int slot1) {
  std::map<int, uint64_t> m = ReadPrints(file);
  if (!m.erase(slot1)) return "";
  std::error_code ec;
  const fs::path part = fs::path(file).concat(".part");
  {
    std::ofstream out(part, std::ios::trunc);
    char hex[24];
    for (const auto& [s, p] : m) std::snprintf(hex, sizeof hex, "%llx", (unsigned long long)p), out << s << '\t' << hex << '\n';
    if (!out) return "can't write " + Str(part.filename());
  }
  fs::rename(part, file, ec);
  return ec ? "can't name it " + Str(file.filename()) + " (" + ec.message() + ")" : std::string();
}
// The original of the logo now in slot `slot1` whose picture print is `print`: Find's file when that slot's recorded import is this very
// picture, else empty (made in the game, or a later logo in a slot an imported one left).
inline fs::path FindFor(const fs::path& dir, const fs::path& prints, int slot1, uint64_t print) {
  const std::map<int, uint64_t> m = ReadPrints(prints);
  const auto it = m.find(slot1);
  return print && it != m.end() && it->second == print ? Find(dir, slot1) : fs::path();
}

}  // namespace mlauncher::logo_originals
