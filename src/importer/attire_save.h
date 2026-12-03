// S112 ATTCORE review: his file keeps what his attire rows replaced, so his file is ALWAYS made from his source's model plus the card's CURRENT rows.
// Once a character is built his own file is his only source (library_file.h Publish: the sources\ copy goes), and a rebuild reads his model out of it
// (library_file.h ModelOf). Without this, a row written into his EMD stayed in his model for good: a row removed from the card kept its model, a separate
// entrance removed kept the last one, and the pac's own model under a row's name (its own entrance 000497 04, its own attire K) was gone.
//
//   directory ATSV (kind 1, 8-byte names "%08u" = the save's index; never registered to the game: seat_bind_core.h RetargetDirRows registers EMD, EVP and
//   the render directories only) holds one entry per EMD name the build's rows wrote:
//     bytes 0..7   the EMD name (8 bytes)
//     byte  8      'A' the name was added (not in his model): a restore removes it
//                  'R' the name replaced a real entry: bytes 13.. are its old bytes, bytes 9..12 (LE u32) their length
//                  'L' the name replaced an alias row: bytes 9..12 (LE u32) the EMD index it aliased
// RestoreSaved (called by ModelOf before it strips our directories) undoes them, so ModelOf of his file is his model again whatever rows the last build
// wrote. Pure std + pack_io.h; unit: tools\importer\attire_card_unit.cpp.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "pack_io.h"

namespace importer::attires {

constexpr const char* kSaveTag = "ATSV";

namespace detail_save {
inline void Le32(io::Bytes& b, uint32_t v) {
  for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
inline bool Saved(const io::Dir& save, const std::string& name) {
  for (const io::Entry& x : save.ents)
    if (x.blob.size() >= 8 && std::string(reinterpret_cast<const char*>(x.blob.data()), 8) == name) return true;
  return false;
}
inline void Add(io::Dir& save, const std::string& name, char op, uint32_t word, const io::Bytes* old) {
  io::Entry x;
  char nm[16];
  std::snprintf(nm, sizeof nm, "%08u", unsigned(save.ents.size()));
  x.name = nm;
  x.blob.assign(name.begin(), name.end());
  x.blob.resize(8, ' ');
  x.blob.push_back(uint8_t(op));
  Le32(x.blob, word);
  if (old) x.blob.insert(x.blob.end(), old->begin(), old->end());
  save.ents.push_back(std::move(x));
}
}  // namespace detail_save

// An empty save directory for MakeFile's rows (kind 1: 8-byte names).
inline io::Dir NewSave() {
  io::Dir d;
  d.tag = kSaveTag, d.kind = 1;
  return d;
}

// Puts `blob` under `name` (8 bytes) in his EMD directory and records in `save` what was there: a name his EMD holds is replaced in place (indices never
// move; alias rows of it now share the new bytes), else a new row is appended. The first write of a name in one build is the one recorded.
inline void PutEmd(io::Dir& emd, io::Dir& save, const std::string& name, const io::Bytes& blob) {
  for (size_t i = 0; i < emd.ents.size(); ++i) {
    io::Entry& e = emd.ents[i];
    if (e.name != name) continue;
    if (!detail_save::Saved(save, name)) {
      if (e.alias >= 0) detail_save::Add(save, name, 'L', uint32_t(e.alias), nullptr);
      else detail_save::Add(save, name, 'R', uint32_t(e.blob.size()), &e.blob);
    }
    e.blob = blob, e.alias = -1;
    return;
  }
  io::Entry e;
  e.name = name, e.blob = blob;
  emd.ents.push_back(std::move(e));
  if (!detail_save::Saved(save, name)) detail_save::Add(save, name, 'A', 0, nullptr);
}

// Undoes the rows the save directory records (his file -> his model) and removes the directory. true when there is none; false + why when it does not fit
// his EMD (a name it records is not there, a record is cut short, an alias would point at a removed row).
inline bool RestoreSaved(io::Pac& p, std::string& why) {
  auto sv = std::find_if(p.dirs.begin(), p.dirs.end(), [](const io::Dir& d) { return d.tag == kSaveTag; });
  if (sv == p.dirs.end()) return true;
  const io::Dir save = *sv;
  p.dirs.erase(sv);
  io::Dir* emd = p.FindDir("EMD ");
  if (!emd) return why = "his file has saved attire rows but no EMD directory", false;
  std::set<size_t> drop;
  for (const io::Entry& x : save.ents) {
    if (x.blob.size() < 13) return why = "a saved attire row is cut short", false;
    const std::string name(reinterpret_cast<const char*>(x.blob.data()), 8);
    const char op = char(x.blob[8]);
    const uint32_t word = io::L32(&x.blob[9]);
    size_t i = 0;
    while (i < emd->ents.size() && emd->ents[i].name != name) ++i;
    if (i == emd->ents.size()) return why = "the saved attire row " + name + " is not in his EMD", false;
    io::Entry& e = emd->ents[i];
    if (op == 'A') {
      drop.insert(i);
    } else if (op == 'R') {
      if (x.blob.size() < 13 + size_t(word)) return why = "the saved bytes of " + name + " are cut short", false;
      e.blob.assign(x.blob.begin() + 13, x.blob.begin() + 13 + ptrdiff_t(word)), e.alias = -1;
    } else if (op == 'L') {
      if (word >= emd->ents.size()) return why = "the saved alias of " + name + " points past his EMD", false;
      e.blob.clear(), e.alias = int(word);
    } else {
      return why = "a saved attire row of an unknown kind", false;
    }
  }
  if (drop.empty()) return true;
  std::vector<int> to(emd->ents.size(), -1);
  std::vector<io::Entry> kept;
  for (size_t i = 0; i < emd->ents.size(); ++i)
    if (!drop.count(i)) to[i] = int(kept.size()), kept.push_back(std::move(emd->ents[i]));
  for (io::Entry& e : kept)
    if (e.alias >= 0) {
      if (size_t(e.alias) >= to.size() || to[size_t(e.alias)] < 0) return why = "an EMD alias row of his points at a removed attire row", false;
      e.alias = to[size_t(e.alias)];
    }
  emd->ents = std::move(kept);
  return true;
}

}  // namespace importer::attires
