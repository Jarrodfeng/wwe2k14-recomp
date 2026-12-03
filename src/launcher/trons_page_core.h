// wwe2k14 - S114 TRONSPHONE: the rules behind the phone launcher's MODS > TRONS page (src\launcher_mobile\trons_page.inc draws it).
// Portable, std only, no disk: the roster a page lists (which superstars have a custom tron), the search, the badge, the labels of the
// preview card, which video PLAY plays, and the picker's purpose tag. The files themselves go through src\tron_files_core.h (a
// replacement) and src\tron_slots_ui_core.h (a custom tron slot), the PC launcher's rules. Host unit: tools\tests\trons_page_test.cpp.
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace wwe2k14::trons_page {

// One superstar as the page knows him: his id, his name, the titantron number his entrance plays (the launchers' rule: the id table's
// titantron, else his own id; several can share one, The Shield 403).
struct Wrestler {
  int id = 0;
  std::string name;
  int tron = 0;
};
// One roster row: the superstar, his tron, whether it has a custom video (a replacement file for that number) and its extension, and the
// other superstars that play the same tron (a replacement changes theirs too).
struct Row {
  int id = 0;
  std::string name;
  int tron = 0;
  bool custom = false;
  std::string ext;          // the replacement's extension (".mp4", ".alpha.mov", ".bik2"); "" when none
  std::vector<int> shared;  // the other superstars' ids with the same tron (by name)
};

inline std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
inline std::string Trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

// The rows, by name (case-insensitive, then id). `replaced` = tron number -> the replacement's extension (tron_files::Overrides).
// A superstar with no name is left out.
inline std::vector<Row> BuildRoster(const std::vector<Wrestler>& ws, const std::map<int, std::string>& replaced) {
  std::vector<Row> rows;
  for (const Wrestler& w : ws) {
    if (w.name.empty()) continue;
    Row r;
    r.id = w.id, r.name = w.name, r.tron = w.tron;
    const auto it = replaced.find(w.tron);
    r.custom = it != replaced.end();
    if (r.custom) r.ext = it->second;
    rows.push_back(std::move(r));
  }
  std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
    const std::string la = Lower(a.name), lb = Lower(b.name);
    return la != lb ? la < lb : a.id < b.id;
  });
  for (Row& r : rows)
    for (const Row& o : rows)
      if (o.id != r.id && o.tron == r.tron) r.shared.push_back(o.id);
  return rows;
}

// The search (the PC launcher's TRONS list rule): the name holds the text (any case), or the id / the tron number starts with it.
// An empty (or blank) query matches every row.
inline bool Matches(const Row& r, const std::string& query) {
  const std::string q = Lower(Trim(query));
  if (q.empty()) return true;
  return Lower(r.name).find(q) != std::string::npos || std::to_string(r.id).rfind(q, 0) == 0 || std::to_string(r.tron).rfind(q, 0) == 0;
}
// The rows shown: indices into `rows`, in their order. `custom_only` = only the superstars with a custom tron.
inline std::vector<int> Filter(const std::vector<Row>& rows, const std::string& query, bool custom_only) {
  std::vector<int> out;
  for (size_t i = 0; i < rows.size(); ++i)
    if ((!custom_only || rows[i].custom) && Matches(rows[i], query)) out.push_back(int(i));
  return out;
}
inline int CountCustom(const std::vector<Row>& rows) {
  int n = 0;
  for (const Row& r : rows) n += r.custom ? 1 : 0;
  return n;
}

// The row's badge: CUSTOM when his tron has a video of yours, else DEFAULT (the game's own).
inline const char* Badge(bool custom) { return custom ? "CUSTOM" : "DEFAULT"; }

// ---------------------------------------------------------------- the preview card's labels
// ".mp4" -> "MP4", ".alpha.mov" -> "MOV (ALPHA)", ".bik2" -> "BINK 2"; "" -> "".
inline std::string FormatLabel(const std::string& ext) {
  std::string e = Lower(ext);
  const bool alpha = e.rfind(".alpha.", 0) == 0;
  if (alpha) e = e.substr(6);
  if (e == ".bik2") return "BINK 2";
  if (e.size() < 2 || e[0] != '.') return "";
  std::string u = e.substr(1);
  for (char& c : u) c = char(std::toupper(static_cast<unsigned char>(c)));
  return alpha ? u + " (ALPHA)" : u;
}
// "1280 x 720"; "" when not known.
inline std::string SizeLabel(int w, int h) {
  if (w <= 0 || h <= 0) return "";
  return std::to_string(w) + " x " + std::to_string(h);
}
// "0:10", "1:05", "12:00" (rounded to the second); "" when not known.
inline std::string LengthLabel(double seconds) {
  if (!(seconds > 0)) return "";
  const long s = std::lround(seconds);
  char b[32];
  std::snprintf(b, sizeof b, "%ld:%02ld", s / 60, s % 60);
  return b;
}
// "TRON 343", with "(shared with N others)" when shared: the card's identification line.
inline std::string TronLine(int tron, size_t shared) {
  std::string s = "TRON " + std::to_string(tron);
  if (shared == 1) s += "  (shared with 1 other)";
  else if (shared > 1) s += "  (shared with " + std::to_string(shared) + " others)";
  return s;
}

// ---------------------------------------------------------------- what PLAY plays
// The custom video when the number has one (a .bik2 has no decoder in the launcher: it plays in the game only), else the stock tron's
// preview (the TRON PREVIEWS' NNN.mp4 / NNN.alpha.mp4, made by BUILD TRON PREVIEWS or the PC's export zip), else nothing.
enum class Source { kNone, kCustom, kStock, kBinkOnly };
struct Preview {
  Source source = Source::kNone;
  std::string why;  // shown when nothing can play
};
inline Preview PickPreview(const std::string& custom_ext, bool stock_preview) {
  Preview p;
  if (!custom_ext.empty()) {
    if (Lower(custom_ext) == ".bik2") p.source = Source::kBinkOnly, p.why = "A Bink 2 video plays in the game only.";
    else p.source = Source::kCustom;
    return p;
  }
  if (stock_preview) p.source = Source::kStock;
  else p.why = "No preview yet: BUILD TRON PREVIEWS (below) makes them.";
  return p;
}

// ---------------------------------------------------------------- the picker's purpose (travels with the picked video and comes back)
// "@add" = a new custom tron (its own slot); "@tron:N" = the video for tron N (a superstar's, or a custom tron's new video); "@refill:N" =
// the video again for custom tron N (its name is kept, its video was gone).
struct Purpose {
  enum Kind { kNone, kAdd, kAssign, kRefill } kind = kNone;
  int tron = -1;
};
inline std::string PurposeTag(const Purpose& p) {
  switch (p.kind) {
    case Purpose::kAdd: return "@add";
    case Purpose::kAssign: return "@tron:" + std::to_string(p.tron);
    case Purpose::kRefill: return "@refill:" + std::to_string(p.tron);
    default: return "";
  }
}
inline Purpose ParsePurpose(const std::string& tag) {
  Purpose p;
  auto num = [&](size_t at) {
    const std::string s = tag.substr(at);
    if (s.empty() || s.size() > 6 || !std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; })) return -1;
    return std::atoi(s.c_str());
  };
  if (tag == "@add") p.kind = Purpose::kAdd;
  else if (tag.rfind("@tron:", 0) == 0 && (p.tron = num(6)) >= 0) p.kind = Purpose::kAssign;
  else if (tag.rfind("@refill:", 0) == 0 && (p.tron = num(8)) >= 0) p.kind = Purpose::kRefill;
  else p.tron = -1;
  return p;
}

// A picked video's file name without its extension(s): a new custom tron's first name.
inline std::string NameFromFile(const std::string& file) {
  std::string n = file;
  const size_t slash = n.find_last_of("/\\");
  if (slash != std::string::npos) n = n.substr(slash + 1);
  const std::string l = Lower(n);
  for (const char* e : {".alpha.mp4", ".alpha.mov", ".alpha.mkv", ".mp4", ".mov", ".mkv", ".bik2"}) {
    const std::string x = e;
    if (l.size() > x.size() && l.compare(l.size() - x.size(), x.size(), x) == 0) return n.substr(0, n.size() - x.size());
  }
  const size_t dot = n.rfind('.');
  return dot == std::string::npos || dot == 0 ? n : n.substr(0, dot);
}

}  // namespace wwe2k14::trons_page
