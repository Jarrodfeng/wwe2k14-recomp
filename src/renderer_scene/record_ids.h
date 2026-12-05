// S102 R21-A: the scene record's arena object ids ("arena:slot:K" and the twin "arena:slot:K:r...") classified without a std::string or sscanf.
// ParseArenaId gives, for every id our writer makes (ASCII, an int-range number: arena_contrib.cpp is the only writer, no setlocale), exactly what the old code's sscanf(id, "arena:slot:%d%7s", &k, tail) + the prefix test gave: n = 0 (not an arena id), 1 (a slot), 2 (a slot with a tail).
// A record's string offsets are per record (SceneTables::AddString appends in the writer's order), so an id's text is not a key across frames: no cache, the byte test is the cost
// (verified in record_io.cpp AddString / Str: an offset is the position in THIS record's string blob).
#pragma once
#include <cstdint>
#include <string_view>

namespace rdr_scene {

struct ArenaId {
  int n = 0;          // 0: not "arena:slot:<int>..."; 1: a plain slot; 2: a slot with a tail after the number
  int k = 0;          // the slot number
  char tail[8] = {};  // the first 7 non-space characters after the number (sscanf %7s)
};

inline bool IsSpaceC(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r'; }

// `short_prefix`: the planted fault (the prefix test stops after "arena:slo").
inline ArenaId ParseArenaId(std::string_view id, bool short_prefix = false) {
  ArenaId r;
  static constexpr char kPrefix[] = "arena:slot:";
  constexpr size_t kFull = sizeof(kPrefix) - 1;
  const size_t plen = short_prefix ? 9 : kFull;
  if (id.size() <= plen) return r;
  for (size_t i = 0; i < plen; ++i)
    if (id[i] != kPrefix[i]) return r;
  size_t p = kFull;
  while (p < id.size() && IsSpaceC(id[p])) ++p;
  bool neg = false;
  if (p < id.size() && (id[p] == '+' || id[p] == '-')) neg = id[p] == '-', ++p;
  const size_t d0 = p;
  uint32_t v = 0;
  while (p < id.size() && id[p] >= '0' && id[p] <= '9') {
    v = v * 10u + uint32_t(id[p] - '0');   // wraps mod 2^32 like the UCRT's %d
    ++p;
  }
  if (p == d0) return r;   // no digits: sscanf stopped before %d (n 0)
  r.k = int(neg ? 0u - v : v);
  r.n = 1;
  while (p < id.size() && IsSpaceC(id[p])) ++p;
  if (p >= id.size()) return r;
  int t = 0;
  while (p < id.size() && !IsSpaceC(id[p]) && t < 7) r.tail[t++] = id[p++];
  r.n = 2;
  return r;
}

// R100NAMES (S112): the arena of a scene-record asset's pac name, or -1. Our writers print the GAME's arena (the stage id at CStage + 1216, read by
// arena_hooks.h OnLightSets) as exactly "pac\bg\bgNN.pac" (ArenaContributor::Emit, the crowd contributor; created arenas 200-249 the same way); a '/' is
// taken for '\' as the record readers do. The WHOLE name is checked: a pac that merely contains "bg" and digits (pac\bg\bgEtc.pac, a mod's or a pack's
// file named "..bg7..") names no arena. The one rule of every reader of the record's arena (ArenaCore / RingCore ArenaOfRecord, UiOurs::SetRecord,
// BuildRopeInput); it replaced their rfind("bg") + sscanf("bg%d") test, which took the last "bg" of any name.
inline int ArenaOfAssetPac(std::string_view pac) {
  static constexpr char kPre[] = "pac?bg?bg";   // '?' = a path separator
  constexpr size_t kPreLen = sizeof(kPre) - 1, kExtLen = 4;   // ".pac"
  if (pac.size() < kPreLen + 1 + kExtLen) return -1;
  for (size_t i = 0; i < kPreLen; ++i)
    if (kPre[i] == '?' ? (pac[i] != '\\' && pac[i] != '/') : pac[i] != kPre[i]) return -1;
  const size_t end = pac.size() - kExtLen;
  if (pac.substr(end) != ".pac") return -1;
  int n = 0;
  for (size_t i = kPreLen; i < end; ++i) {
    if (pac[i] < '0' || pac[i] > '9' || i - kPreLen >= 6) return -1;
    n = n * 10 + (pac[i] - '0');
  }
  return n;
}

}  // namespace rdr_scene
