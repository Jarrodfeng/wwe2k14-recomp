// S112 SIGNKEYS (docs\research\s112\SIGNKEYS.md): the PURE half of "an imported superstar's crowd-sign pictures belong to HIM (his key), not to the seat".
// std only (no rex / Windows / game headers). The game side is src\sign_store.h (the hook of the sign-picture task sub_83413BF8); the unit is
// tools\seats\sign_store_unit.cpp (planted twins: tools\seats\sign_store_selftest.py).
//
// The game keeps a character's four crowd-sign pictures (64 x 64 DXT1 DDS files of 2176 bytes) ONLY in the save file's uncompressed prefix, at the
// block of his SEAT (sub_8290BF80 / sub_8290BF18), and reads each one from the file when it needs it. A seat's block therefore holds whoever wrote it
// last, and every gap seat shares one block (src\seat_gaps.h). This store keeps an imported character's pictures under his KEY instead:
//   <user data root>\superstars\signs\<KEY>.bin   "SIGNST02" (8 bytes), have[4] (1 byte each: 1 = that slot is his, 0 = nothing of his yet), then the
//                                                  four pictures, 2176 bytes each, exactly as the game held them in memory (a slot never his is zero).
//   <user data root>\superstars\signs\written.txt  "signs 1", then "written <S> <S> ...": every seat 100..499 whose save block a write of the task has
//                                                  changed since this store exists (the block no longer holds what the save held before it).
// What one finished read lays over the buffer, for a seat with one of our occupants (Decide):
//   * his slot n is stored                       -> his stored picture, byte for byte;
//   * else the seat's save block is HIS HISTORY  -> the block as the game read it, adopted into his slot n once (from then on the store rules);
//   * else                                       -> 2176 zero bytes: the block of a character who never made a picture (what a fresh save holds; the
//                                                   game's own state 24 then treats it exactly as it treats a never-authored block).
// His history = the loaded save's owner record names HIM the man whose rows the image holds at this seat (src\slot_handover.h, the side record), the
// seat is not a gap seat (block 335 is shared by every gap seat), and no write of the task has changed the block since this store exists (written.txt).
//
// The task's words (its object, read by the game side before and after one call of sub_83413BF8):
//   +20 state, +32..+44 the four picture buffers, +48 the character id, +56 the picture number (4 = "all four", a write), +64 write (1) / read (0),
//   +68 copy one id's blocks to another (the CAW copy), +80 the four-block read (sub_834131F8) is under way.
//   * read: state 21 issues the read of picture +56 into its buffer (+748); state 22 waits for the device (vcall slot 2) and then moves on to 17 (the
//     next picture of a four-block read), 23 or 28: the buffer is filled. Lay = the moment the state leaves 22.
//   * write: state 17 with +64 != 0 and +56 == 4 copies the four buffers into the save manager's buffer at sub_8290BF18 (+5D8 / +5F4) and goes to 18
//     in the same call (no wait). Store = that call, with the same four buffers. Every write of state 17 (four, one block, the copy) marks its id's block.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <set>
#include <sstream>
#include <string>
#include <system_error>

#include "seat_card.h"

namespace wwe2k14::sign_store {

constexpr size_t kPictures = 4;
constexpr size_t kPictureBytes = 2176;  // 'DDS ' header 128 + 64 x 64 DXT1 2048 (sub_8290BF80's stride)
constexpr char kMagic[9] = "SIGNST02";
constexpr size_t kFileBytes = 8 + kPictures + kPictures * kPictureBytes;
constexpr int kFirstSeat = 100, kLastSeat = 499;  // the roster seats an occupant of ours can hold (seats_core.h kFirstId / kLastId)

using Picture = std::array<uint8_t, kPictureBytes>;
struct Pictures {
  std::array<Picture, kPictures> pic{};
  std::array<bool, kPictures> have{};  // slot k is his (written by a Threads write or adopted); false: nothing of his, pic[k] is zero
};

// "" = a key that is not 8 upper-case hex digits: no path.
inline std::filesystem::path SignPath(const std::filesystem::path& user_data_root, const std::string& key) {
  if (user_data_root.empty() || !seat_card::ValidKey(key)) return {};
  return user_data_root / "superstars" / "signs" / (key + ".bin");
}
inline std::filesystem::path WrittenPath(const std::filesystem::path& user_data_root) {
  if (user_data_root.empty()) return {};
  return user_data_root / "superstars" / "signs" / "written.txt";
}

inline bool Parse(const std::string& bytes, Pictures& out) {
  if (bytes.size() != kFileBytes || std::memcmp(bytes.data(), kMagic, 8) != 0) return false;
  Pictures p;
  for (size_t k = 0; k < kPictures; ++k) {
    const uint8_t h = uint8_t(bytes[8 + k]);
    if (h > 1) return false;
    p.have[k] = h == 1;
    std::memcpy(p.pic[k].data(), bytes.data() + 8 + kPictures + k * kPictureBytes, kPictureBytes);
  }
  out = p;
  return true;
}
inline std::string Serialise(const Pictures& p) {
  std::string s(kMagic, 8);
  s.reserve(kFileBytes);
  for (bool h : p.have) s.push_back(h ? '\x01' : '\x00');
  for (const Picture& x : p.pic) s.append(reinterpret_cast<const char*>(x.data()), x.size());
  return s;
}

// The four buffers the game wrote (nullptr = the game copied nothing for that picture: +5E8 skips a null buffer): that slot keeps what was stored.
using Wrote = std::array<const uint8_t*, kPictures>;
inline Pictures Merge(const Pictures& old, const Wrote& wrote) {
  Pictures out = old;
  for (size_t k = 0; k < kPictures; ++k)
    if (wrote[k]) std::memcpy(out.pic[k].data(), wrote[k], kPictureBytes), out.have[k] = true;
  return out;
}

inline bool Load(const std::filesystem::path& path, Pictures& out) {
  std::string bytes;
  return !path.empty() && seat_card::detail::ReadAll(path, bytes) && Parse(bytes, out);
}
inline bool Save(const std::filesystem::path& path, const Pictures& p, std::string& why) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::string err;
  if (!seat_card::detail::WriteAtomic(path, Serialise(p), &err)) return why = err, false;
  return true;
}

// Store what the game wrote for `key`. false + why when it could not (nothing is changed then).
inline bool Store(const std::filesystem::path& user_data_root, const std::string& key, const Wrote& wrote, std::string& why) {
  const std::filesystem::path path = SignPath(user_data_root, key);
  if (path.empty()) return why = "no store for key '" + key + "'", false;
  Pictures old;
  if (!Load(path, old)) old = Pictures{};  // first use (or an unreadable file): only what was written now
  return Save(path, Merge(old, wrote), why);
}

// Picture n of `key` into out (kPictureBytes) when that slot is his; false = nothing of his for it.
inline bool Stored(const std::filesystem::path& user_data_root, const std::string& key, uint32_t n, uint8_t* out) {
  if (n >= kPictures || !out) return false;
  Pictures p;
  if (!Load(SignPath(user_data_root, key), p) || !p.have[n]) return false;
  std::memcpy(out, p.pic[n].data(), kPictureBytes);
  return true;
}

// Adopts `pic` (the seat's save block, as the game read it) as slot n of `key`, once: a slot that is already his is never replaced (false, no write).
inline bool Adopt(const std::filesystem::path& user_data_root, const std::string& key, uint32_t n, const uint8_t* pic, std::string& why) {
  const std::filesystem::path path = SignPath(user_data_root, key);
  if (path.empty() || n >= kPictures || !pic) return why = "no store for key '" + key + "'", false;
  Pictures p;
  if (!Load(path, p)) p = Pictures{};
  if (p.have[n]) return why = "slot already his", false;
  std::memcpy(p.pic[n].data(), pic, kPictureBytes);
  p.have[n] = true;
  return Save(path, p, why);
}

// ---- written.txt: the seats whose save block a write has changed since this store exists ----
// false = the file is there and cannot be read or is damaged: the caller treats EVERY seat as written (no adoption: a blank is safe, a leak is not).
inline bool ReadWritten(const std::filesystem::path& path, std::set<int>& out) {
  out.clear();
  std::error_code ec;
  if (path.empty()) return false;
  if (!std::filesystem::exists(path, ec)) return !ec;
  std::string text;
  if (!seat_card::detail::ReadAll(path, text)) return false;
  std::istringstream in(text);
  std::string line;
  bool have_version = false;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    const auto w = seat_card::detail::Words(line);
    if (!have_version) {
      if (w.size() != 2 || w[0] != "signs" || w[1] != "1") return false;
      have_version = true;
      continue;
    }
    if (w.empty() || w[0] != "written") return false;
    for (size_t i = 1; i < w.size(); ++i) {
      long v = 0;
      if (!seat_card::detail::Int(w[i], kFirstSeat, kLastSeat, v)) return false;
      out.insert(int(v));
    }
  }
  return have_version || text.find_first_not_of(" \r\n") == std::string::npos;
}
inline std::string WrittenText(const std::set<int>& seats) {
  std::string t = "signs 1\nwritten";
  for (int s : seats) t += " " + std::to_string(s);
  return t + "\n";
}
// Adds `seat` (100..499; anything else is not a seat of ours and is not recorded). A damaged file is not overwritten (false).
inline bool MarkWritten(const std::filesystem::path& path, int seat, std::string& why) {
  if (seat < kFirstSeat || seat > kLastSeat) return true;
  std::set<int> s;
  if (!ReadWritten(path, s)) return why = "written.txt is not readable (left as it is)", false;
  if (!s.insert(seat).second) return true;
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::string err;
  if (!seat_card::detail::WriteAtomic(path, WrittenText(s), &err)) return why = err, false;
  return true;
}

// ---- what a finished read lays (the rule at the top) ----
struct History {
  bool owner_is_him = false;   // the loaded save's owner record names his key at this seat (slot_handover g_sess.entry)
  bool gap_seat = false;       // the seat is a gap seat (its block is the shared block 335)
  bool block_written = false;  // a write has changed the seat's block since this store exists (or written.txt is unreadable)
};
enum class Source { Stored, Adopt, Blank };
inline Source Decide(bool stored, const History& h) {
  if (stored) return Source::Stored;
  if (h.owner_is_him && !h.gap_seat && !h.block_written) return Source::Adopt;
  return Source::Blank;
}

// ---- what one call of the task does to the pictures, from its words before the call (the game side reads them; pure here) ----
constexpr uint32_t kOffState = 20, kOffBufs = 32, kOffId = 48, kOffN = 56, kOffWrite = 64, kOffCopy = 68, kOffFour = 80;
constexpr uint32_t kTaskBytes = 84;  // the words read: +0 .. +83
constexpr uint32_t kStateNext = 17, kStateWritten = 18, kStateReadWait = 22, kStateReadEnd = 23, kStateReadEndSingle = 28;
constexpr uint32_t kAllFour = 4;

struct Words {
  uint32_t state = 0, write = 0, copy = 0, four = 0, n = 0, id = 0;
  std::array<uint32_t, kPictures> bufs{};
};
// Lay: a read's picture; Store: the four-block write (stored under his key, and the block marked); Mark: any other write of state 17 (one block, the
// id-to-id copy into +48): only the block is marked.
enum class Act { None, Lay, Store, Mark };
struct Plan {
  Act act = Act::None;
  uint32_t id = 0, n = 0, buf = 0;  // Lay: picture n of id into buf
  std::array<uint32_t, kPictures> bufs{};  // Store: the four buffers
};

inline Plan Before(const Words& w) {
  Plan p;
  p.id = w.id;
  if (w.state == kStateReadWait && w.write == 0) {
    // the read of state 21 (+748): r5 = [+32 + 4 n] for the four-block read, else [+32]
    const uint32_t buf = w.four ? (w.n < kPictures ? w.bufs[w.n] : 0u) : w.bufs[0];
    if (buf) p.act = Act::Lay, p.n = w.n, p.buf = buf;
  } else if (w.state == kStateNext && w.write != 0) {
    if (w.n == kAllFour) p.act = Act::Store, p.bufs = w.bufs;  // the game tests +56 == 4 (+5C0) before it looks at +68 (+634)
    else p.act = Act::Mark;  // +620 / +640 (the copy) or +678 (one block): the id's block changes all the same
  }
  return p;
}
// Did the call do it? (a read waits in state 22 until the device answers; every write of state 17 moves to 18 in its call)
inline bool Done(const Plan& p, uint32_t state_after) {
  if (p.act == Act::Lay) return state_after == kStateNext || state_after == kStateReadEnd || state_after == kStateReadEndSingle;
  if (p.act == Act::Store || p.act == Act::Mark) return state_after == kStateWritten;
  return false;
}

}  // namespace wwe2k14::sign_store
