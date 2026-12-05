// S112 SMALLREPEATS (8c; docs\research\s112\SMALLREPEATS.md): what a record's assets are (AssetInfo), and the memo that parses them only when their names change.
// BuildFrame's per-asset parse (an arena slot / a crowd entry of a bgNN pac) is a pure function of each asset's kind, pac text and entry text. A live record is new every frame but
// names the same assets, so the parse (two std::string copies and up to four sscanf calls per asset) ran every frame on unchanged strings. AssetInfoFor keeps the infos of the last
// record and parses again only when a kind or a text differs (one byte compare per asset). Pure: no front end, no game; the unit is tools\scene\asset_memo_unit.cpp.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "record_io.h"

namespace rdr_scene::rf {

// What the record's assets are, parsed ONCE per asset index per record (BuildFrame fills it; appliers read it, never re-parse a pac / entry string per object).
struct AssetInfo {
  enum Kind : uint8_t { Other = 0, ArenaSlot = 1, Crowd = 2 };
  Kind kind = Other;
  int arena = -1;  // ArenaSlot / Crowd: the arena id (pac\bg\bgNN.pac)
  int slot = -1;   // ArenaSlot: the slot K
};

inline bool IsCrowdEntry(const std::string& entry) {
  int num = 0, type = 0;
  return std::sscanf(entry.c_str(), "card:%d", &type) == 1 || (std::sscanf(entry.c_str(), "%d", &num) == 1 && num >= 20000 && num < 20200);
}

// The infos of every asset of t (the parse BuildFrame made per record before S112 SMALLREPEATS, unchanged).
inline void ParseAssetInfo(const SceneTables& t, std::vector<AssetInfo>& info) {
  info.assign(t.assets.size(), AssetInfo());
  for (size_t i = 0; i < t.assets.size(); ++i) {
    const AssetRef& a = t.assets[i];
    if (a.kind != uint8_t(AssetKind::Model) || a.pac == 0) continue;
    const std::string_view pacv = t.Str(a.pac);
    if (pacv.size() < 12 || pacv.find("bg") == std::string_view::npos) continue;
    std::string pac(pacv);
    for (char& c : pac) if (c == '/') c = '\\';
    int arena = 0;
    if (std::sscanf(pac.c_str(), "pac\\bg\\bg%d.pac", &arena) != 1) continue;
    const std::string entry(t.Str(a.entry));
    int k = 0;
    if (std::sscanf(entry.c_str(), "slot %d", &k) == 1) { info[i].kind = AssetInfo::ArenaSlot, info[i].arena = arena, info[i].slot = k; }
    else if (IsCrowdEntry(entry)) { info[i].kind = AssetInfo::Crowd, info[i].arena = arena; }
  }
}

// The parse's whole input of the last record: per asset its kind byte, then the pac and the entry text, each as a 4-byte length and its bytes (the length keeps "ab" + "c" apart from
// "a" + "bc"). A pac field 0 reads as "" (SceneTables::Str), which the parse skips exactly as it skips field 0, so the texts are the whole key.
class AssetNamesMemo {
 public:
  // true = t's assets have exactly the kinds and texts of the last Note (the infos parsed then are t's).
  bool Same(const SceneTables& t) const {
    if (!valid_ || count_ != t.assets.size()) return false;
    size_t at = 0;
    for (const AssetRef& a : t.assets) {
      if (at >= text_.size() || uint8_t(text_[at]) != a.kind) return false;
      ++at;
      if (!Match(at, t.Str(a.pac)) || !Match(at, t.Str(a.entry))) return false;
    }
    return at == text_.size();
  }
  void Note(const SceneTables& t) {
    text_.clear();
    for (const AssetRef& a : t.assets) {
      text_.push_back(char(a.kind));
      Put(t.Str(a.pac)), Put(t.Str(a.entry));
    }
    count_ = t.assets.size(), valid_ = true;
  }
  void Clear() { text_.clear(), count_ = 0, valid_ = false; }

 private:
  void Put(std::string_view s) {
    const uint32_t n = uint32_t(s.size());
    char len[4];
    std::memcpy(len, &n, 4);
    text_.append(len, 4);
    text_.append(s.data(), s.size());
  }
  bool Match(size_t& at, std::string_view s) const {
    if (text_.size() - at < 4) return false;
    uint32_t n = 0;
    std::memcpy(&n, text_.data() + at, 4);
    at += 4;
    if (n != s.size() || text_.size() - at < n || (n && std::memcmp(text_.data() + at, s.data(), n) != 0)) return false;
    at += n;
    return true;
  }
  std::string text_;
  size_t count_ = 0;
  bool valid_ = false;
};

// `info` = the infos of t. Parsed again only when t's asset kinds / texts differ from the last call's with this memo (or `info` is not that call's size); true = it parsed.
inline bool AssetInfoFor(const SceneTables& t, AssetNamesMemo& memo, std::vector<AssetInfo>& info) {
  if (info.size() == t.assets.size() && memo.Same(t)) return false;
  ParseAssetInfo(t, info);
  memo.Note(t);
  return true;
}

}  // namespace rdr_scene::rf
