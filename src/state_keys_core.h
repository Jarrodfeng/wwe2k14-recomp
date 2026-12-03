// S112 STATEKEYS / STATEKEYS2 (docs\research\s112\STATEKEYS.md, STATEKEYS2.md): the PURE half of "a page superstar's own references travel with HIM, not
// stay on the seat". std only (no rex / Windows / game headers). The game side is src\state_keys.h, called by src\slot_handover.h (ExportSeat reads,
// PurgeSeat moves his attires out and remembers, LayState lays) and src\seat_refs.h (a purge's memo). The state-file blocks that carry them (REFS, CAWS; BASE read from
// version 2) are framed by src\slot_handover_core.h (state format version 3), the away table's lines by its side record. Unit:
// tools\seats\state_keys_unit.cpp (built and run, with planted twins, by tools\seats\state_keys_selftest.py).
//
//   * ALLIES / RIVALS (his record +60 / +70, u16 x 5 each, 512 = empty; seat_refs_core.h): exported as the MAN each slot named (the key of whoever holds
//     that seat in the rows being exported), laid back as the seat that man holds once the hand-over running now is done. A man not seated then -> 512,
//     the game's own empty value (the ALLIES SLOTS page writes it when it moves an id out), and the slot WAITS for him in the away table. A slot naming a
//     seat of the frame that nobody held -> 512. A slot naming the game's own roster (a seat outside the frame) or a created superstar keeps its id. A
//     version-1 state file names seats, not men: its slots naming a frame seat are emptied (who sat there when it was written is not known).
//   * THE AWAY TABLE (STATEKEYS2): every slot, in any record, that names a man who is not seated: 512 in the game's memory, his key here under the record's
//     holder. Filled when a seat's man leaves (ForgetSeat) and when a laid state names a man not seated (LayRefs `waiting`); laid back when he is seated
//     again (LayAway); a holder's own entries go into his state file when he leaves (MergeAway).
//   * CREATED ATTIRES (a created superstar whose +2056 != 0 is an alternate attire of the character its +2060 names, sub_82924028): an attire based on his
//     seat MOVES with him (STATEKEYS2 review): its whole record goes into his file (and its package beside it, src\slot_handover.h), the slot is left as
//     the game's own delete leaves it (2924 zero bytes, its two matches / wins words 0: ZeroStats), and when he is laid back the record goes back based on
//     his new seat: into its own slot while that slot is free, else (S112 STATEKEYS3) into the lowest free slot (WhereBack); with no free slot it waits
//     in his file. Once back it belongs to its slot: his file drops it when the slot shows the player's hand (ReturnedGone), so a delete or an edit made
//     after its return is final. A version-2 file's BASE links (attires parked at +2060 = 512) are still laid back.
// Every buffer is the game's live (big-endian) form.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "seat_card.h"
#include "seat_refs_core.h"
#include "seats_core.h"

namespace wwe2k14::state_keys {

namespace st = wwe2k14::seats;
namespace sr = wwe2k14::seat_refs;

// ================================================================ allies / rivals by the man
constexpr size_t kRefCount = 2 * sr::kRefSlots;  // allies 0..4 (+60), rivals 5..9 (+70)
enum class RefKind : uint8_t { kKeep = 0, kMan = 1, kNobody = 2 };
struct RefSlot {
  RefKind kind = RefKind::kKeep;  // kKeep: the row's id stays (512, the game's own roster, a created superstar); kMan: the man `key`; kNobody: -> 512
  std::string key;                // kMan only: 8 upper-case hex digits
};
inline bool operator==(const RefSlot& a, const RefSlot& b) { return a.kind == b.kind && a.key == b.key; }
using Refs = std::array<RefSlot, kRefCount>;

inline size_t RefOff(size_t k) { return k < sr::kRefSlots ? sr::kAllyOff + 2 * k : sr::kRivalOff + 2 * (k - sr::kRefSlots); }

// A seat whose man can change between an export and a lay: a seat of the frame (a resident's, a guest's, a held one).
inline bool FrameSeat(const st::Roster& r, int id) { return id >= st::kFirstId && id <= st::kLastId && r.frame.Find(id) != nullptr; }

// The ten slots of `row` (an exported row, live form) as the men they name. `owners` = seat -> the key of the man whose rows that seat holds in the
// memory being exported (the loaded image's owner map at a load; the residents and the guests seated now at a page flip).
inline Refs PackRefs(const uint8_t* row, const st::Roster& r, const std::map<int, std::string>& owners) {
  Refs out;
  for (size_t k = 0; k < kRefCount; ++k) {
    const int id = st::Be16(row + RefOff(k));
    if (id == sr::kNoChar) continue;
    const auto o = owners.find(id);
    if (o != owners.end() && seat_card::ValidKey(o->second)) out[k] = RefSlot{RefKind::kMan, o->second};
    else if (FrameSeat(r, id)) out[k].kind = RefKind::kNobody;
  }
  return out;
}

// key -> seat, from seat -> key (a key that is not 8 upper-case hex digits is left out).
inline std::map<std::string, int> SeatsOf(const std::map<int, std::string>& owners) {
  std::map<std::string, int> m;
  for (const auto& kv : owners)
    if (seat_card::ValidKey(kv.second)) m[kv.second] = kv.first;
  return m;
}

struct Laid {
  int emptied = 0;  // slots set to 512 (their man is not seated, nobody sat there, or a version-1 file named a frame seat)
  int moved = 0;    // slots set to the seat their man holds now (another seat than the one exported)
  std::map<int, std::string> waiting;  // (S112 STATEKEYS2) slot -> the man it names who is not seated now (512 laid; the away table keeps him)
};
// The ten slots of `row` (a state's row about to be laid, live form) laid as the seats their men hold now. `refs` = the state's REFS block, nullptr = a
// version-1 state file (it has none). `seat_of` = key -> the seat he holds once the hand-over running now is done. Only the ten slots are written.
inline Laid LayRefs(uint8_t* row, const Refs* refs, const st::Roster& r, const std::map<std::string, int>& seat_of) {
  Laid n;
  for (size_t k = 0; k < kRefCount; ++k) {
    uint8_t* p = row + RefOff(k);
    const int id = st::Be16(p);
    int want = id;
    if (!refs) {
      if (id != sr::kNoChar && FrameSeat(r, id)) want = sr::kNoChar;
    } else if ((*refs)[k].kind == RefKind::kNobody) {
      want = sr::kNoChar;
    } else if ((*refs)[k].kind == RefKind::kMan) {
      const auto it = seat_of.find((*refs)[k].key);
      want = it == seat_of.end() ? sr::kNoChar : it->second;
      if (it == seat_of.end()) n.waiting[int(k)] = (*refs)[k].key;  // (S112 STATEKEYS2) the slot waits for him
    }
    if (want == id) continue;
    st::PutBe16(p, uint16_t(want));
    if (want == sr::kNoChar) ++n.emptied;
    else ++n.moved;
  }
  return n;
}

// The REFS block: per slot u8 kind, then 8 bytes (the key's ASCII for kMan, else 8 zero bytes): 90 bytes.
constexpr size_t kRefEntry = 9, kRefsBytes = kRefCount * kRefEntry;
inline std::string EncodeRefs(const Refs& refs) {
  std::string b;
  for (const RefSlot& s : refs) {
    b += char(uint8_t(s.kind));
    b += s.kind == RefKind::kMan ? s.key.substr(0, 8) : std::string(8, '\0');
  }
  return b;
}
inline bool DecodeRefs(const uint8_t* p, size_t n, Refs& out, std::string& err) {
  if (n != kRefsBytes) { err = "state: block REFS is " + std::to_string(n) + " bytes, must be " + std::to_string(kRefsBytes); return false; }
  Refs r;
  for (size_t k = 0; k < kRefCount; ++k) {
    const uint8_t* e = p + kRefEntry * k;
    const std::string key(reinterpret_cast<const char*>(e + 1), 8);
    if (e[0] > uint8_t(RefKind::kNobody)) { err = "state: REFS slot " + std::to_string(k) + " has kind " + std::to_string(e[0]); return false; }
    r[k].kind = RefKind(e[0]);
    if (r[k].kind == RefKind::kMan) {
      if (!seat_card::ValidKey(key)) { err = "state: REFS slot " + std::to_string(k) + " names no key"; return false; }
      r[k].key = key;
    } else if (key != std::string(8, '\0')) {
      err = "state: REFS slot " + std::to_string(k) + " carries a key it does not use";
      return false;
    }
  }
  out = r;
  return true;
}

// ================================================================ (S112 STATEKEYS2) references to a man who is not seated: the away table
// A slot naming a man who is not seated holds 512 in the game's memory and his KEY here, under the HOLDER of the record that holds the slot: the man whose
// row it is (his key), or "#<id>" for a record that is no frame seat's (the game's own roster off the frame, a created superstar 0..99). The side record
// keeps it per save image (slot_handover_core.h Entry::away, the `away` lines).
using Away = std::map<std::string, std::map<int, std::string>>;  // holder -> slot k (0..9) -> the key of the man the slot names

inline std::string IdHolder(int id) { return "#" + std::to_string(id); }
inline bool ValidHolder(const std::string& h) {
  if (seat_card::ValidKey(h)) return true;
  if (h.size() < 2 || h.size() > 4 || h[0] != '#') return false;
  int v = 0;
  for (size_t i = 1; i < h.size(); ++i) {
    if (h[i] < '0' || h[i] > '9') return false;
    v = v * 10 + (h[i] - '0');
  }
  return v <= st::kLastId && IdHolder(v) == h;  // (no leading zero: one spelling per id)
}
// The holder of the record of character `id` (0..99 a created superstar, 100..499 a roster row). `stay` = seat -> the key of each man whose rows stay in
// memory through the hand-over running now. "" = nobody's (a frame seat no staying man holds: its slots are only emptied).
inline std::string HolderOf(int id, const st::Roster& r, const std::map<int, std::string>& stay) {
  if (id < 0 || id > st::kLastId) return {};
  if (!FrameSeat(r, id)) return IdHolder(id);
  const auto it = stay.find(id);
  return it != stay.end() && seat_card::ValidKey(it->second) ? it->second : std::string();
}
// The record a holder's slots are laid into now: his seat in `seat_of` (key -> seat once the hand-over is done), or the id of a "#<id>" holder. -1 = not seated.
inline int HolderId(const std::string& h, const std::map<std::string, int>& seat_of) {
  if (!h.empty() && h[0] == '#') return ValidHolder(h) ? std::stoi(h.substr(1)) : -1;
  const auto it = seat_of.find(h);
  return it == seat_of.end() ? -1 : it->second;
}

// The man `gone` leaves `seat`: each slot of `rec` (a record of holder `holder`) naming the seat -> 512, and remembered as naming him (when the holder and
// his key are known; else only emptied). Returns how many were emptied.
inline int ForgetSeat(uint8_t* rec, int seat, const std::string& holder, const std::string& gone, Away& away) {
  int n = 0;
  for (size_t k = 0; k < kRefCount; ++k) {
    uint8_t* p = rec + RefOff(k);
    if (seat == sr::kNoChar || st::Be16(p) != uint16_t(seat)) continue;
    st::PutBe16(p, sr::kNoChar);
    ++n;
    if (!holder.empty() && seat_card::ValidKey(gone)) away[holder][int(k)] = gone;
  }
  return n;
}

// His REFS at an export with his own entries of the away table (`mine`): a slot still empty in his row (512, packed as kKeep) names the man it waits for.
// Returns how many slots changed.
inline int MergeAway(Refs& refs, const uint8_t* row, const std::map<int, std::string>& mine) {
  int n = 0;
  for (const auto& [k, key] : mine) {
    if (k < 0 || size_t(k) >= kRefCount || !seat_card::ValidKey(key)) continue;
    if (refs[size_t(k)].kind != RefKind::kKeep || st::Be16(row + RefOff(size_t(k))) != sr::kNoChar) continue;
    refs[size_t(k)] = RefSlot{RefKind::kMan, key};
    ++n;
  }
  return n;
}

struct AwayLaid {
  int laid = 0;     // slots given the seat their man holds now
  int dropped = 0;  // entries dropped because the slot names someone else now (the player's choice stands)
};
// After a hand-over: every entry whose man is seated (`seat_of`) and whose holder's record is there (`rec_of(id)` -> its live bytes, nullptr = not readable)
// is laid: the slot gets his seat while it is still empty (512). An entry whose man or holder is not seated stays. A holder with no entry left is removed.
template <class RecOf>
inline AwayLaid LayAway(Away& away, const std::map<std::string, int>& seat_of, RecOf&& rec_of) {
  AwayLaid n;
  for (auto h = away.begin(); h != away.end();) {
    const int id = HolderId(h->first, seat_of);
    uint8_t* rec = id >= 0 ? rec_of(id) : nullptr;
    for (auto e = h->second.begin(); rec && e != h->second.end();) {
      const auto s = seat_of.find(e->second);
      if (s == seat_of.end() || e->first < 0 || size_t(e->first) >= kRefCount) {
        ++e;
        continue;
      }
      uint8_t* p = rec + RefOff(size_t(e->first));
      const int now = st::Be16(p);
      if (now == sr::kNoChar) st::PutBe16(p, uint16_t(s->second)), ++n.laid;
      else if (now != s->second) ++n.dropped;
      e = h->second.erase(e);
    }
    h = h->second.empty() ? away.erase(h) : std::next(h);
  }
  return n;
}

// The side record's lines (slot_handover_core.h): "away <holder> <k> <KEY>", one per entry, holders and slots ascending.
inline std::string AwayLines(const Away& a) {
  std::string t;
  for (const auto& [h, m] : a)
    for (const auto& [k, key] : m) t += "away " + h + " " + std::to_string(k) + " " + key + "\n";
  return t;
}
// The words after "away" on one line, into `a`. false = refused (`err`): a malformed line, or a holder's slot twice (the first stands).
inline bool ParseAwayLine(const std::vector<std::string>& w, Away& a, std::string& err) {
  if (w.size() != 3 || !ValidHolder(w[0]) || w[1].size() != 1 || w[1][0] < '0' || w[1][0] > '9' || !seat_card::ValidKey(w[2])) {
    err = "want 'away <KEY or #id> <0..9> <KEY>'";
    return false;
  }
  if (!a[w[0]].emplace(w[1][0] - '0', w[2]).second) {
    err = "away " + w[0] + " slot " + w[1] + " twice";
    return false;
  }
  return true;
}
// The same checks on the write side.
inline bool CheckAway(const Away& a) {
  for (const auto& [h, m] : a) {
    if (!ValidHolder(h) || m.empty()) return false;
    for (const auto& [k, key] : m)
      if (k < 0 || size_t(k) >= kRefCount || !seat_card::ValidKey(key)) return false;
  }
  return true;
}

// ================================================================ the created attires based on him (S112 STATEKEYS2 review: they MOVE with him)
// Record (block A + 0x1E500 + 2924 i): +0 .. +203 the character row (its ally / rival slots +60 .. +79), +204 the used byte (the first byte of the name;
// sub_827DA860, the test every reader asks first), +2040 the package stamp (the sweep sub_8290C220 clears a USED slot whose NNCustomSuperStar.cas stamp
// differs), +2056 nonzero = an alternate attire, +2060 the character it belongs to.
// Why MOVED, not hidden in place (+204 = 0): Create a Superstar's NEW search sub_83395EC8 takes the FIRST slot whose used test sub_827DA860 answers 0
// (+40 .. +5C) and its SAVE stores the new record into that slot (sub_827D9320 [root+12]) and writes that slot's package: a hidden record and its
// package would be overwritten by the player's next new superstar. So while he is away the slot is the game's own empty slot (2924 zero bytes,
// caw_save.md 1.6), free for the game; his file holds the whole record; it goes back into its own slot while that slot is free, else into another free
// slot (S112 STATEKEYS3, WhereBack: a record's slot is named only by its package's file name).
constexpr size_t kCawUsed = 204, kCawStamp = 2040, kAttireWord = 2056, kBasedOn = 2060;
constexpr size_t kMaxCaws = 2 * sr::kCawCount;  // his file: every slot's attire of his now + one waiting per slot (a sanity cap; more = the export fails)
using CawBytes = std::array<uint8_t, sr::kCawStride>;
struct CawMove {
  uint8_t slot = 0;  // the created superstar's slot 0..99: the only slot it goes back into
  CawBytes rec{};    // the whole record when he left (live form)
  uint32_t Stamp() const { return st::Be32(rec.data() + kCawStamp); }
};
inline bool operator==(const CawMove& a, const CawMove& b) { return a.slot == b.slot && a.rec == b.rec; }

// A used created superstar that is an attire based on `seat` (what sub_82924028 adds to that seat's attire list).
inline bool AttireOf(const uint8_t* rec, int seat) {
  return rec[kCawUsed] != 0 && st::Be32(rec + kAttireWord) != 0 && st::Be32(rec + kBasedOn) == uint32_t(seat);
}
// The move his state file keeps for an attire based on `seat`. false = the record is not one.
inline bool MoveOf(const uint8_t* rec, int seat, uint8_t slot, CawMove& out) {
  if (!AttireOf(rec, seat)) return false;
  out.slot = slot;
  std::copy(rec, rec + sr::kCawStride, out.rec.begin());
  return true;
}
// The same record, but for what changes while it sits in a slot: its ally / rival slots (+60 .. +79: other seats' purges) and +2060 (whom it is based on).
inline bool SameCaw(const uint8_t* rec, const uint8_t* mine) {
  for (size_t i = 0; i < sr::kCawStride; ++i) {
    if (i >= sr::kAllyOff && i < sr::kRowRefEnd) continue;
    if (i >= kBasedOn && i < kBasedOn + 4) continue;
    if (rec[i] != mine[i]) return false;
  }
  return true;
}
// His attire leaves its slot: while the slot still holds the record his file keeps (used, SameCaw), the slot -> 2924 zero bytes (the game's empty slot).
// false = left as it is (not his record: nothing of anyone else's is ever cleared).
inline bool Vacate(uint8_t* rec, const CawMove& m) {
  if (rec[kCawUsed] == 0 || !SameCaw(rec, m.rec.data())) return false;
  std::memset(rec, 0, sr::kCawStride);
  return true;
}
enum class Back : uint8_t { kWritten, kThere, kTaken, kMoved, kWait };  // (S112 STATEKEYS3) kMoved / kWait: WhereBack
// His attire back into its slot `rec`, based on `seat` (the seat he is laid at). A free slot (the used test answers 0, as the game's own NEW search
// asks) gets the whole record, its ally / rival slots naming a frame seat emptied (who sits there now is not who sat there: LayRefs' version-1 rule);
// a slot still holding this record (a load that kept it) is based on `seat`; a slot holding another record keeps it (kTaken: his waits in his file).
// The caller writes the package first (a free slot only).
inline Back Restore(uint8_t* rec, const CawMove& m, int seat, const st::Roster& r) {
  if (rec[kCawUsed] != 0) {
    if (!SameCaw(rec, m.rec.data())) return Back::kTaken;
    st::PutBe32(rec + kBasedOn, uint32_t(seat));
    return Back::kThere;
  }
  std::copy(m.rec.begin(), m.rec.end(), rec);
  LayRefs(rec, nullptr, r, {});
  st::PutBe32(rec + kBasedOn, uint32_t(seat));
  return Back::kWritten;
}

// (S112 STATEKEYS3) The game's empty slot: 2924 zero bytes (caw_save.md 1.6; the game's clear sub_827DA978 +2C memsets the record).
inline bool EmptyCaw(const uint8_t* rec) {
  for (size_t i = 0; i < sr::kCawStride; ++i)
    if (rec[i] != 0) return false;
  return true;
}
// (S112 STATEKEYS3) Where his attire goes back. `rec_at(i)` = slot i's live record (nullptr = not readable), `file_free(i)` = the profile holds no package
// file for slot i, `claimed` = the slots his other attires took in this lay. In order: a slot that holds his record already (used, SameCaw; its own slot
// first: a load kept it, or an earlier return moved it) -> kThere; its own slot while free (+204 = 0, the NEW search's own test) -> kWritten; else the
// LOWEST slot that is the game's empty slot (2924 zero bytes) with no package file -> kMoved; none -> kWait (it waits in his file). A record's slot is
// named only by its package's FILE name: the package check sub_822D7440 reads the magic words and the checksum only, the load job sub_82903688 keys state
// and stamp by the file it opened (+140 .. +1A0), the sweep sub_8290C220 compares record +2040 with that stamp (+2C .. +54), and the editor takes the slot
// from its caller (sub_822DDD00 +4). The game's own COPY to another slot (sub_833BD200 +144 .. +188) stores the row +0 .. +203 unchanged. A free slot that
// still has a package file is one an emptied attire left (Vacate keeps the file): it is kept for that attire.
struct Place {
  int slot = -1;
  Back how = Back::kWait;
};
template <class RecAt, class FileFree>
inline Place WhereBack(const CawMove& m, RecAt&& rec_at, FileFree&& file_free, const std::set<int>& claimed) {
  const auto holds = [&](int i) {
    const uint8_t* r = rec_at(i);
    return r != nullptr && r[kCawUsed] != 0 && SameCaw(r, m.rec.data());
  };
  if (holds(int(m.slot))) return {int(m.slot), Back::kThere};
  for (int i = 0; i < int(sr::kCawCount); ++i)
    if (i != int(m.slot) && holds(i)) return {i, Back::kThere};
  const uint8_t* own = rec_at(int(m.slot));
  if (own && own[kCawUsed] == 0 && !claimed.count(int(m.slot))) return {int(m.slot), Back::kWritten};
  for (int i = 0; i < int(sr::kCawCount); ++i) {
    if (claimed.count(i)) continue;
    const uint8_t* r = rec_at(i);
    if (r && EmptyCaw(r) && file_free(i)) return {i, Back::kMoved};
  }
  return {};
}
// (S112 STATEKEYS3) An attire that came back (into the slot whose live record is `landed_rec`) belongs to its slot from then on, so that a delete or an
// edit the player makes after its return is final: his file drops it once that slot shows the player's hand: the slot holds a record (it, edited, or what
// he made there) WITH its package file, or the slot is empty and its package file is gone (`landed_file_there` false: Create a Superstar's delete
// sub_82913288 removes it, job 152 = XamContentDelete of the package job 148 opened). The sweep's work is not the player's: a record without its package
// file (the sweep clears it at the next load or save) or an empty slot whose package file is still there (the sweep clears a record and deletes no file)
// keeps it in his file. nullptr = not readable.
inline bool ReturnedGone(const uint8_t* landed_rec, bool landed_file_there) {
  if (!landed_rec) return false;
  if (landed_rec[kCawUsed] != 0) return landed_file_there;
  return !landed_file_there;
}
// (S112 STATEKEYS3) The game's delete of a created superstar also sets the id's two matches / wins words to 0 (sub_827DA978 +B4: sub_827D7FF8(0x839236D4,
// id, k, 0) for k = 0, 1; word k at 0x839236D4 + 4 (2 id + k + 155), each left when it holds -1). A slot the hand-over empties gets the same, so a new
// superstar made there does not start with the attire's counts. `p` = the id's 8 bytes. Returns the words set.
constexpr uint32_t kStatsTable = 0x839236D4, kStatsFirst = 155;
inline uint32_t StatsAddr(int id) { return kStatsTable + 4u * (2u * uint32_t(id) + kStatsFirst); }
inline int ZeroStats(uint8_t* p) {
  int n = 0;
  for (int k = 0; k < 2; ++k) {
    const uint32_t w = st::Be32(p + 4 * k);
    if (w == 0 || w == 0xFFFFFFFFu) continue;
    st::PutBe32(p + 4 * k, 0);
    ++n;
  }
  return n;
}

// What his export writes: every attire based on his seat now (`now`), then every move of his previous file (`old`) that his file still needs (`there(m)`
// = it needs it no more: a slot holds that record (SameCaw, any slot), or (S112 STATEKEYS3) it came back and its slot shows the player's hand,
// ReturnedGone) and that is not listed already. Nothing of his file is dropped but what the game's memory holds again or the player changed after its return.
template <class There>
inline std::vector<CawMove> CarryCaws(std::vector<CawMove> now, const std::vector<CawMove>& old, There&& there) {
  for (const CawMove& m : old) {
    if (there(m)) continue;
    bool listed = false;
    for (const CawMove& n : now) listed = listed || (n.slot == m.slot && SameCaw(n.rec.data(), m.rec.data()));
    if (!listed) now.push_back(m);
  }
  return now;
}

// The CAWS block: per move u8 slot, then the 2924 record bytes: 2925 bytes each, at most kMaxCaws; each a used attire; a slot twice only with another
// stamp (one his now, one waiting for the slot).
constexpr size_t kCawEntry = 1 + sr::kCawStride;
inline std::string EncodeCaws(const std::vector<CawMove>& moves) {
  std::string b;
  for (const CawMove& m : moves) {
    b += char(m.slot);
    b.append(reinterpret_cast<const char*>(m.rec.data()), m.rec.size());
  }
  return b;
}
inline bool CheckCaws(const std::vector<CawMove>& moves, std::string& err) {
  if (moves.size() > kMaxCaws) { err = "state: " + std::to_string(moves.size()) + " created attires, more than " + std::to_string(kMaxCaws); return false; }
  std::set<std::pair<int, uint32_t>> seen;
  for (const CawMove& m : moves) {
    if (m.slot >= sr::kCawCount) { err = "state: CAWS names slot " + std::to_string(m.slot) + ", not 0..99"; return false; }
    if (m.rec[kCawUsed] == 0 || st::Be32(m.rec.data() + kAttireWord) == 0) { err = "state: CAWS slot " + std::to_string(m.slot) + " holds no used attire"; return false; }
    if (!seen.insert({m.slot, m.Stamp()}).second) { err = "state: CAWS names slot " + std::to_string(m.slot) + " twice with one stamp"; return false; }
  }
  return true;
}
inline bool DecodeCaws(const uint8_t* p, size_t n, std::vector<CawMove>& out, std::string& err) {
  if (n % kCawEntry != 0 || n / kCawEntry > kMaxCaws) {
    err = "state: block CAWS is " + std::to_string(n) + " bytes, not " + std::to_string(kCawEntry) + " x (0.." + std::to_string(kMaxCaws) + ")";
    return false;
  }
  std::vector<CawMove> v(n / kCawEntry);
  for (size_t i = 0; i < v.size(); ++i) {
    const uint8_t* e = p + kCawEntry * i;
    v[i].slot = e[0];
    std::copy(e + 1, e + kCawEntry, v[i].rec.begin());
  }
  if (!CheckCaws(v, err)) return false;
  out = std::move(v);
  return true;
}

// ---- version 2 (read only): STATEKEYS parked an attire at +2060 = 512 and remembered it by a print of its record
struct BaseLink {
  uint8_t slot = 0;    // the created superstar's slot 0..99
  uint64_t print = 0;  // CawPrint of its record when he left
};
inline bool operator==(const BaseLink& a, const BaseLink& b) { return a.slot == b.slot && a.print == b.print; }

// FNV-1a 64 of the record's +204 .. +2923 without +2060 .. +2063 (the word that was parked). The row part +0 .. +203 is left out: its ally / rival
// slots are emptied by other seats' purges while he is away (seat_refs_core.h ClearRowRefs).
inline uint64_t CawPrint(const uint8_t* rec) {
  uint64_t h = 0xCBF29CE484222325ull;
  for (size_t i = kCawUsed; i < sr::kCawStride; ++i) {
    if (i >= kBasedOn && i < kBasedOn + 4) continue;
    h = (h ^ rec[i]) * 0x100000001B3ull;
  }
  return h;
}
// Bases a parked attire on `seat` when it is still the one he left (used, an attire, still parked, the same print). An attire still based on `seat`
// with the same print is his already (a guest the load restored: exported, never purged, so never parked) and counts, unwritten. false = left as it is.
inline bool Relink(uint8_t* rec, const BaseLink& l, int seat) {
  if (rec[kCawUsed] == 0 || st::Be32(rec + kAttireWord) == 0 || CawPrint(rec) != l.print) return false;
  const uint32_t on = st::Be32(rec + kBasedOn);
  if (on == uint32_t(seat)) return true;
  if (on != sr::kNoChar) return false;
  st::PutBe32(rec + kBasedOn, uint32_t(seat));
  return true;
}

// The BASE block: per link u8 slot, u64 print (big-endian): 9 bytes each, at most 100, each slot once. (Version 3 never writes it: EncodeBase makes the
// units' version-2 files.)
constexpr size_t kBaseEntry = 9;
inline std::string EncodeBase(const std::vector<BaseLink>& links) {
  std::string b;
  for (const BaseLink& l : links) {
    b += char(l.slot);
    for (int i = 56; i >= 0; i -= 8) b += char(uint8_t(l.print >> i));
  }
  return b;
}
inline bool DecodeBase(const uint8_t* p, size_t n, std::vector<BaseLink>& out, std::string& err) {
  if (n % kBaseEntry != 0 || n / kBaseEntry > sr::kCawCount) { err = "state: block BASE is " + std::to_string(n) + " bytes, not 9 x (0..100)"; return false; }
  std::vector<BaseLink> v;
  std::set<int> seen;
  for (size_t i = 0; i < n / kBaseEntry; ++i) {
    const uint8_t* e = p + kBaseEntry * i;
    BaseLink l;
    l.slot = e[0];
    for (int j = 1; j <= 8; ++j) l.print = (l.print << 8) | e[j];
    if (l.slot >= sr::kCawCount) { err = "state: BASE names slot " + std::to_string(l.slot) + ", not 0..99"; return false; }
    if (!seen.insert(l.slot).second) { err = "state: BASE names slot " + std::to_string(l.slot) + " twice"; return false; }
    v.push_back(l);
  }
  out = v;
  return true;
}

}  // namespace wwe2k14::state_keys
