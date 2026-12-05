// S112 SEATSTAMP (docs\research\s112\SEATSTAMP.md): a resident's EV file without reading his pac when nothing it is made from changed.
//
// What the EV file is made from (seats_core.h SeatEvFile, seat_alias_plan.h WriteEvIfChanged): the character's pac <library>\<KEY>\pac\ch\ch497.pac (its
// head and its EVP blob bytes), the seat, the bank, the reference identity (seat_card.h kRefSeat / kRefBank) and the code that re-targets and lays out
// the blobs. The INPUT STAMP (InputStamp) is a FNV-1a 64 hash over exactly those: the pac's path, size and last-write time, the key, the seat, the bank,
// the reference identity and the build's code id (the caller passes the clean git hash of the build; "" = the code is not known = never skip).
// It is kept beside the EV file in S<seat>.ev.in (SideBytes) with the EV file's own content stamp (its first 16 bytes), its size and its node rows. A
// later call whose input stamp, EV file size and content stamp all agree takes the node rows from it and reads nothing else (ReadKept); every other
// answer builds the file as before (the caller's `build`, then WriteEvIfChanged) and writes a new S<seat>.ev.in.
// The pac is stat'ed BEFORE the build reads it: a pac rewritten between the two leaves a stamp of the old time, so the next call builds again.
// The one input the stamp holds by proxy: the pac's bytes, by its size and last-write time (a rewrite that keeps both is not seen).
// std only (+ the seats cores). Unit: tools\seats\ev_prep_unit.cpp, with planted twins (tools\seats\seats_selftest.py).
#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "seat_alias_plan.h"
#include "seat_bind_core.h"
#include "seat_card.h"

namespace wwe2k14::seat_ev_prep {

namespace sb = wwe2k14::seat_bind;
namespace sc = wwe2k14::seat_card;

constexpr uint32_t kSideMagic = 0x53455649u;  // "SEVI"
constexpr uint32_t kSideVersion = 1;
constexpr size_t kSideHead = 44;              // magic, version, input stamp (8), the EV file's first 16 bytes, its size (8), the row count
constexpr size_t kMaxRows = 1000;             // BuildEvFile's own limit

struct Prep {
  bool ok = false;
  bool kept_by_input = false;  // the input stamp answered: the pac was not read
  bool wrote = false;          // the EV file was (re)written
  std::string err;
  std::vector<sb::EvRow> rows;  // the node rows' content (sb::EvNodeRows reads only these)
  uint64_t bytes = 0;           // the EV file's size
};

// false = no stamp can be made (no code id, or the pac cannot be stat'ed): the caller builds.
inline bool InputStamp(const std::filesystem::path& pac, const std::string& key, int seat, int bank, const std::string& code_id, uint64_t& out) {
  if (code_id.empty()) return false;
  std::error_code ec;
  const uint64_t size = std::filesystem::file_size(pac, ec);
  if (ec) return false;
  const auto when = std::filesystem::last_write_time(pac, ec);
  if (ec) return false;
  const auto ticks = when.time_since_epoch().count();  // (the clock's own representation, hashed as its bytes: no conversion that could overflow)
  const std::string path = sc::detail::U8(pac);
  uint64_t h = seat_alias::Fnv1a(reinterpret_cast<const uint8_t*>(&kSideVersion), sizeof kSideVersion);
  h = seat_alias::Fnv1a(reinterpret_cast<const uint8_t*>(code_id.data()), code_id.size(), h);
  h = seat_alias::Fnv1a(reinterpret_cast<const uint8_t*>(path.data()), path.size(), h);
  h = seat_alias::Fnv1a(reinterpret_cast<const uint8_t*>(&size), sizeof size, h);
  h = seat_alias::Fnv1a(reinterpret_cast<const uint8_t*>(&ticks), sizeof ticks, h);
  h = seat_alias::Fnv1a(reinterpret_cast<const uint8_t*>(key.data()), key.size(), h);
  const int32_t words[4] = {seat, bank, sc::kRefSeat, sc::kRefBank};
  h = seat_alias::Fnv1a(reinterpret_cast<const uint8_t*>(words), sizeof words, h);
  out = h;
  return true;
}

// S<seat>.ev.in for a stamped EV file `f` (f.bytes holds the content stamp: WriteEvIfChanged stamped it).
inline std::vector<uint8_t> SideBytes(uint64_t input, const sb::EvFile& f) {
  std::vector<uint8_t> v(kSideHead + 16 * f.rows.size(), 0);
  sb::PutBe32(&v[0], kSideMagic);
  sb::PutBe32(&v[4], kSideVersion);
  sb::PutBe32(&v[8], uint32_t(input >> 32));
  sb::PutBe32(&v[12], uint32_t(input));
  std::memcpy(&v[16], f.bytes.data(), seat_alias::kStampBytes);
  const uint64_t n = f.bytes.size();
  sb::PutBe32(&v[32], uint32_t(n >> 32));
  sb::PutBe32(&v[36], uint32_t(n));
  sb::PutBe32(&v[40], uint32_t(f.rows.size()));
  for (size_t i = 0; i < f.rows.size(); ++i) {
    uint8_t* r = &v[kSideHead + 16 * i];
    std::string name = f.rows[i].name;
    name.resize(8, ' ');
    std::memcpy(r, name.data(), 8);
    sb::PutBe32(r + 8, f.rows[i].sector);
    sb::PutBe32(r + 12, f.rows[i].size);
  }
  return v;
}

// true = S<seat>.ev.in carries `input`, and the EV file on disk has the size and the content stamp it names: `out` = its rows, nothing else was read.
inline bool ReadKept(const std::filesystem::path& ev, const std::filesystem::path& side, uint64_t input, Prep& out) {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (!fs::is_regular_file(side, ec) || !fs::is_regular_file(ev, ec)) return false;
  const uint64_t side_size = fs::file_size(side, ec);
  if (ec || side_size < kSideHead || side_size > kSideHead + 16 * kMaxRows) return false;
  std::vector<uint8_t> s(size_t(side_size), 0);
  {
    std::ifstream f(side, std::ios::binary);
    if (!f) return false;
    f.read(reinterpret_cast<char*>(s.data()), std::streamsize(s.size()));
    if (size_t(f.gcount()) != s.size()) return false;
  }
  if (sb::Be32(&s[0]) != kSideMagic || sb::Be32(&s[4]) != kSideVersion) return false;
  if ((uint64_t(sb::Be32(&s[8])) << 32 | sb::Be32(&s[12])) != input) return false;
  const uint64_t n = uint64_t(sb::Be32(&s[32])) << 32 | sb::Be32(&s[36]);
  const uint32_t count = sb::Be32(&s[40]);
  if (count > kMaxRows || side_size != kSideHead + 16ull * count) return false;
  const uint64_t ev_size = fs::file_size(ev, ec);
  if (ec || ev_size != n || n < sb::kEvHeader) return false;
  uint8_t head[seat_alias::kStampBytes] = {};
  {
    std::ifstream f(ev, std::ios::binary);
    if (!f) return false;
    f.read(reinterpret_cast<char*>(head), std::streamsize(sizeof head));
    if (size_t(f.gcount()) != sizeof head) return false;
  }
  if (std::memcmp(head, &s[16], sizeof head) != 0) return false;
  std::vector<sb::EvRow> rows(count);
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* r = &s[kSideHead + 16 * size_t(i)];
    rows[i].name.assign(reinterpret_cast<const char*>(r), 8);
    rows[i].sector = sb::Be32(r + 8);
    rows[i].size = sb::Be32(r + 12);
    if (uint64_t(sb::kEvHeader) + uint64_t(rows[i].sector) * sb::kEvSector + uint64_t(rows[i].size) * sb::kEvUnit > n) return false;
  }
  out = Prep{};
  out.ok = true, out.kept_by_input = true, out.rows = std::move(rows), out.bytes = n;
  return true;
}

// One seat's EV file at `ev_path` from the pac at `pac`: kept by the input stamp when it answers, else `build` + WriteEvIfChanged + a new S<seat>.ev.in.
using Build = std::function<bool(sb::EvFile&, std::string&)>;
inline Prep PrepEv(const std::filesystem::path& pac, const std::filesystem::path& ev_path, const std::string& key, int seat, int bank, const std::string& code_id,
                   const Build& build) {
  Prep p;
  std::filesystem::path side = ev_path;
  side += ".in";
  uint64_t input = 0;
  const bool stamped = InputStamp(pac, key, seat, bank, code_id, input);
  if (stamped && ReadKept(ev_path, side, input, p)) return p;
  sb::EvFile ev;
  if (!build(ev, p.err)) return p;
  if (!seat_alias::WriteEvIfChanged(ev_path, ev, key, seat, bank, p.wrote, p.err)) return p;
  p.ok = true, p.rows = ev.rows, p.bytes = ev.bytes.size();
  if (stamped) {  // (a failed write costs the next call a build, nothing else)
    const std::vector<uint8_t> b = SideBytes(input, ev);
    std::string werr;
    sc::detail::WriteAtomic(side, std::string(b.begin(), b.end()), &werr);
  }
  return p;
}

}  // namespace wwe2k14::seat_ev_prep
