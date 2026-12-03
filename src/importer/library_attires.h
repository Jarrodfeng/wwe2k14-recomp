// S112 ATTCORE (docs\research\s112\ATTCORE.md): an imported superstar's attires in his library card and his ONE file (library_file.h). The card lines and
// the game's rules are attire_card.h (pure, unit-tested); what his file keeps of what the rows replaced is attire_save.h; this is the file half.
//
//   card.txt                 `attire_ring K E PATH` (rows 1..9) and `attire_entrance K PATH` (rows 0..9), paths as `source` is kept (under the superstars
//                            folder: relative). An older reader keeps the lines and reads the card as his one attire (`source`). `attire_stat` = what
//                            the rows' pacs were (size, time) when his file was made: a pac replaced under the same name makes him again.
//   pac\ch\ch497.pac  EMD    row K (1..9): every kind of the ring pac's first attire with an in-ring model, named 000497K<kind>; row K's entrance pac (rows
//                            0..9): its entrance model (kind 4 of its first attire that has one, else its in-ring model) named 000497K4. A name the file
//                            already holds (the main pac's own attire K, an alias row of a base attire) is REPLACED in place, so the directory's indices
//                            (the alias rows) never move; what it held is kept in the ATSV directory (attire_save.h), so a rebuild starts from his own
//                            model again (ModelOf) and writes exactly the card's current rows.
//
// UNITY INCLUDE: library.h includes this file inside `namespace lib`, after SourceRel / SourceAbs (it uses them, OneLine, ReadAll, ParseModPac, ModPac,
// Builder, io::...). Not a stand-alone header. attire_card.h and attire_save.h are NOT included here (they open their own namespace): importer_core.h /
// importer_core.cpp include them at file scope.
#pragma once

namespace attc = importer::attires;

// ---------------------------------------------------------------- card <-> Superstar
// The UI's list into the card (rows' paths kept as `source` is: under the superstars folder relative). Row 0's ring is the card's `source` (not written).
inline void PutAttireLines(sc::Card& c, const Superstar& s, const fs::path& root) {
  AttireList l = s.attires;
  for (AttireSource& r : l) r.ring = OneLine(SourceRel(root, r.ring)), r.entrance = OneLine(SourceRel(root, r.entrance));
  attc::PutLines(c.extra, l);
}
// The card's rows into the Superstar: empty when the card names none (his one attire, `source`); else row 0 = `source` (already resolved in s).
inline void GetAttireLines(const fs::path& root, const sc::Card& c, Superstar& s) {
  s.attires.clear();
  if (attc::AttireLinesOf(c.extra).empty()) return;
  s.attires = attc::GetLines(c.extra, s.source_pac);
  for (size_t k = 0; k < s.attires.size(); ++k) {
    AttireSource& r = s.attires[k];
    if (k > 0) r.ring = ResolveSource(root, SourceAbs(root, r.ring));
    if (!r.entrance.empty()) r.entrance = ResolveSource(root, SourceAbs(root, r.entrance));
  }
}
inline bool SameAttireLines(const sc::Card& a, const sc::Card& b) { return attc::AttireLinesOf(a.extra) == attc::AttireLinesOf(b.extra); }

// The rows the build makes (the UI's list, row 0's ring = his source; at most kMaxAttires), or an empty list for today's one attire.
inline AttireList RowsOf(const Superstar& s) {
  if (!attc::AnyRows(s.attires)) return {};
  AttireList l = s.attires;
  if (l.size() > size_t(kMaxAttires)) l.resize(size_t(kMaxAttires));
  l[0].ring = s.source_pac;
  return l;
}
// The pacs his rows are made from (rows 1.. ring, every row's entrance pac), resolved: the build reads them, the sources\ clean-up keeps them.
inline std::vector<std::string> RowFiles(const Superstar& s) {
  std::vector<std::string> v;
  const AttireList l = RowsOf(s);
  for (size_t k = 0; k < l.size(); ++k) {
    if (k > 0 && !l[k].ring.empty()) v.push_back(l[k].ring);
    if (!l[k].entrance.empty()) v.push_back(l[k].entrance);
  }
  return v;
}
inline std::vector<std::string> RowFilesOfCard(const fs::path& root, const sc::Card& c) {
  Superstar s;
  s.source_pac = "-";
  GetAttireLines(root, c, s);
  return RowFiles(s);
}

// What his file is made from, his rows included: `base` (FileSigOf) unchanged for a card of one attire, so no card made before this lane is made again.
inline uint32_t AttireSig(uint32_t base, const Superstar& s) {
  const AttireList l = RowsOf(s);
  if (l.empty()) return base;
  auto sig = [](const std::string& p) -> uint32_t {
    if (p.empty()) return 0;
    Bytes d;
    if (!ReadAll(U8Path(p), d, assets::char_mods::kMaxPac)) return 0;
    const uint32_t v = wwe2k14::dlc::Fnv32(d.data(), d.size());
    return v ? v : 1;
  };
  char h[16];
  std::snprintf(h, sizeof h, "%08X", base);
  std::string t = std::string("attires ") + h;
  for (size_t k = 0; k < l.size(); ++k) {
    std::snprintf(h, sizeof h, "%08X", k ? sig(l[k].ring) : 0u);
    t += " " + std::to_string(k) + " " + h;
    std::snprintf(h, sizeof h, "%08X", sig(l[k].entrance));
    t += " " + std::string(h);
  }
  const uint32_t v = wwe2k14::dlc::Fnv32(reinterpret_cast<const uint8_t*>(t.data()), t.size());
  return v ? v : 1;
}

// ---------------------------------------------------------------- his file's rows
// The model of one attire of a pac: kind -> bytes of its first attire that has an in-ring model (kind 2); "" + why when the pac is not usable.
inline std::string AttireModels(const std::string& path, std::map<int, Bytes>& out) {
  out.clear();
  Bytes d;
  if (!ReadAll(U8Path(path), d, assets::char_mods::kMaxPac)) return "cannot read " + path;
  ModPac m;
  if (const std::string why = ParseModPac(std::move(d), m, nullptr); !why.empty()) return path + ": " + why;
  const io::Dir* emd = m.pac.FindDir("EMD ");
  for (const auto& [a, kinds] : m.att) {
    if (!kinds.count(2)) continue;
    for (const auto& [kind, idx] : kinds) out[kind] = io::Blob(*emd, emd->ents[size_t(idx)]);
    return {};
  }
  return path + ": no attire with an in-ring model (000NNNx2)";
}
// His rows into his file's EMD directory (MakeFile, after his main model is renamed to `to` = "000497" and before the base's attires are aliased); what
// each name replaced goes into a new ATSV directory (attire_save.h). `digits` = the attire digits 1.. the rows filled (the alias step leaves them alone).
// false + err when a row's pac cannot be used or the file would pass the size a character file may have.
inline bool AddAttireRows(Builder& b, const Superstar& s, io::Pac& pac, io::Dir& emd, const char* to, std::set<int>& digits, std::string& err) {
  digits.clear();
  const AttireList l = RowsOf(s);
  if (l.empty()) return true;
  io::Dir save = attc::NewSave();
  std::string said;
  for (size_t k = 0; k < l.size(); ++k) {
    const AttireSource& r = l[k];
    const char digit = char('0' + k);
    if (k > 0) {
      std::map<int, Bytes> ring;
      if (const std::string why = AttireModels(r.ring, ring); !why.empty()) return err = s.name + ": attire " + std::to_string(k + 1) + ": " + why, false;
      for (const auto& [kind, blob] : ring)
        if (!(kind == 4 && !r.entrance.empty())) attc::PutEmd(emd, save, std::string(to) + digit + char('0' + kind), blob);
      digits.insert(int(k));
      said += " " + std::to_string(k + 1) + (ring.count(4) && r.entrance.empty() ? " (ring + its own entrance)" : "");
    }
    if (!r.entrance.empty()) {
      std::map<int, Bytes> e;
      if (const std::string why = AttireModels(r.entrance, e); !why.empty())
        return err = s.name + ": the entrance attire of attire " + std::to_string(k + 1) + ": " + why, false;
      attc::PutEmd(emd, save, std::string(to) + digit + '4', e.count(4) ? e[4] : e[2]);
      said += " " + std::to_string(k + 1) + " entrance (" + (e.count(4) ? "its entrance model" : "its ring model") + ")";
    }
  }
  if (!save.ents.empty()) pac.dirs.push_back(std::move(save));  // (MakeFile reserved room: `emd` stays valid)
  uint64_t total = 0;
  for (const io::Dir& d : pac.dirs)
    for (const io::Entry& x : d.ents)
      if (x.alias < 0) total += x.blob.size();
  if (total > assets::char_mods::kMaxPac)
    return err = s.name + ": his file would be " + std::to_string(total >> 20) + " MB with his attires, more than the " + std::to_string(assets::char_mods::kMaxPac >> 20) +
                 " MB a character file may be: remove an attire", false;
  b.Log("ch" + std::to_string(sc::kRefSeat) + ": attires" + said + " (" + std::to_string(l.size()) + " attire(s) offered by the game)");
  return true;
}
