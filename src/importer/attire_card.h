// S112 ATTCORE (docs\research\s112\ATTCORE.md): an imported superstar's ATTIRES, the pure half shared by the importer (the card, the build) and the game
// side (src\seat_attires.h: what the attire select offers). std only (+ attire_set.h); no game memory, no files. Unit: tools\importer\attire_card_unit.cpp
// (planted twins: tools\importer\attire_card_selftest.py).
//
// THE GAME'S RULES this follows (docs\research\s112\ATTCORE.md, the claims block):
//   * an attire is a DIGIT: the model key is id x 100 + attire x 10 + kind (2 ring, 4 entrance; sub_822C2B20 +48, the entrance pre-reader
//     sub_827E5528 +158), and the character file names the model `000<id><attire><kind>` in its EMD directory. A digit is 0..9, so the game can
//     name TEN attires of one character: attire 10 would be the next id's attire 0. kMaxAttires (attire_set.h) is 10 (Jarrod, 2026-12-03 22:3x);
//     a card line past it is not read.
//   * the attire select's list (sub_82924028, a character 100..499) comes from the COS table [0x836F2D9C] (misc01_Start.pac leaf 5): a record
//     {id, slot count, ten slots {label text id, unlock id}}; a character with no record gets ONE entry (attire 0, text 9 "Original Attire").
//     The holder keeps at most 100 records inline (the count word is at +8800) and every load REPLACES it (sub_822CEB50 -> sub_822CEAA8), so the
//     game side answers our characters' records from its own small tables (CosTableBE) instead of adding to the game's.
//
// THE CARD (src\seat_card.h): rows are extra lines, which an older reader keeps unchanged (row 0's ring is the card's `source`, so an older reader
// still reads the card as one attire):
//   attire_ring K E PATH       row K (1..9): its ring pac, E = 1 when that pac carries its own entrance model (the window's flag; informational)
//   attire_entrance K PATH     row K (0..9): the separately picked pac whose model is row K's ENTRANCE attire
//   attire_name K TEXT         row K (1..9): its name in the game's attire select (S112 ATTIRENAME; no line = "Attire K+1"; not a change of his file)
// A card with neither line is today's one attire.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "attire_set.h"

namespace importer::attires {

using Lines = std::vector<std::pair<std::string, std::string>>;  // seat_card.h Card::extra: (key, rest of the line), in order

static_assert(kMaxAttires <= 10, "the game names an attire by one digit (0..9)");
constexpr const char* kRingKey = "attire_ring";
constexpr const char* kEntranceKey = "attire_entrance";
constexpr const char* kNameKey = "attire_name";  // S112 ATTIRENAME: `attire_name K TEXT`, row K (1..9)'s name
// The longest name: the longest attire label the game's own COS records name is 21 characters (misc01_Start.pac leaf 5: 92 records, 43 label texts,
// read through the player's string table; S112 ATTIRENAME), so a name of that length is one the attire select is made to show.
constexpr size_t kMaxNameChars = 21;

// ---------------------------------------------------------------- the card lines
namespace detail {
inline bool Num(const std::string& s, long lo, long hi, long& v) {
  if (s.empty()) return false;
  char* e = nullptr;
  const long x = std::strtol(s.c_str(), &e, 10);
  if (*e != 0 || x < lo || x > hi) return false;
  v = x;
  return true;
}
// "W1 REST": the first word and the rest of the line after one space ("" when there is none)
inline void Split(const std::string& s, std::string& w, std::string& rest) {
  const size_t sp = s.find(' ');
  w = s.substr(0, sp);
  rest = sp == std::string::npos ? std::string() : s.substr(sp + 1);
}
inline bool OneLine(const std::string& s) { return s.find('\n') == std::string::npos && s.find('\r') == std::string::npos; }
}  // namespace detail

// S112 ATTIRENAME: a row's name as the card keeps it and the game's attire select shows it: printable ASCII only (the game's font), no leading /
// trailing blanks, at most kMaxNameChars ("" = no name of its own: the default).
inline std::string CleanName(const std::string& s) {
  std::string o;
  for (const unsigned char ch : s)
    if (ch >= 0x20 && ch < 0x7F) o += char(ch);
  const size_t a = o.find_first_not_of(' ');
  if (a == std::string::npos) return std::string();
  o = o.substr(a, o.find_last_not_of(' ') - a + 1);
  if (o.size() > kMaxNameChars) o.resize(kMaxNameChars), o.erase(o.find_last_not_of(' ') + 1);
  return o;
}
// The name a row has when it has none of its own: "Attire K+1" (what the game side answered for every import before names); row 0 is the game's own
// text 9 (its first attire's label), shown in the importer only.
inline std::string DefaultName(int k) { return k <= 0 ? std::string("Original Attire") : "Attire " + std::to_string(k + 1); }

// Writes `list` into the card's extra lines (the old attire lines go first). Row 0's ring is not written (it is the card's `source`); a row past
// kMaxAttires, a row whose ring is empty or holds a line break (and every row after it) and an entrance path with a line break are not written.
// A one-row list with no entrance writes nothing, so a card of one attire reads exactly as before.
inline void PutLines(Lines& extra, const AttireList& list) {
  Lines kept;
  for (auto& kv : extra)
    if (kv.first != kRingKey && kv.first != kEntranceKey && kv.first != kNameKey) kept.push_back(kv);
  extra = std::move(kept);
  size_t n = std::min<size_t>(list.size(), size_t(kMaxAttires));
  for (size_t k = 1; k < n; ++k)
    if (list[k].ring.empty() || !detail::OneLine(list[k].ring)) n = k;  // (the rows stop at the first one with no usable ring)
  for (size_t k = 1; k < n; ++k)
    extra.emplace_back(kRingKey, std::to_string(k) + (list[k].ring_has_entrance ? " 1 " : " 0 ") + list[k].ring);
  for (size_t k = 0; k < n; ++k)
    if (!list[k].entrance.empty() && detail::OneLine(list[k].entrance)) extra.emplace_back(kEntranceKey, std::to_string(k) + " " + list[k].entrance);
  for (size_t k = 1; k < n; ++k)  // S112 ATTIRENAME: a written row's own name (blank, or its default typed in, is no line: the default)
    if (const std::string nm = CleanName(list[k].name); !nm.empty() && nm != DefaultName(int(k))) extra.emplace_back(kNameKey, std::to_string(k) + " " + nm);
}

// The rows a card names. Row 0's ring = `source` (the card's main source, as the caller resolved it). Rows are contiguous from 1: a gap ends the list
// (a row whose ring line is missing names no later row). A card with no attire line = one row, no entrance. A line past kMaxAttires (a hand-edited
// card) is not read.
inline AttireList GetLines(const Lines& extra, const std::string& source) {
  std::string ring[kMaxAttires], ent[kMaxAttires], name[kMaxAttires];
  bool flag[kMaxAttires] = {};
  for (const auto& [key, rest] : extra) {
    std::string w, tail;
    long k = 0;
    detail::Split(rest, w, tail);
    if (key == kRingKey) {
      std::string e, path;
      detail::Split(tail, e, path);
      if (!detail::Num(w, 1, kMaxAttires - 1, k) || (e != "0" && e != "1") || path.empty()) continue;
      ring[k] = path, flag[k] = e == "1";
    } else if (key == kEntranceKey) {
      if (!detail::Num(w, 0, kMaxAttires - 1, k) || tail.empty()) continue;
      ent[k] = tail;
    } else if (key == kNameKey) {  // S112 ATTIRENAME (rows 1..; a hand-edited name is cleaned as the window's)
      if (!detail::Num(w, 1, kMaxAttires - 1, k)) continue;
      name[k] = CleanName(tail);
    }
  }
  AttireList out;
  AttireSource r0;
  r0.ring = source, r0.entrance = ent[0];
  out.push_back(r0);
  for (int k = 1; k < kMaxAttires && !ring[k].empty(); ++k) {
    AttireSource r;
    r.ring = ring[k], r.ring_has_entrance = flag[k], r.entrance = ent[k], r.name = name[k];
    out.push_back(r);
  }
  return out;
}

// The attire lines of a card, in a form two cards compare by (a change makes his file again). The names are not in it: a rename changes only the card.
inline Lines AttireLinesOf(const Lines& extra) {
  Lines v;
  for (auto& kv : extra)
    if (kv.first == kRingKey || kv.first == kEntranceKey) v.push_back(kv);
  return v;
}

// The rows a list names: at least 1, at most kMaxAttires (the digits the game can name).
inline int BuiltRows(const AttireList& list) { return int(std::min<size_t>(std::max<size_t>(list.size(), 1), size_t(kMaxAttires))); }
// Does the list ask for anything beyond today's one attire (a second row, or an entrance from another pac)?
inline bool AnyRows(const AttireList& list) { return list.size() > 1 || (!list.empty() && !list[0].entrance.empty()); }

// What the game offers for a card: 1 + the contiguous rows 1.. its ring lines name, at most kMaxAttires (the game side's count; a card with no
// attire line answers 1 = the game's own rule, no record).
inline int GameCount(const Lines& extra) { return BuiltRows(GetLines(extra, "-")); }

// ---------------------------------------------------------------- the game's COS record (guest memory form: BIG-endian u32 words)
constexpr uint32_t kCosRecord = 88;       // id, slot count, ten slots of {label text id, unlock id}
constexpr uint32_t kCosSlots = 10;
constexpr uint32_t kCosCountAt = 8800;    // the holder's record count word (sub_822CEAA8 +4C): 100 records fit before it
constexpr uint32_t kCosTableBytes = 8804;
constexpr uint32_t kOriginalAttireText = 9;  // the label the game gives a character's first attire ("Original Attire")
// Our labels (S112 ATTIRENAME): slot k >= 1 of seat S is text kSeatLabelBase + S x 10 + k (81001..84999 for seats 100..499), so each seat's slots answer
// his own names. The player's string tables hold no id in 80000..99998 (their highest is 79389: string.pac and the newest DLC string pack); every text
// getter that looks a text up hands an id of 80000 or more to the text find with the text owner as r3 (sub_822563F8 past its 40000..79999 banks
// into the key loop, sub_82256510 / sub_82256700 / sub_822567F8 with the 50000 bank's key: their 50000 test has no top, sub_823AE3C8 / 468 / 4E0 /
// 570 every key), where src\seats.h OnTextFind answers it whatever the key; sub_82256600 ("is there such a text") looks nothing up and answers
// whether the 50000 bank's key is set (S112 ATTIRENAME review); and it stays below 99999 (sub_822CE570's "absent").
constexpr uint32_t kSeatLabelBase = 80000;
constexpr int kLabelSeatLo = 100, kLabelSeatHi = 499;  // the character ids the attire select asks the COS record of (sub_82924028)
inline uint32_t SeatLabelId(int seat, int k) { return kSeatLabelBase + uint32_t(seat) * 10u + uint32_t(k); }

inline void PutBe(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
// One record: `count` slots (clamped to 1..10), slot 0 labelled "Original Attire", slot k his seat's own text SeatLabelId(id, k); every slot open (unlock -1).
inline std::array<uint8_t, kCosRecord> CosRecordBE(int id, int count) {
  std::array<uint8_t, kCosRecord> r{};
  count = std::clamp(count, 1, int(kCosSlots));
  PutBe(&r[0], uint32_t(id));
  PutBe(&r[4], uint32_t(count));
  for (int s = 0; s < count; ++s) {
    PutBe(&r[8 + 8 * size_t(s)], s == 0 ? kOriginalAttireText : SeatLabelId(id, s));
    PutBe(&r[12 + 8 * size_t(s)], 0xFFFFFFFFu);
  }
  return r;
}
// A holder-shaped table with that one record: the four finders (sub_822CE570 / 610 / 670 / 7B0) read records from +0 and the count at +8800.
inline std::vector<uint8_t> CosTableBE(int id, int count) {
  std::vector<uint8_t> t(kCosTableBytes, 0);
  const auto r = CosRecordBE(id, count);
  std::copy(r.begin(), r.end(), t.begin());
  PutBe(&t[kCosCountAt], 1);
  return t;
}
// The seat and slot of one of our label ids (SeatLabelId); false for any other text id.
inline bool SeatSlotOf(int64_t text_id, int& seat, int& k) {
  const int64_t v = text_id - int64_t(kSeatLabelBase);
  if (v < int64_t(kLabelSeatLo) * 10 || v > int64_t(kLabelSeatHi) * 10 + 9) return false;
  seat = int(v / 10), k = int(v % 10);
  return k >= 1;  // (slot 0 is the game's own text 9)
}
// The label each slot of a card answers in the game (slot 0 unused: the game's own text 9): the row's name, else DefaultName ("Attire k+1").
inline std::array<std::string, kCosSlots> NamesOf(const Lines& extra) {
  std::array<std::string, kCosSlots> a;
  const AttireList l = GetLines(extra, "-");
  for (size_t k = 1; k < kCosSlots; ++k) a[k] = k < l.size() && !l[k].name.empty() ? l[k].name : DefaultName(int(k));
  return a;
}

}  // namespace importer::attires
