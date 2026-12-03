// S110 SEAT2 lane H-B (docs\research\s110\SEAT2.md sections 1-3, with the adversary's corrections): the GAME side of "state follows the character".
// When the character sitting in a roster seat differs from the one the loaded save's rows belong to, the old character's own state is exported to a
// file beside the save, the game's own purge runs for the seat, the new character is seated from his card, and his own earlier state (if any) is laid back
// over it. The pure half (the side record, the state file, the plan, the re-targeting) is src\slot_handover_core.h (unit: tools\seats\handover_unit.cpp).
//
// Hooks (all game logic, no renderer; each does nothing for a game with USE MY SUPERSTARS off beyond one hash of the save image):
//   * sub_8290CBC0 (save load, vtable slot +372) and sub_829166C0 (the load that follows when sub_8290CBC0 returned 3, slot +376, r4 != 0): a LOAD SCOPE
//     (thread-local depth) that remembers the save manager and stamps the image BEFORE the original runs (sub_829166C0 writes payload bytes +203..+205
//     before its copy). The row pass the game reaches inside either (our hook of sub_82818798, src\superstars_save.h) calls BeforeSeating.
//   * sub_8290C9E8 (the ONE save packer, vtable slot +368): after it, the written image's stamp + the owner map go into the side record, and the returned
//     created attires the packed image shows in the player's hand are planned to leave their man's state file (PlanDrops).
//   * sub_82901428 (the save worker's file write; S112 STATEKEYS3 review): when the main save's write job (101 / 102, sub_82903030 +E8) has written the
//     packed image, the planned drops are applied (ApplyDrops). Never before: a write that fails or never comes leaves them in the state files.
//   * sub_82B75228 (the Universe roster check, moved here from src\seats.h) and sub_82B62720 (its validity answer): a seat handed over since the Universe
//     last looked answers "gone" inside that scope, so the game's own loop flags him (+7) on the current card and runs its own purge for the seat. The game
//     rebuilds the unplayed auto matches (builder mode 1); special (bit-3) matches are stripped by universe_strip.h (S110 UNISTRIP).
//     The builder's jobs see the seat row-inactive for the rest of that Universe day (universe_rebuild.h, S110 UNIAVAIL), so the new occupant is not booked anew.
// Every guest read / write is bounds-checked against the settled tables (seats 100..499; the payload range). Nothing logs per frame.
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "guest_call.h"
#include "seat_refs.h"
#include "seats.h"
#include "slot_handover_core.h"
#include "state_keys.h"  // S112 STATEKEYS: the created attires based on a seat (export, purge, lay)
#include "superstars.h"
#include "universe_rebuild.h"
#include "universe_strip.h"

REX_EXTERN(sub_827DB798);  // the game's purge of a gone character id (r3 = id)
REX_EXTERN(sub_827DA3E8);  // remove-and-compact of the 256-entry list (r3 = the list, r4 = id): the first match only, returns 0 when none
REX_EXTERN(sub_822554F8);  // title record writer: [r3 + 4 (r4 + 41)] = r5
REX_EXTERN(sub_822C0B18);  // index of r3 in the u16 table 0x82006A00 (235 entries), -1 = none
REX_EXTERN(sub_827DB390);  // the game's init of one 64-byte O4 entry (r3 = the entry): what the new-save init of block B does per id (sub_827F2DC8 +D4)
REX_EXTERN(__imp__sub_8290CBC0);
REX_EXTERN(__imp__sub_829166C0);
REX_EXTERN(__imp__sub_8290C9E8);
REX_EXTERN(__imp__sub_82901428);
REX_EXTERN(__imp__sub_82B75228);
REX_EXTERN(__imp__sub_82B62720);

namespace wwe2k14::slot_handover {

namespace fs = std::filesystem;

// ---- the settled addresses (SEAT2.md section 1; the adversary re-derived each from the listings) ----
constexpr uint32_t kPayloadPtr = 32284;                                    // [save manager + 32284] = the payload (header 28, block A, block B, footer)
constexpr uint32_t kBlockB = 0x83891878;                                   // the profile block's base (B)
constexpr uint32_t kO3 = 0x8390DBFC, kO3Stride = 40;                       // O3: + 40 (id - 100)
constexpr uint32_t kO4 = 0x839155C4, kO4Stride = 64;                       // O4: + 64 id
constexpr uint32_t kO5 = 0x8391D2C4, kO5Stride = 8;                        // O5: + 8 id
constexpr uint32_t kCntA = kBlockB + 0x811C0, kCntB = kBlockB + 0x81398;   // O6: u16 at + 2c each
constexpr uint32_t kCntC = kBlockB + 0x92C30;                              // O6: u8 at + c
constexpr uint32_t kTitles = 0x112828, kTitleStride = 676, kTitleAlt = 164, kTitleCount = 86, kTitleSlots = 2;  // the alternate holders of titles 0..85
constexpr uint32_t kHolderList = 0x121874;                                 // block A + this = the 256 x 12-byte list sub_827DA3E8 compacts
constexpr int kListCap = 256;
constexpr uint32_t kNoTitleHolder = 512;
constexpr size_t kProBankWord = 576;                                       // a profile's entrance bank word (superstars_migrate::kPackBankWord)

// ================================================================ the process state
struct LoadScope {
  int depth = 0;           // > 0 while one of the two load functions runs on this thread
  uint32_t mgr = 0;        // the save manager (r3 at entry)
  uint64_t stamp = 0;      // ImageStamp of the payload, taken BEFORE the original ran
  bool stamped = false;    // the payload was readable
  bool done = false;       // BeforeSeating already ran in this scope (a second row pass in one load never hands over again)
};
inline thread_local LoadScope g_scope;

struct Session {
  bool have = false;                                         // this process loaded a save image and handled it
  uint64_t stamp = 0;                                        // that image
  bool rec_ok = true;                                        // the side record could be read (false: it is never written this boot)
  bool have_entry = false;                                   // the image has an entry (found, or made by adopting)
  Entry entry;                                               // (the loaded entry)
  std::optional<std::map<int, std::string>> next_owners;     // NextOwners of the load: what the next save write records (nullopt = no entry)
};
inline std::mutex g_mx;
inline fs::path g_root;                 // <user data root>
inline Session g_sess;
inline Record g_rec;                    // the side record as this process knows it (published by a load, extended by a write)
inline bool g_rec_known = false;
inline std::set<int> g_pending;         // seats handed over whose Universe check has not looked yet
inline std::set<int> g_answered_logged;
inline std::set<int> g_answered_in_check;  // (g_mx) pending seats the current Universe roster check asked about (answered gone)
inline const st::Roster g_off{};        // loaded == false: MakePlan CARRIES (no hand-over)

inline bool Active() { return superstars::g_active && seats::g_roster.loaded && !seats::g_roster.old_pack; }

// ================================================================ the image stamp
inline bool ImageStampOf(uint8_t* base, uint32_t mgr, uint64_t& out) {
  if (!seats::Plausible(mgr)) return false;
  const uint32_t pay = seats::U32(base, mgr + kPayloadPtr);
  if (!seats::Plausible(pay) || !seats::Readable(pay, uint32_t(kImgEnd))) return false;
  out = ImageStamp(seats::P(base, pay));
  return true;
}

// ================================================================ a seat's own state in guest memory
struct SeatAddrs {
  uint32_t row = 0, pro = 0, e40 = 0, e64 = 0, m8 = 0;
  int c = -1;  // compact index (O6), -1 = none (no O6 part)
  uint32_t ca = 0, cb = 0, cc = 0;  // the u16 counters (0 = the index has none: CntPartsOf) and the u8
};
// false = a table the seat needs is not readable (the roster array pointer empty, an address out of range).
inline bool SeatAt(uint8_t* base, scene_director::Caller& call, int seat, SeatAddrs& a) {
  a = SeatAddrs();
  if (!ValidSeat(seat)) return false;
  const uint32_t rarr = seats::U32(base, seats::kRosterPtr);
  if (!seats::Plausible(rarr) || !seats::RowAddr(rarr, seat, a.row) || !seats::ProfileAddr(seat, a.pro)) return false;
  a.e40 = kO3 + kO3Stride * uint32_t(seat - kFirstSeat);
  a.e64 = kO4 + kO4Stride * uint32_t(seat);
  a.m8 = kO5 + kO5Stride * uint32_t(seat);
  if (!seats::Readable(a.row, seats::kRowSize) || !seats::Readable(a.pro, seats::kProfileSize) || !seats::Readable(a.e40, kE40Bytes) ||
      !seats::Readable(a.e64, kE64Bytes) || !seats::Readable(a.m8, kM8Bytes))
    return false;
  const int32_t c = int32_t(call(sub_822C0B18, {uint64_t(seat)}));  // the game's own lookup (never rebuilt here)
  // (S112 GAPSEATS review) each O6 part by the game's own bound on c (CntPartsOf): a gap seat answers 235..399 and has the byte (235: the counters too)
  if (const CntParts parts = CntPartsOf(c); parts.u8) {
    const uint32_t ca = kCntA + 2u * uint32_t(c), cb = kCntB + 2u * uint32_t(c), cc = kCntC + uint32_t(c);
    if (seats::Readable(cc, 1) && (!parts.u16 || (seats::Readable(ca, 2) && seats::Readable(cb, 2)))) {
      a.c = c, a.cc = cc;
      if (parts.u16) a.ca = ca, a.cb = cb;
    }
  }
  return true;
}

inline std::string Stamp() {  // a file-name stamp: seconds since the epoch
  return std::to_string(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

// (S112 STATEKEYS2) The away table of the records in memory now (state_keys_core.h Away): set from the loaded image's entry at a load (BeforeSeating),
// changed by every purge (PurgeSeat), lay (LayState) and LayAwayRefs, written into the entry of every save write (OnSaveWritten). Its own lock: OnSaveWritten
// reads it under g_mx, and nothing here takes g_mx inside it.
inline std::mutex g_away_mx;
inline state_keys::Away g_away;
inline state_keys::Away AwayNow() {
  std::lock_guard lock(g_away_mx);
  return g_away;
}
inline void SetAway(state_keys::Away a) {
  std::lock_guard lock(g_away_mx);
  g_away = std::move(a);
}

// (S112 STATEKEYS3) The created attires that came back into the image in memory (LayState): key -> (the slot in his file, its stamp) -> the slot it landed
// in. His next export and the next save write (DropReturned) drop from his file each one whose slot shows the player's hand (state_keys_core.h
// ReturnedGone), so a delete or an edit after its return is final. Cleared by every load (EnterLoad: the memory they came back into is replaced). Own lock.
using Landed = std::map<std::pair<int, uint32_t>, int>;
inline std::mutex g_back_mx;
inline std::map<std::string, Landed> g_back;
inline Landed BackOf(const std::string& key) {
  std::lock_guard lock(g_back_mx);
  const auto it = g_back.find(key);
  return it == g_back.end() ? Landed() : it->second;
}
inline void SetBack(const std::string& key, Landed b) {
  std::lock_guard lock(g_back_mx);
  if (b.empty()) g_back.erase(key);
  else g_back[key] = std::move(b);
}
// (S112 STATEKEYS3 review) The returned attires the last save pack showed in the player's hand (key -> (slot in his file, stamp)): planned at the pack
// against the packed image (PlanDrops), dropped from the state files only once the game's own write of that image has succeeded (ApplyDrops, the hook of
// sub_82901428). Every pack replaces the plan; a load clears it (EnterLoad: that image is not the one written). g_back_mx.
inline std::map<std::string, std::set<std::pair<int, uint32_t>>> g_drops;
// (S112 STATEKEYS3 review) Every read-modify-write of a state file: ExportSeat (game thread) and ApplyDrops (the save worker's thread).
inline std::mutex g_file_mx;

// (S112 STATEKEYS2 review) A created superstar is its record AND its package <profile>\545408B2\00000001\NNCustomSuperStar.cas\SaveData.Dat (caw_save.md
// 5.8: the sweep sub_8290C220, run after every load and save, clears a USED record whose package is missing or carries another stamp). A moved attire's
// package is copied beside his state file (state\<KEY>.cas\NN_SSSSSSSS.Dat) before its slot is emptied, and put back before its record is. The profile
// folder is the one under the user data root that holds the main save (SaveData.dat); none, or more than one: nothing moves (the attire stays in its slot).
inline fs::path SaveTitleDir() {
  fs::path found;
  int n = 0;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(g_root, ec)) {
    std::error_code ec2;
    if (!e.is_directory(ec2)) continue;
    const fs::path t = e.path() / "545408B2";
    if (fs::is_regular_file(t / "00000001" / "SaveData.dat" / "SaveData.Dat", ec2)) found = t, ++n;
  }
  return n == 1 ? found : fs::path();
}
inline fs::path PackagePath(const fs::path& title, int slot) {
  char name[32];
  std::snprintf(name, sizeof(name), "%02dCustomSuperStar.cas", slot);
  return title / "00000001" / name / "SaveData.Dat";
}
inline fs::path PackageCopyPath(const std::string& key, const state_keys::CawMove& m) {
  const fs::path st = StatePath(g_root, key);
  if (st.empty()) return {};
  char name[32];
  std::snprintf(name, sizeof(name), "%02d_%08X.Dat", int(m.slot), unsigned(m.Stamp()));
  return st.parent_path() / (key + ".cas") / name;
}
// `from` copied over `to` (its folders made; an equal `to` is left), then read back equal. false = not done.
inline bool CopyChecked(const fs::path& from, const fs::path& to) {
  std::string a, b;
  if (!sc::detail::ReadAll(from, a) || a.empty()) return false;
  if (sc::detail::ReadAll(to, b) && b == a) return true;
  std::error_code ec;
  fs::create_directories(to.parent_path(), ec);
  std::string err;
  if (!sc::detail::WriteAtomic(to, a, &err)) return false;
  return sc::detail::ReadAll(to, b) && b == a;
}
// (S112 STATEKEYS3) Whether the profile holds a package file for slot i. `title` empty (no single profile folder) or a file-system error: true, so no slot
// is taken as free and nothing is dropped.
inline bool PackageThere(const fs::path& title, int slot) {
  if (title.empty()) return true;
  std::error_code ec;
  const bool there = fs::exists(PackagePath(title, slot), ec);
  return there || bool(ec);
}
// (S112 STATEKEYS3) A move of his file is needed no more: a slot holds its record (the game's memory holds it again), or it came back (`back`) and the slot
// it landed in shows the player's hand (state_keys_core.h ReturnedGone).
inline bool NeedsNoKeep(uint8_t* base, uint32_t rarr, const state_keys::CawMove& m, const Landed& back, const fs::path& title) {
  if (state_keys::CawThere(base, rarr, m)) return true;
  const auto it = back.find({int(m.slot), m.Stamp()});
  return it != back.end() && state_keys::ReturnedGone(state_keys::CawRec(base, rarr, it->second), PackageThere(title, it->second));
}

// O1..O6 of a seat, read from live memory (= the loaded image, before any purge). (S112 STATEKEYS) Plus his allies / rivals as the men they name
// (`owners` = seat -> the key of the man whose rows the memory holds at that seat) and the created attires based on his seat (state_keys.h).
inline bool ReadOwnState(uint8_t* base, const SeatAddrs& a, int seat, const std::map<int, std::string>& owners, State& s) {
  s = State();
  s.seat = uint16_t(seat);
  std::memcpy(s.row.data(), seats::P(base, a.row), kRowBytes);
  std::memcpy(s.pro.data(), seats::P(base, a.pro), kProBytes);
  std::memcpy(s.e40.data(), seats::P(base, a.e40), kE40Bytes);
  std::memcpy(s.e64.data(), seats::P(base, a.e64), kE64Bytes);
  std::memcpy(s.m8.data(), seats::P(base, a.m8), kM8Bytes);
  s.bank = seats::Be16(s.pro.data() + kProBankWord);
  s.frame_sig = seats::g_roster.frame.has_sig ? seats::g_roster.frame.sig : 0;
  if (a.c >= 0) {
    s.has_cnt = true;  // (a seat whose index has no counters records them as 0: the game keeps none for it)
    if (a.ca) std::memcpy(s.cnt.data(), seats::P(base, a.ca), 2), std::memcpy(s.cnt.data() + 2, seats::P(base, a.cb), 2);
    s.cnt[4] = *seats::P(base, a.cc);
  }
  s.has_refs = true;
  s.refs = state_keys::PackRefs(s.row.data(), seats::g_roster, owners);
  s.caws = state_keys::MovesOf(base, seats::U32(base, seats::kRosterPtr), seat);  // (S112 STATEKEYS2) ExportSeat copies their packages, PurgeSeat empties their slots
  return true;
}

inline bool ReadStateOf(int seat, const std::string& key, State& s);  // (below: the state a character left on disk)

// Exports the seat's state for `key` to <root>\superstars\state\<KEY>.bin (written, read back, compared). false = it failed and the seat must stay as it is.
// `owners` = whose rows the memory holds at each seat (ReadOwnState).
inline bool ExportSeat(uint8_t* base, scene_director::Caller& call, int seat, const std::string& key, const std::map<int, std::string>& owners, State& out,
                       size_t& bytes, std::string& why) {
  SeatAddrs a;
  if (!SeatAt(base, call, seat, a)) { why = "the seat's tables are not readable"; return false; }
  const fs::path path = StatePath(g_root, key);
  if (path.empty()) { why = "'" + key + "' is not a character key"; return false; }
  ReadOwnState(base, a, seat, owners, out);
  // (S112 STATEKEYS2) his slots that wait for a man not seated name that man in his file (PurgeSeat then drops his entries of the away table)
  {
    const state_keys::Away away = AwayNow();
    const auto mine = away.find(key);
    if (mine != away.end()) state_keys::MergeAway(out.refs, out.row.data(), mine->second);
  }
  std::lock_guard file_lock(g_file_mx);  // (S112 STATEKEYS3 review) his file is read and written below; ApplyDrops rewrites it from the save worker
  // (S112 STATEKEYS2 review) his created attires MOVE with him: each one's package is copied beside his file first (one whose package cannot be copied
  // stays in its slot, based on this seat, and is not in his file); then every attire of his previous file that is not back in its slot is carried (it
  // waits for its slot: nothing of his file is dropped but what the game's memory holds again). A previous file that is refused is put aside (ReadStateOf).
  {
    const uint32_t rarr = seats::U32(base, seats::kRosterPtr);
    const Landed back = BackOf(key);  // (S112 STATEKEYS3) his attires that came back into this image
    const fs::path title = out.caws.empty() && back.empty() ? fs::path() : SaveTitleDir();
    std::vector<state_keys::CawMove> moving;
    for (const state_keys::CawMove& m : out.caws) {
      const fs::path copy = PackageCopyPath(key, m);
      if (!title.empty() && !copy.empty() && CopyChecked(PackagePath(title, m.slot), copy)) moving.push_back(m);
      else
        REXLOG_WARN("[wwe2k14][handover] seat {}: {}'s created attire in slot {} stays in its slot: {}", seat, key, int(m.slot),
                    title.empty() ? "no single save folder under the user data folder" : "its package could not be copied beside his state file");
    }
    State prev;
    const std::vector<state_keys::CawMove> old = ReadStateOf(seat, key, prev) ? prev.caws : std::vector<state_keys::CawMove>();
    out.caws = state_keys::CarryCaws(std::move(moving), old, [&](const state_keys::CawMove& m) { return NeedsNoKeep(base, rarr, m, back, title); });
  }
  if (!WriteState(path, out, why)) return false;
  SetBack(key, {});  // (S112 STATEKEYS3) his file holds what memory holds now: none of his counts as come back any more
  std::error_code ec;
  bytes = size_t(fs::file_size(path, ec));
  return true;
}

// The game's purge for a left seat (SEAT2.md 3.3 + the corrections): the game's own sub_827DB798, then the 256-entry list, then the alternate title
// holders. Then the seat's O3..O6 are cleared (the old man's bytes are exported; they must not stay on the seat for the next man).
// (S112 STATEKEYS2) `gone` = the key of the man who leaves; `stay` = seat -> key of the men whose rows stay in memory (the slots naming his seat wait for
// him under them, in the away table).
inline void PurgeSeat(uint8_t* base, scene_director::Caller& call, int seat, const std::string& gone, const std::map<int, std::string>& stay, int& list_removed,
                      int& titles_cleared) {
  list_removed = 0, titles_cleared = 0;
  call(sub_827DB798, {uint64_t(seat)});
  const uint32_t rarr = seats::U32(base, seats::kRosterPtr);
  if (!seats::Plausible(rarr)) return;
  for (int i = 0; i < kListCap; ++i) {  // the game's remover takes the first match only
    if (call(sub_827DA3E8, {uint64_t(rarr) + kHolderList, uint64_t(seat)}) == 0) break;
    ++list_removed;
  }
  const uint32_t titles = rarr + kTitles;
  if (seats::Readable(titles, kTitleStride * kTitleCount)) {
    for (uint32_t t = 0; t < kTitleCount; ++t)
      for (uint32_t k = 0; k < kTitleSlots; ++k)
        if (seats::Be32(seats::P(base, titles + kTitleStride * t + kTitleAlt + 4 * k)) == uint32_t(seat)) {
          call(sub_822554F8, {uint64_t(titles) + kTitleStride * t, k, kNoTitleHolder});
          ++titles_cleared;
        }
  }
  // S112 REFLEAK: what the game's purge does not reach (seat_refs.h): every MY WWE ally / rival slot naming the seat, and the seat's own Universe
  // counters and friend / enemy lists, would pass to the next man in the seat. (S112 STATEKEYS2) Each slot emptied waits for him (the away table) and names
  // him again when he is seated; his own entries went into his state file (ExportSeat) and leave the table.
  state_keys::Away away = AwayNow();
  seat_refs::PurgeLeftRefs(base, call, rarr, seat, seat_refs::Memo{gone, &stay, &away});
  away.erase(gone);
  // S112 STATEKEYS2 (review): every created attire his state file holds (exported just before, its package copied beside it) leaves its slot while the slot
  // still holds that record: the slot becomes the game's own empty slot (2924 zero bytes), free for a new created superstar (Create a Superstar's NEW
  // search sub_83395EC8 takes the first slot whose used test answers 0). Its record and package wait in his file; LayState writes them back. Slots naming
  // the emptied record wait no more (its holder "#<slot>" leaves the away table).
  {
    State mine;
    std::string pe;
    const fs::path path = StatePath(g_root, gone);
    if (!path.empty() && ReadState(path, mine, pe)) {
      const std::vector<int> emptied = state_keys::VacateMoved(base, rarr, mine.caws);
      for (int slot : emptied) away.erase(state_keys::IdHolder(slot));
      if (!emptied.empty())
        REXLOG_INFO("[wwe2k14][handover] seat {}: {} created attire(s) of {} leave their slots with him (kept in his state file)", seat, emptied.size(), gone);
    } else if (!path.empty()) {
      REXLOG_WARN("[wwe2k14][handover] seat {}: the state file of {} could not be read back ({}): his created attires stay in their slots", seat, gone, pe);
    }
  }
  SetAway(std::move(away));
  // The seat's O3..O6 back to what a never-edited character holds (the game's new-save init of block B, sub_827F2DC8): O3 / O5 cleared (+20 memset),
  // O4 = the game's own record (sub_827DB390, +D4: NOT zero: +4 = 42, +44 = 1), O6 = FreshCnt (the u8 is 1: +11C sub_827D8A38). (review of H-B)
  SeatAddrs a;
  if (SeatAt(base, call, seat, a)) {
    std::memset(seats::P(base, a.e40), 0, kE40Bytes);
    call(sub_827DB390, {a.e64});
    std::memset(seats::P(base, a.m8), 0, kM8Bytes);
    if (a.c >= 0) {
      const std::array<uint8_t, 5> f = FreshCnt();
      if (a.ca) std::memcpy(seats::P(base, a.ca), f.data(), 2), std::memcpy(seats::P(base, a.cb), f.data() + 2, 2);
      *seats::P(base, a.cc) = f[4];
    }
  }
}

// (S112 STATEKEYS) who sits where once the hand-over running now is done (key -> seat): a laid state's allies / rivals name these seats (LayState); a man
// not among them is not seated (his slot -> 512). Set before the arrivals: by BeforeSeating (the load's next owners) and by src\seat_bind.h DoFlip (the
// flip's outcome). (g_mx)
inline std::map<std::string, int> g_lay_seats;
inline void SetLayOwners(const std::map<int, std::string>& owners) {
  std::lock_guard lock(g_mx);
  g_lay_seats = state_keys::SeatsOf(owners);
}
inline std::map<std::string, int> LaySeats() {
  std::lock_guard lock(g_mx);
  return g_lay_seats;
}

// Lays a state over the seat the card was just seated at (SEAT2.md 2.5). The live row / profile now hold the card's. (S112 STATEKEYS2) `key` = the man laid:
// his slots that wait for a man not seated are his entries of the away table.
inline void LayState(uint8_t* base, const SeatAddrs& a, int seat, const State& s, const std::string& key, std::string& what) {
  uint8_t card_row[kRowBytes], card_pro[kProBytes], row[kRowBytes], pro[kProBytes];
  std::memcpy(card_row, seats::P(base, a.row), kRowBytes);
  std::memcpy(card_pro, seats::P(base, a.pro), kProBytes);
  RetargetRow(s.row.data(), card_row, s.seat, seat, row);
  // S112 STATEKEYS: his allies / rivals laid as the seats their men hold once this hand-over is done (a man not seated: 512). A version-1 file names seats,
  // not men: its slots naming a frame seat are emptied.
  const state_keys::Laid refs = state_keys::LayRefs(row, s.has_refs ? &s.refs : nullptr, seats::g_roster, LaySeats());
  {  // (S112 STATEKEYS2) a slot whose man is not seated waits for him under this man's key (LayAwayRefs names him when he is seated)
    state_keys::Away away = AwayNow();
    if (refs.waiting.empty()) away.erase(key);
    else away[key] = refs.waiting;
    SetAway(std::move(away));
  }
  std::string pw;
  RetargetProfile(s.pro.data(), card_pro, s.seat, int(s.bank), seat, pro, &pw);
  std::memcpy(seats::P(base, a.row), row, kRowBytes);
  std::memcpy(seats::P(base, a.pro), pro, kProBytes);
  std::memcpy(seats::P(base, a.e40), s.e40.data(), kE40Bytes);
  std::memcpy(seats::P(base, a.e64), s.e64.data(), kE64Bytes);
  std::memcpy(seats::P(base, a.m8), s.m8.data(), kM8Bytes);
  if (s.has_cnt && a.c >= 0) {
    if (a.ca) std::memcpy(seats::P(base, a.ca), s.cnt.data(), 2), std::memcpy(seats::P(base, a.cb), s.cnt.data() + 2, 2);
    *seats::P(base, a.cc) = s.cnt[4];
  }
  // S112 STATEKEYS2 (review) / STATEKEYS3: his created attires go back based on this seat (state_keys_core.h WhereBack): found in a slot already, into
  // their own slot while it is free, else into the lowest free slot (the game's empty slot with no package file); the package first, from the copy beside
  // his file, under the slot's own file name (a record without its package is cleared by the sweep). With no free slot one waits in his file (his next
  // export carries it). Each one back is remembered (g_back): his file drops it once its slot shows the player's hand. A version-2 file's parked ones are
  // based on him again (each only while it is still the record he left).
  const uint32_t rarr = seats::U32(base, seats::kRosterPtr);
  int back = 0, moved = 0, taken = 0, unput = 0;
  const fs::path title = s.caws.empty() ? fs::path() : SaveTitleDir();
  std::set<int> claimed;
  Landed landed;
  std::string moves;
  for (const state_keys::CawMove& m : s.caws) {
    const state_keys::Place p = state_keys::WhereBack(
        m, [&](int i) -> const uint8_t* { return state_keys::CawRec(base, rarr, i); }, [&](int i) { return !PackageThere(title, i); }, claimed);
    if (p.how == state_keys::Back::kWait) { ++taken; continue; }
    if (p.how != state_keys::Back::kThere) {  // a free slot: its package first, then the record
      const fs::path copy = PackageCopyPath(key, m);
      if (title.empty() || copy.empty() || !CopyChecked(copy, PackagePath(title, p.slot))) { ++unput; continue; }
    }
    state_keys::Restore(state_keys::CawRec(base, rarr, p.slot), m, seat, seats::g_roster);
    claimed.insert(p.slot);
    landed[{int(m.slot), m.Stamp()}] = p.slot;
    if (p.how == state_keys::Back::kMoved) ++moved, moves += " " + std::to_string(int(m.slot)) + "->" + std::to_string(p.slot);
    else ++back;
  }
  SetBack(key, std::move(landed));
  const int relinked = state_keys::RelinkAttires(base, rarr, s.base, seat);
  what = pw;
  if (refs.emptied) what += " " + std::to_string(refs.emptied) + " ally / rival slot(s) emptied (" + std::to_string(refs.waiting.size()) + " wait for their man)";
  if (refs.moved) what += " " + std::to_string(refs.moved) + " ally / rival slot(s) follow their man to another seat";
  if (back + relinked) what += " " + std::to_string(back + relinked) + " created attire(s) back with him";
  if (moved) what += " " + std::to_string(moved) + " created attire(s) back with him in another free slot (" + moves.substr(1) + ": theirs is taken)";
  if (taken) what += " " + std::to_string(taken) + " created attire(s) wait in his state file (their slot is taken and no created-superstar slot is free)";
  if (unput) what += " " + std::to_string(unput) + " created attire(s) wait in his state file (the package could not be put back)";
  if (relinked < int(s.base.size())) what += " " + std::to_string(int(s.base.size()) - relinked) + " created attire(s) left parked (changed or gone since he left)";
}

// The player-facing note: a clause on LINE 1 of <mods>\superstars\game_status.txt ("in N, ..., K imported superstar(s) may show ..."), the line the
// launchers read and word (src\importer\screen_text.h GameStatusSentence). 0 removes it. (review of H-B: a second line was read by nobody)
inline void SetStatusNote(int unseen) {
  try {
    if (mods::g_dir.empty()) return;
    const std::string line = superstars_fit::ReadStatus(mods::g_dir);
    const std::string want = WithUnseenClause(line, unseen);
    if (want != line) superstars::WriteStatus(want);
  } catch (...) {
  }
}

// The state a character left on disk (state\<KEY>.bin). false = none, or refused: a state file that is there and refused is NEVER overwritten by his next
// export; it is put aside (renamed) and said so.
inline bool ReadStateOf(int seat, const std::string& key, State& s) {
  const fs::path path = StatePath(g_root, key);
  std::error_code ec;
  if (path.empty() || !fs::exists(path, ec)) return false;
  std::string e2;
  if (ReadState(path, s, e2)) return true;
  const fs::path aside = path.parent_path() / (key + ".bad-" + Stamp());
  fs::rename(path, aside, ec);
  REXLOG_WARN("[wwe2k14][handover] seat {}: the state file of {} is refused ({}): {} as {}", seat, key, e2, ec ? "could NOT be renamed aside" : "renamed aside",
              sc::detail::U8(aside.filename()));
  return false;
}

// ================================================================ a guest in session (src\seat_bind.h, SEAT3.md section 2)
// The guests seated now (a page bound them): seat -> key. (g_mx) A save written now records them as the owners of those seats, with the word `guest`.
inline std::map<int, std::string> g_guest_owner;
// (S112 GUESTKEEP) the guests the last load KEPT (seat -> key: MakePlan's restores; nothing of theirs was purged), handed ONCE to the row pass that follows the
// load (src\seat_bind.h OnRowPass), whose first bind seats each back into his own seat. No value = no load since the last take (a row pass with no load keeps
// what the pager holds). (g_mx)
inline std::optional<std::map<int, std::string>> g_load_guests;
inline RestoreWindow g_restoring;  // (S112 GUESTKEEP) the restored seats whose guest is not seated yet: valid in the Universe roster check (RestoringValid). (g_mx)
inline std::optional<std::map<int, std::string>> TakeLoadGuests() {
  std::lock_guard lock(g_mx);
  std::optional<std::map<int, std::string>> r;
  r.swap(g_load_guests);
  return r;
}

// (S112 STATEKEYS) seat -> the key of the man whose rows each seat holds NOW: the load's next owners (the residents when no load ran) and the guests seated
// in session. A state exported in session names its allies / rivals through it (ReadOwnState).
inline std::map<int, std::string> OwnersNow() {
  std::lock_guard lock(g_mx);
  std::map<int, std::string> m;
  if (g_sess.next_owners) m = *g_sess.next_owners;
  else
    for (const st::Resident& x : seats::g_roster.res) m[x.seat] = x.key;
  for (const auto& kv : g_guest_owner) m[kv.first] = kv.second;
  return m;
}

// A guest leaves his seat in session: the same two steps a load makes for a man who leaves (BeforeSeating): his state is exported to state\<KEY>.bin (written,
// read back), THEN the game's own purge runs for the seat. false = the export failed: nothing was purged and the seat is as it was (Settle's rule).
// (S112 STATEKEYS) The two steps are callable apart: a flip exports EVERY leaving guest before it purges any seat (a purge empties the ally / rival slots
// naming its seat in every row, so a guest leaving with his ally would export those slots already emptied).
inline bool GuestExports(uint8_t* base, scene_director::Caller& call, int seat, const std::string& key, size_t& bytes, std::string& why) {
  if (g_root.empty()) { why = "no user data folder (the state cannot be kept)"; return false; }
  State s;
  return ExportSeat(base, call, seat, key, OwnersNow(), s, bytes, why);
}
// (S112 STATEKEYS2) `key` = the man who leaves, `stay` = seat -> key of the men whose rows stay (src\flip_order_core.h Stay).
inline void GuestPurged(uint8_t* base, scene_director::Caller& call, int seat, const std::string& key, const std::map<int, std::string>& stay) {
  int removed = 0, titles = 0;
  PurgeSeat(base, call, seat, key, stay, removed, titles);
}
inline bool GuestLeaves(uint8_t* base, scene_director::Caller& call, int seat, const std::string& key, size_t& bytes, std::string& why) {
  if (!GuestExports(base, call, seat, key, bytes, why)) return false;
  std::map<int, std::string> stay = OwnersNow();
  stay.erase(seat);
  GuestPurged(base, call, seat, key, stay);
  return true;
}

// A guest arrives at a seat his card's rows were just written to (row + profile): his own earlier state, if he has one, is laid over them (BeforeSeating's step 3).
// Returns the words for the log.
inline std::string GuestArrives(uint8_t* base, scene_director::Caller& call, int seat, const std::string& key) {
  SeatAddrs ad;
  State s;
  if (g_root.empty() || !SeatAt(base, call, seat, ad) || !ReadStateOf(seat, key, s)) return "from the card";
  std::string what;
  LayState(base, ad, seat, s, key, what);
  return "own state laid over" + (what.empty() ? std::string() : " (" + what + ")");
}

// What the in-memory owner map and the pending list learn from a bind: the leaving man's seat awaits the Universe check's purge (BeforeSeating's own rule for a
// seat a load purged); the guest seated now is the owner a save written now records.
inline void OnSessionBind(int s, const std::string& leave_key, const std::string& arrive_key, bool guest) {
  std::lock_guard lock(g_mx);
  if (!leave_key.empty()) g_pending.insert(s);
  if (!guest) return;
  g_restoring.Close(s);  // (S112 GUESTKEEP) any bind of a restored seat ends its window: he is seated (an occupant), or he left / the seat was emptied
  // (S112 GUESTKEEP) a guest the load restored is in the load's owner map; once he leaves, the next save write must not name him there (the next load would
  // restore him into a purged seat and export its cleared bytes over his state file)
  if (!leave_key.empty() && g_sess.next_owners) {
    const auto it = g_sess.next_owners->find(s);
    if (it != g_sess.next_owners->end() && it->second == leave_key) g_sess.next_owners->erase(it);
  }
  if (arrive_key.empty()) g_guest_owner.erase(s);
  else g_guest_owner[s] = arrive_key;
}
// A load replaced the rows: no guest is seated any more (the load's own plan left them).
inline void OnSessionReset() {
  std::lock_guard lock(g_mx);
  g_guest_owner.clear();
}

// (S112 STATEKEYS2) A seat the lay map gave to `key`, who could not be seated (src\seat_bind.h DoFlip): every slot laid naming it holds nobody, and each is
// remembered as naming him. `stay` = the lay map's owners without him.
inline void ForgetArrival(uint8_t* base, int seat, const std::string& key, const std::map<int, std::string>& stay) {
  state_keys::Away away = AwayNow();
  seat_refs::ClearRefsTo(base, seats::U32(base, seats::kRosterPtr), seat, seat_refs::Memo{key, &stay, &away});
  SetAway(std::move(away));
}
// (S112 STATEKEYS2) After a hand-over's arrivals (BeforeSeating step 3, DoFlip step 3): every slot of the away table whose man is seated now (the lay map)
// and whose holder's record is there names his seat again, while it is still empty. Returns the slots laid.
inline int LayAwayRefs(uint8_t* base) {
  const uint32_t rarr = seats::U32(base, seats::kRosterPtr);
  if (!seats::Plausible(rarr)) return 0;
  state_keys::Away away = AwayNow();
  const state_keys::AwayLaid n = state_keys::LayAway(away, LaySeats(), [&](int id) { return state_keys::RecordAt(base, rarr, id); });
  SetAway(std::move(away));
  if (n.laid || n.dropped)
    REXLOG_INFO("[wwe2k14][handover] {} ally / rival slot(s) name their man again (he is seated); {} left as the player set them", n.laid, n.dropped);
  return n.laid;
}

// ================================================================ the hand-over (in a load scope, at the row pass)
inline void BeforeSeating(PPCContext& ctx, uint8_t* base) {
  LoadScope& ls = g_scope;
  if (ls.depth <= 0 || ls.done) return;  // (the DLC pass end reaches the row pass with no load: nothing to hand over there)
  ls.done = true;
  {
    std::lock_guard lock(g_mx);
    g_load_guests = std::map<int, std::string>();  // (S112 GUESTKEEP) a load: nobody is kept unless the plan below keeps him
    g_restoring = RestoreWindow();                 // (nor answered valid)
  }
  if (g_root.empty()) return;
  if (!ls.stamped) {
    REXLOG_WARN("[wwe2k14][handover] load: the save image was not readable at the load: no hand-over this time");
    SetAway(state_keys::Away());  // (S112 STATEKEYS2) no entry: no slot waits for anybody
    std::lock_guard lock(g_mx);
    g_sess = Session();
    universe_rebuild::LoadHeld(false, {});  // S110 UNIAVAIL: no entry, no hold
    return;
  }
  scene_director::Caller call(ctx, base);
  const uint64_t stamp = ls.stamp;
  Record rec;
  std::string err;
  const bool rec_ok = ReadRecord(RecordPath(g_root), rec, err);
  if (!rec_ok) REXLOG_WARN("[wwe2k14][handover] the side record is not usable ({}): nothing is handed over and the record is not written this boot", err);
  for (const std::string& n : rec.notes) REXLOG_WARN("[wwe2k14][handover] {}", n);
  const Entry* owner = rec_ok ? rec.Find(stamp) : nullptr;
  const bool active = Active() && seats::Plausible(seats::U32(base, seats::kRosterPtr));
  const st::Roster& R = active ? seats::g_roster : g_off;

  const Plan plan = MakePlan(owner, R);
  const char* kind = plan.carry ? "carried" : owner ? "found" : (!rec_ok || rec.entries.empty()) ? "adopted" : "unknown";
  int unknown_seats = 0;
  if (plan.adopt && rec_ok && !rec.entries.empty()) {  // an image the record never saw, and the newest one it knew says other men: say so
    const Entry& newest = rec.entries.front();
    for (const st::Resident& x : seats::g_roster.res) {
      const std::string* o = OwnerOf(newest, x.seat);
      if (!o || *o != x.key) ++unknown_seats;
    }
    if (unknown_seats)
      REXLOG_WARN("[wwe2k14][handover] {} imported superstar(s) may show another superstar's saved edits: this save was not seen before (it is adopted as it is)",
                  unknown_seats);
  }
  SetStatusNote(unknown_seats);

  // (S112 STATEKEYS2) the away table of the image's records: the loaded entry's (no entry = no slot waits for anybody)
  SetAway(owner ? owner->away : state_keys::Away());
  // 1. export every leaving man FIRST (the purge rewrites his profile +1256..+1271, his O10 and his title rows)
  std::set<int> failed;
  std::map<std::string, State> exported;
  std::map<int, size_t> bytes;
  std::map<int, std::string> why;
  // (S112 STATEKEYS) whose rows the image holds at each seat: a state exported here names its allies / rivals through it
  const std::map<int, std::string> image_owners = owner ? owner->owners : std::map<int, std::string>();
  for (const SeatKey& l : plan.leaves) {
    State s;
    size_t n = 0;
    std::string w;
    if (ExportSeat(base, call, l.seat, l.key, image_owners, s, n, w)) exported[l.key] = s, bytes[l.seat] = n;
    else failed.insert(l.seat), why[l.seat] = w;
  }
  // 1b. (S112 GUESTKEEP) every guest the save seated (`guest`) is kept: his own state exported as the image holds it (the bind lays these bytes back), BEFORE
  // any purge below; nothing of his is purged and this load does not make his seat pending (a seat the entry already had pending stays so: NextPending)
  std::map<int, std::string> kept_guests;
  for (const SeatKey& g : plan.restores) {
    State s;
    size_t n = 0;
    std::string w;
    kept_guests[g.seat] = g.key;
    if (ExportSeat(base, call, g.seat, g.key, image_owners, s, n, w))
      REXLOG_INFO("[wwe2k14][handover] seat {}: {} (the save's guest) is kept: state exported ({} bytes), not purged; the pager binds him back first", g.seat, g.key, n);
    else
      REXLOG_WARN("[wwe2k14][handover] seat {}: {} (the save's guest) is kept, but his state could not be exported ({}): the bind lays his last state file", g.seat, g.key, w);
  }
  const Outcome out = Settle(plan, failed);

  // 2. purge every left seat (a seat whose export failed is kept as it was). (S112 STATEKEYS2) The slots naming a left seat wait, in the away table, under
  // the men whose rows stay (the image's owners without every left seat)
  std::map<int, std::string> left_text;
  const std::map<int, std::string> stay = StayOwners(image_owners, out);
  for (const SeatAction& a : out.seats) {
    if (!a.proceed || a.leave.empty()) continue;
    int lr = 0, tc = 0;
    PurgeSeat(base, call, a.seat, a.leave, stay, lr, tc);
    left_text[a.seat] = a.leave + " leaves (state exported, " + std::to_string(bytes[a.seat]) + " bytes), purged";
  }
  // 3. seat every arrival from his card, then lay his own state over it. (S112 STATEKEYS) A laid state's allies / rivals name the seats their men hold once
  // this load is done: the next save write's owners (the restored guests among them: their seats are in no action of the plan)
  const std::optional<std::map<int, std::string>> next = NextOwners(owner, R, plan, out);
  SetLayOwners(next ? *next : std::map<int, std::string>());
  int moved = 0;
  for (const SeatAction& a : out.seats) {
    if (!a.proceed) {
      REXLOG_WARN("[wwe2k14][handover] seat {}: export failed ({}): kept as it was", a.seat, failed.count(a.seat) ? why[a.seat] : a.why);
      continue;
    }
    ++moved;
    std::string arrive = "nobody arrives";
    if (!a.arrive.empty()) {
      seats::Resident* r = seats::g_roster.BySeat(a.seat);
      SeatAddrs ad;
      if (!r || !SeatAt(base, call, a.seat, ad)) {
        arrive = a.arrive + " could not be seated (his seat's tables are not readable)";
      } else {
        seats::SeatResident(call, base, *r, ad.row, ad.pro);
        State s;
        bool have = false;
        const auto ex = exported.find(a.arrive);
        if (ex != exported.end()) s = ex->second, have = true;
        else have = ReadStateOf(a.seat, a.arrive, s);
        std::string what;
        if (have) LayState(base, ad, a.seat, s, a.arrive, what);
        arrive = a.arrive + " arrives (" + (have ? "own state laid over" : "from the card") + ")";
        if (have && !what.empty()) REXLOG_INFO("[wwe2k14][handover] seat {}: re-targeted from seat {}:{}", a.seat, s.seat, what);
      }
    }
    REXLOG_INFO("[wwe2k14][handover] seat {}: {}; {}", a.seat, left_text.count(a.seat) ? left_text[a.seat] : std::string("nobody left"), arrive);
  }
  LayAwayRefs(base);  // (S112 STATEKEYS2) every slot that waits for a man seated now names him again

  // 4. the next save write's owner map, the pending list, the loaded entry
  Session sess;
  sess.have = true, sess.stamp = stamp, sess.rec_ok = rec_ok;
  sess.next_owners = next;
  std::vector<int> pend = NextPending(owner, out);
  std::set<int> pending;
  for (int p : pend) {
    if (st::KeepUniverseState(seats::g_roster, uint32_t(p))) {  // a held seat is never handed over (MakePlan): both at once is a fault, not a case
      REXLOG_ERROR("[wwe2k14][handover] seat {} is both held and pending a Universe purge: the purge is dropped (a held seat keeps its state)", p);
      continue;
    }
    pending.insert(p);
  }
  if (owner) sess.entry = *owner, sess.have_entry = true;
  if (plan.adopt && rec_ok && sess.next_owners) {  // the entry is written at once: a library change before the first save write is still handed over next boot
    Entry e = MakeEntry(stamp, FrameWord(R), *sess.next_owners, {}, nullptr);
    sess.entry = e, sess.have_entry = true;
    Prepend(rec, e, stamp);
    std::string werr;
    if (!WriteRecord(RecordPath(g_root), rec, &werr)) REXLOG_WARN("[wwe2k14][handover] the side record could not be written: {}", werr);
  }
  {
    std::lock_guard lock(g_mx);
    g_sess = std::move(sess);
    g_rec = std::move(rec);
    g_rec_known = rec_ok;
    g_pending = pending;
    g_answered_logged.clear();
    g_restoring.Open(kept_guests);           // (S112 GUESTKEEP) valid in the Universe roster check until the restore flip seats them
    g_load_guests = std::move(kept_guests);  // (S112 GUESTKEEP) for the row pass that follows
    universe_rebuild::LoadHeld(g_sess.have_entry, g_sess.entry.held);  // S110 UNIAVAIL: this save's hold, never the last save's
  }
  REXLOG_INFO("[wwe2k14][handover] load: image {} entry {}; {} seat(s) change hands", Hex16(stamp), kind, moved);
}

// ================================================================ the save write
// (S112 STATEKEYS3, review) At a save PACK (the payload is the live image now): every attire that came back into this image and whose landing slot shows
// the player's hand (state_keys_core.h ReturnedGone: kept or edited with its package file, or deleted with its package file gone) is PLANNED to leave his
// state file. The plan replaces the last one (a pack the player declined is never written). Nothing is dropped here: the save file is written later, by
// the save worker (job 101 / 102), and may fail or never come.
inline void PlanDrops(uint8_t* base) {
  std::map<std::string, Landed> all;
  {
    std::lock_guard lock(g_back_mx);
    all = g_back;
  }
  std::map<std::string, std::set<std::pair<int, uint32_t>>> plan;
  const uint32_t rarr = all.empty() || g_root.empty() ? 0 : seats::U32(base, seats::kRosterPtr);
  if (rarr && seats::Plausible(rarr)) {
    const fs::path title = SaveTitleDir();
    for (const auto& [key, back] : all)
      for (const auto& [mk, landed] : back)
        if (state_keys::ReturnedGone(state_keys::CawRec(base, rarr, landed), PackageThere(title, landed))) plan[key].insert(mk);
  }
  std::lock_guard lock(g_back_mx);
  g_drops = std::move(plan);
}
// (S112 STATEKEYS3 review) The game has written the packed image to the save file (the hook of sub_82901428 in job 101 / 102; the save worker's thread):
// the planned attires leave their man's state file, with their package copies; from then on the slot is the truth, so a delete or an edit made after the
// return is final. Nothing is dropped from a file that cannot be read or written back (its marks stay: the next pack plans them again).
inline void ApplyDrops() {
  std::map<std::string, std::set<std::pair<int, uint32_t>>> plan;
  {
    std::lock_guard lock(g_back_mx);
    plan.swap(g_drops);
  }
  if (plan.empty() || g_root.empty()) return;
  std::lock_guard file_lock(g_file_mx);
  for (const auto& [key, marks] : plan) {
    const fs::path path = StatePath(g_root, key);
    State sf;
    std::string err;
    if (path.empty() || !ReadState(path, sf, err)) {
      REXLOG_WARN("[wwe2k14][handover] save written: the state file of {} could not be read ({}): his created attires that came back stay in it", key, err);
      continue;
    }
    std::vector<state_keys::CawMove> keep, drop;
    for (const state_keys::CawMove& m : sf.caws) (marks.count({int(m.slot), m.Stamp()}) ? drop : keep).push_back(m);
    if (!drop.empty()) {
      sf.caws = keep;
      if (!WriteState(path, sf, err)) {
        REXLOG_WARN("[wwe2k14][handover] save written: the state file of {} could not be written ({}): his created attires that came back stay in it", key, err);
        continue;
      }
      for (const state_keys::CawMove& m : drop) {  // its package copy, unless a move he keeps names the same copy
        const fs::path copy = PackageCopyPath(key, m);
        bool used = false;
        for (const state_keys::CawMove& k : keep) used = used || PackageCopyPath(key, k) == copy;
        std::error_code ec;
        if (!copy.empty() && !used) fs::remove(copy, ec);
      }
      REXLOG_INFO("[wwe2k14][handover] save written: {} created attire(s) of {} that came back leave his state file (their slot is the truth now)", drop.size(), key);
    }
    std::lock_guard lock(g_back_mx);
    const auto g = g_back.find(key);
    if (g == g_back.end()) continue;
    for (const auto& mk : marks) g->second.erase(mk);
    if (g->second.empty()) g_back.erase(g);
  }
}

inline void OnSaveWritten(uint8_t* base, uint32_t mgr) {
  PlanDrops(base);  // (S112 STATEKEYS3 review) first, at every pack: before g_mx (it takes only g_back_mx); applied only after the write (ApplyDrops)
  if (g_root.empty()) return;
  uint64_t stamp = 0;
  if (!ImageStampOf(base, mgr, stamp)) return;
  std::lock_guard lock(g_mx);
  const bool active = Active() && seats::Plausible(seats::U32(base, seats::kRosterPtr));
  const st::Roster& R = active ? seats::g_roster : g_off;
  std::optional<std::map<int, std::string>> owners;
  const Entry* prev = nullptr;
  std::optional<uint64_t> protect;
  bool rec_ok = true;
  if (g_sess.have) {
    owners = g_sess.next_owners;
    prev = g_sess.have_entry ? &g_sess.entry : nullptr;
    protect = g_sess.stamp;
    rec_ok = g_sess.rec_ok;
  } else {  // no load in this process (a new save): the seated men own the rows he writes
    std::string err;
    rec_ok = ReadRecord(RecordPath(g_root), g_rec, err);
    g_rec_known = rec_ok;
    owners = NextOwners(nullptr, R, MakePlan(nullptr, R), Outcome());
  }
  if (!rec_ok) return;  // (logged at the load; an unreadable record is never overwritten blindly)
  if (!owners) {
    REXLOG_INFO("[wwe2k14][handover] save written: image {}, no entry (imports off)", Hex16(stamp));
    return;
  }
  const std::vector<int> pend(g_pending.begin(), g_pending.end());
  for (const auto& kv : g_guest_owner) (*owners)[kv.first] = kv.second;  // S110 SEAT3: the guests seated now own their rows (a load left the old ones)
  Entry made = MakeEntry(stamp, FrameWord(R), *owners, pend, prev);
  made.held = universe_rebuild::HeldNow();  // S110 UNIAVAIL
  made.away = AwayNow();                    // S112 STATEKEYS2: the slots of the written records that wait for a man not seated
  for (const auto& kv : g_guest_owner) made.owner_words[kv.first] = "guest";
  const bool added = Prepend(g_rec, std::move(made), protect);
  std::string err;
  if (added && !WriteRecord(RecordPath(g_root), g_rec, &err)) {
    REXLOG_WARN("[wwe2k14][handover] save written: image {}, but the side record could not be written: {}", Hex16(stamp), err);
    return;
  }
  REXLOG_INFO("[wwe2k14][handover] save written: image {}, {}", Hex16(stamp), added ? "entry added" : "entry already there");
}

// ================================================================ the Universe answer
// Inside the roster-check scope only: a seat handed over since the Universe last checked answers "gone" (sub_82B62720(id, 1) = 0), so the game's own loop
// flags the seat's participant (+7) on the 10 matches of the current card and runs its own purge sub_82B72538 for the seat, exactly as for a removed
// Created Superstar. The game rebuilds the unplayed auto matches (builder mode 1); special (bit-3) matches are stripped by universe_strip.h (S110 UNISTRIP).
// The builder's jobs see the seat row-inactive for the rest of that Universe day (universe_rebuild.h, S110 UNIAVAIL): the new occupant is not booked anew.
// The answer is 0 to every ask inside one check. KeepHeldSeat answers first (a held
// seat is never pending: BeforeSeating drops such a seat from the list).
inline bool PendingGone(PPCContext& ctx) {
  if (seats::g_roster_check <= 0 || ctx.r4.u32 != 1) return false;
  const uint32_t id = ctx.r3.u32;
  std::lock_guard lock(g_mx);
  if (!g_pending.count(int(id))) return false;
  if (g_answered_logged.insert(int(id)).second) REXLOG_INFO("[wwe2k14][handover] universe: seat {} answered gone once (handed over)", id);
  g_answered_in_check.insert(int(id));
  ctx.r3.u64 = 0;
  return true;
}
// A seat leaves the pending list only when this check asked about it (the game's own purge then ran for it); one it never reached stays pending, in
// memory and in the next save write's entry (review of H-B: clearing the whole list lost a purge the game had not run).
inline void AfterUniverseCheck() {
  std::lock_guard lock(g_mx);
  g_pending = PendingAfterCheck(g_pending, g_answered_in_check);
  g_answered_in_check.clear();
}
// The seats the current check answered gone (a copy; read BEFORE AfterUniverseCheck clears it).
inline std::set<int> AnsweredGone() {
  std::lock_guard lock(g_mx);
  return g_answered_in_check;
}
// (S112 GUESTKEEP review) the seats whose deferred Universe purge is still to run (a copy), for the pager's keep test (src\seat_bind.h KeepGuests).
inline std::set<int> PendingSeats() {
  std::lock_guard lock(g_mx);
  return g_pending;
}
// (S112 GUESTKEEP) Inside the roster-check scope only: a seat the load restored whose guest the pager has not seated yet answers valid (RestoreWindow).
// PendingGone answers first: a restored seat the entry already had pending answers gone, as it would once he is seated.
inline bool RestoringValid(PPCContext& ctx) {
  const uint32_t id = ctx.r3.u32;
  std::lock_guard lock(g_mx);
  if (!g_restoring.AnswersValid(int(id), seats::g_roster_check, ctx.r4.u32)) return false;
  if (g_restoring.logged.insert(int(id)).second) REXLOG_INFO("[wwe2k14][handover] universe: seat {} answered valid once (the save's guest, restored, not seated yet)", id);
  ctx.r3.u64 = 1;
  return true;
}

inline void Install(const fs::path& user_data_root) {
  g_root = user_data_root;
  REXLOG_INFO("[wwe2k14][handover] side record: {}", sc::detail::U8(RecordPath(g_root)));
}

// ================================================================ the load scope
inline void EnterLoad(PPCContext& ctx, uint8_t* base) {
  LoadScope& ls = g_scope;
  if (ls.depth++ != 0) return;
  ls.mgr = ctx.r3.u32, ls.done = false;
  ls.stamped = ImageStampOf(base, ls.mgr, ls.stamp);  // BEFORE the original: sub_829166C0 writes payload bytes before its copy
  std::lock_guard lock(g_back_mx);  // (S112 STATEKEYS3) the memory the attires came back into is replaced: none of them counts as come back any more
  g_back.clear();
  g_drops.clear();  // (review) nor is a drop planned for an image that is not the one written
}
// `loaded` = the load really put the image in place (sub_8290CBC0 returned 0; sub_829166C0 always).
inline void LeaveLoad(bool loaded) {
  LoadScope& ls = g_scope;
  if (ls.depth <= 0) return;
  if (--ls.depth != 0) return;
  if (loaded && ls.stamped && !ls.done && !g_root.empty()) {  // the load ran no row pass (no DLC manager): nothing was handed over
    REXLOG_INFO("[wwe2k14][handover] load: image {} entry unseen (the load reached no row pass); 0 seat(s) change hands", Hex16(ls.stamp));
    std::lock_guard lock(g_mx);
    g_sess = Session();
    universe_rebuild::LoadHeld(false, {});  // S110 UNIAVAIL: no entry, no hold
  }
}

}  // namespace wwe2k14::slot_handover

// ---------------------------------------------------------------------------------------------------------------- the hooks
REX_HOOK_RAW(sub_8290CBC0) {
  wwe2k14::slot_handover::EnterLoad(ctx, base);
  __imp__sub_8290CBC0(ctx, base);
  wwe2k14::slot_handover::LeaveLoad(ctx.r3.u32 == 0);
}

REX_HOOK_RAW(sub_829166C0) {
  if (ctx.r4.u32 == 0) {
    __imp__sub_829166C0(ctx, base);
    return;
  }
  wwe2k14::slot_handover::EnterLoad(ctx, base);
  __imp__sub_829166C0(ctx, base);
  wwe2k14::slot_handover::LeaveLoad(true);
}

REX_HOOK_RAW(sub_8290C9E8) {
  const uint32_t mgr = ctx.r3.u32;
  __imp__sub_8290C9E8(ctx, base);
  wwe2k14::slot_handover::OnSaveWritten(base, mgr);
}

// (S112 STATEKEYS3 review) the save worker's file write (r3 = the worker [0x839294AC], [r3 + 72] = its job: the dispatcher sub_82903D38 switches on it,
// value = index + 100). Jobs 101 / 102 are the main save's write sub_82903030, which calls this at +E8 after assembling the packed payload; a return of 1
// = written (0 = a write error, [r3 + 80] = 6 / 7 / 8). Only then do the returned attires the pack planned leave the state files.
REX_HOOK_RAW(sub_82901428) {
  const uint32_t worker = ctx.r3.u32;
  __imp__sub_82901428(ctx, base);
  if (ctx.r3.u32 != 1 || !wwe2k14::seats::Readable(worker + 72, 4)) return;
  const uint32_t job = wwe2k14::seats::U32(base, worker + 72);
  if (job == 101 || job == 102) wwe2k14::slot_handover::ApplyDrops();
}

// D1 + SEAT2: the Universe roster check's scope (moved here from src\seats.h), and its validity answer
REX_HOOK_RAW(sub_82B75228) {
  const uint32_t umode = ctx.r3.u32;
  ++wwe2k14::seats::g_roster_check;
  __imp__sub_82B75228(ctx, base);
  if (--wwe2k14::seats::g_roster_check == 0) {
    const std::set<int> gone = wwe2k14::slot_handover::AnsweredGone();
    wwe2k14::universe_strip::StripSpecialBookings(ctx, base, umode, gone);  // S110 UNISTRIP: bit-3 matches
    wwe2k14::universe_rebuild::NoteCheck(base, gone);                      // S110 UNIAVAIL: the builder's jobs of today see them inactive
    wwe2k14::slot_handover::AfterUniverseCheck();
  }
}

// SKIP-ORIGINAL: inside the Universe roster check a held seat answers valid (KeepHeldSeat), a handed-over seat answers gone (PendingGone) and a restored seat whose guest is not seated yet answers valid (RestoringValid), each with the answer set here; every other ask runs the original
REX_HOOK_RAW(sub_82B62720) {
  if (wwe2k14::seats::KeepHeldSeat(ctx)) return;
  if (wwe2k14::slot_handover::PendingGone(ctx)) return;
  if (wwe2k14::slot_handover::RestoringValid(ctx)) return;
  __imp__sub_82B62720(ctx, base);
}
