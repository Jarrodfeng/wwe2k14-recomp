// S115 SLOTCORE: the unit for src\launcher\save_slots_core.h (the save slots both launchers share). 0 game runs; never Jarrod's save.
//   save_slots_test WORKDIR [FROZEN_MIRROR]
// WORKDIR is emptied and used for everything (synthetic saves made here); FROZEN_MIRROR (out\bench\userdata_frozen) is only READ: it is
// copied into WORKDIR first. Planted twins (saveslots::detail::g_plant) show each byte check failing before it is trusted.
// Built and run by tools\tests\save_slots_test.ps1. Prints PASS / FAIL lines; exit code 0 = all passed.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "launcher/save_slots_core.h"
#include "importer/deflate.h"
#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/locking.h>
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;
namespace ss = saveslots;
namespace L = saveslots::save_layout;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}

static void Put(const fs::path& f, const std::string& data) {
  fs::create_directories(f.parent_path());
  std::ofstream(f, std::ios::binary | std::ios::trunc) << data;
}
static void PutBytes(const fs::path& f, const std::vector<uint8_t>& d) {
  fs::create_directories(f.parent_path());
  std::ofstream(f, std::ios::binary | std::ios::trunc).write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
}
static std::string Get(const fs::path& f) {
  std::ifstream in(f, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
static std::string U8(const fs::path& p) {
  const std::u8string s = p.generic_u8string();
  return std::string(s.begin(), s.end());
}
// Every file under dir whose top-level name passes `take`: rel -> bytes.
template <class Take>
static std::map<std::string, std::string> Snap(const fs::path& dir, Take take) {
  std::map<std::string, std::string> m;
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) return m;
  for (auto it = fs::recursive_directory_iterator(dir); it != fs::recursive_directory_iterator(); ++it) {
    if (!it->is_regular_file()) continue;
    const std::string rel = U8(it->path().lexically_relative(dir));
    if (take(rel.substr(0, rel.find('/')))) m[rel] = Get(it->path());
  }
  return m;
}
static std::map<std::string, std::string> SaveSnap(const fs::path& dir) { return Snap(dir, [](const std::string& t) { return ss::IsSaveItem(t); }); }
static std::map<std::string, std::string> AllSnap(const fs::path& dir) { return Snap(dir, [](const std::string&) { return true; }); }

static void Be16(std::vector<uint8_t>& p, size_t o, uint32_t v) { p[o] = uint8_t(v >> 8), p[o + 1] = uint8_t(v); }
static void Be32(std::vector<uint8_t>& p, size_t o, uint32_t v) {
  p[o] = uint8_t(v >> 24), p[o + 1] = uint8_t(v >> 16), p[o + 2] = uint8_t(v >> 8), p[o + 3] = uint8_t(v);
}
static void Le32(std::vector<uint8_t>& d, uint32_t v) {
  for (int i = 0; i < 4; ++i) d.push_back(uint8_t(v >> (8 * i)));
}
static std::vector<uint8_t> ZlibBlock(const std::vector<uint8_t>& payload) {
  const auto z = importer::deflate::ZlibCompress(payload);
  std::vector<uint8_t> d = {'Z', 'L', 'I', 'B'};
  Le32(d, L::kZlibWord), Le32(d, uint32_t(z.size())), Le32(d, uint32_t(payload.size()));
  d.insert(d.end(), z.begin(), z.end());
  return d;
}
// The payload header as the game checks it: block sizes, 48 / 55 / 42 / 2, the byte sum of every byte from +28 (S115 SLOTTRONS: an
// import that renumbers a song / tron checks it before it rewrites the save).
static void Header(std::vector<uint8_t>& p, bool bad_sum = false) {
  const uint32_t h[6] = {L::kSizeA, L::kSizeB, 48, 55, 42, 2};
  for (int i = 0; i < 6; ++i) Be32(p, size_t(4 * i), h[i]);
  Be32(p, 24, ss::detail::PayloadSum(p) + (bad_sum ? 1 : 0));
}
// S115 SLOTTRONS: a save whose created superstar 0 plays custom tron 823 (default and current movie words) and new song 6001; superstar 1
// tron 107 (a disc number); profile rows 5 / 6 trons 950 (a disc event tron) and 845 (custom, no video anywhere). A tail after the block.
static void MakeTronSave(const fs::path& root, bool bad_sum = false) {
  std::vector<uint8_t> p(L::kPayload, 0);
  const size_t c0 = L::kA + L::kCaw, c1 = c0 + L::kCawStride;
  p[c0 + L::kCawUsed] = 'T', p[c1 + L::kCawUsed] = 'U';
  Be16(p, c0 + L::kCawEntrance + 2, 823), Be16(p, c0 + L::kCawEntrance + 18, 823), Be16(p, c0 + L::kCawEntrance + 16, 6001);
  Be16(p, c1 + L::kCawEntrance + 18, 107);
  const size_t r5 = L::kB + L::kProfile + L::kProfileStride * 5 + L::kProfileEntrance;
  Be16(p, r5 + 18, 950), Be16(p, r5 + L::kProfileStride + 18, 845);
  p[L::kPayload - 1] = 0x5A;
  Header(p, bad_sum);
  std::vector<uint8_t> main(L::kMainPrefix);
  for (size_t i = 0; i < main.size(); ++i) main[i] = uint8_t(i * 3);
  const auto zb = ZlibBlock(p);
  main.insert(main.end(), zb.begin(), zb.end());
  for (char c : std::string("TAILBYTES")) main.push_back(uint8_t(c));
  PutBytes(root / "B13EBABEBABEBABE" / "545408B2" / "00000001" / "SaveData.dat" / "SaveData.Dat", main);
}
static void MakeTronMods(const fs::path& mods) {
  Put(mods / "titantron" / "custom.txt", "823\tMy Tron\n824\tUnused Tron\n");
  Put(mods / "titantron" / "823.mp4", std::string(5000, 'V'));
  Put(mods / "titantron" / "824.mp4", std::string(10, 'u'));
  Put(mods / "titantron" / "107.mp4", std::string(300, 'D'));  // a disc tron's replacement: never carried
  Put(mods / "titantron" / "823.banner.txt", "823.banner.mp4\n");
  Put(mods / "titantron" / "823.banner.mp4", std::string(700, 'b'));
  Put(mods / "music" / "new" / "slots.txt", "6001\tKingdom.mp3\n");
  Put(mods / "music" / "new" / "Kingdom.mp3", std::string(4000, 'K'));
}
static std::set<std::string> Members(const fs::path& zip) {
  std::ifstream f(zip, std::ios::binary | std::ios::ate);
  const uint64_t sz = f ? uint64_t(f.tellg()) : 0;
  std::vector<tron_zip::detail::Member> ms;
  std::set<std::string> out;
  if (f && tron_zip::detail::ReadDirectory(f, sz, ms).empty())
    for (const auto& m : ms) out.insert(m.name);
  return out;
}
static std::vector<uint8_t> PayloadOf(const fs::path& slot) {
  std::vector<uint8_t> raw, p;
  ss::detail::ReadAll(ss::detail::FindSaveFolder(slot) / "SaveData.dat" / "SaveData.Dat", raw, 256ull << 20);
  ss::detail::InflateBlock(raw, L::kMainPrefix, p);
  return p;
}
static int W16(const std::vector<uint8_t>& p, size_t o) { return p.size() > o + 1 ? int(p[o]) << 8 | p[o + 1] : -1; }

// A synthetic save folder: 3 used created-superstar records (one an attire), songs 6001 (a CAW) and 6002 (a stock profile), 2 created
// arenas, DLC mask packs 2 + 6, a logo file of 20 slots with 3 used; the sidecars; and the shared things beside it.
static void MakeSave(const fs::path& root, char salt = 'a') {
  std::vector<uint8_t> p(L::kPayload, 0);
  for (int i = 0; i < 3; ++i) p[L::kA + L::kCaw + L::kCawStride * size_t(i) + L::kCawUsed] = uint8_t('A' + i);
  Be32(p, L::kA + L::kCaw + L::kCawStride * 2 + L::kCawAttire, 1);
  Be16(p, L::kA + L::kCaw + L::kCawMusic, 6001);
  Be16(p, L::kB + L::kProfile + L::kProfileStride * 5 + L::kProfileMusic, 6002);
  Be32(p, L::kA + L::kCard + L::kCardUsed, 1);
  Be32(p, L::kA + L::kCard + L::kCardStride * 7 + L::kCardUsed, 7);
  Be32(p, L::kB + L::kMask, (1u << 2) | (1u << 6));
  p[L::kPayload - 1] = uint8_t(salt);  // (the footer's last byte: two saves differ)
  Header(p);                           // S115 SLOTTRONS: the game's header and byte sum (an import's renumbering checks them)
  std::vector<uint8_t> main(L::kMainPrefix);
  for (size_t i = 0; i < main.size(); ++i) main[i] = uint8_t(i * 7 + salt);
  const auto zb = ZlibBlock(p);
  main.insert(main.end(), zb.begin(), zb.end());
  const fs::path t = root / "B13EBABEBABEBABE" / "545408B2";
  PutBytes(t / "00000001" / "SaveData.dat" / "SaveData.Dat", main);
  std::vector<uint8_t> blob(L::kLogoHeader + 20 * L::kLogoSlot + 4, 0);
  for (int s : {0, 3, 19}) Be32(blob, L::kLogoHeader + L::kLogoSlot * size_t(s), 1);
  std::vector<uint8_t> logo;
  const size_t q = blob.size() / 4;
  for (int b = 0; b < 4; ++b) {
    const auto zl = ZlibBlock(std::vector<uint8_t>(blob.begin() + q * b, b == 3 ? blob.end() : blob.begin() + q * (b + 1)));
    logo.insert(logo.end(), zl.begin(), zl.end());
  }
  PutBytes(t / "00000001" / "00PaintTool.pt" / "SaveData.Dat", logo);
  Put(t / "00000001" / "00CustomSuperStar.cas" / "SaveData.Dat", std::string(5000, salt));
  Put(t / "00000001" / "00CustomArena.car" / "SaveData.Dat", std::string(3000, char(salt + 1)));
  Put(t / "Headers" / "00000001" / "SaveData.dat.header", "header");
  Put(root / "superstars" / "logos" / "pics" / "ab.lgp", std::string(777, 'p'));
  Put(root / "superstars" / "seats.txt", "seats");
  Put(root / "titles" / "logos" / "t.lgx", "title logo");
  Put(root / "arenas" / "logos" / "a.lgx", "arena logo");
  Put(root / "logo_backups" / "b.bin", "logo backup");
  Put(root / "music" / "jukebox_custom.txt", "choice");
  // shared + a stranger's file: never moved (0000000000000000 = marketplace content only: shared, never exported)
  Put(root / "0000000000000000" / "545408B2" / "00000002" / "x.bin", "content record");
  Put(root / "cache" / "shaders" / "x.bin", "shader");
  Put(root / "cache_partition" / "Spectacular.rps", "rps");
  Put(root / "achievements" / "545408B2.toml", "ach");
  Put(root / "keybinds.toml", "keys");
  Put(root / "notes.txt", "not ours");
}
static bool SharedOnly(const std::string& t) { return !ss::IsSaveItem(t) && t != "slots"; }

static void MakeMods(const fs::path& mods) {
  Put(mods / "music" / "new" / "slots.txt", "# header\n6001\tKingdom.mp3\n6002\tOther Song.mp3\tOTHER\n6003\tUnused.mp3\n");
  Put(mods / "music" / "new" / "Kingdom.mp3", std::string(4000, 'K'));
  Put(mods / "music" / "new" / "Other Song.mp3", std::string(3000, 'O'));
  Put(mods / "music" / "new" / "Unused.mp3", std::string(100, 'U'));
}

// A re-zipped export (a phone's file manager, another zip tool): every member DEFLATED, '\' separators, folder entries, reversed order.
static void Rezip(const fs::path& from, const fs::path& to) {
  std::ifstream f(from, std::ios::binary | std::ios::ate);
  const uint64_t sz = uint64_t(f.tellg());
  std::vector<tron_zip::detail::Member> ms;
  tron_zip::detail::ReadDirectory(f, sz, ms);
  struct E { std::string name; std::vector<uint8_t> raw; uint32_t crc, usize; uint64_t at; uint16_t method; };
  std::vector<E> es;
  for (auto it = ms.rbegin(); it != ms.rend(); ++it) {
    const fs::path tmp = to.parent_path() / "rezip.tmp";
    tron_zip::detail::Extract(f, sz, *it, tmp, nullptr);
    const std::string d = Get(tmp);
    std::vector<uint8_t> in(d.begin(), d.end());
    auto z = importer::deflate::ZlibCompress(in);
    E e;
    e.name = it->name;
    for (char& c : e.name)
      if (c == '/') c = '\\';
    e.raw.assign(z.begin() + 2, z.end() - 4), e.crc = mlauncher::zip::Crc32(0, in.data(), in.size()), e.usize = uint32_t(in.size()), e.method = 8;
    es.push_back(e);
    fs::remove(tmp);
  }
  es.push_back({"save/", {}, 0, 0, 0, 0});
  std::vector<uint8_t> o;
  auto u16 = [&](uint16_t v) { o.push_back(uint8_t(v)), o.push_back(uint8_t(v >> 8)); };
  auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back(uint8_t(v >> (8 * i))); };
  for (auto& e : es) {
    e.at = o.size();
    u32(0x04034b50), u16(20), u16(0), u16(e.method), u16(0), u16(0), u32(e.crc), u32(uint32_t(e.raw.size())), u32(e.usize);
    u16(uint16_t(e.name.size())), u16(0);
    o.insert(o.end(), e.name.begin(), e.name.end());
    o.insert(o.end(), e.raw.begin(), e.raw.end());
  }
  const size_t cd = o.size();
  for (auto& e : es) {
    u32(0x02014b50), u16(20), u16(20), u16(0), u16(e.method), u16(0), u16(0), u32(e.crc), u32(uint32_t(e.raw.size())), u32(e.usize);
    u16(uint16_t(e.name.size())), u16(0), u16(0), u16(0), u16(0), u32(0), u32(uint32_t(e.at));
    o.insert(o.end(), e.name.begin(), e.name.end());
  }
  const size_t cds = o.size() - cd;
  u32(0x06054b50), u16(0), u16(0), u16(uint16_t(es.size())), u16(uint16_t(es.size())), u32(uint32_t(cds)), u32(uint32_t(cd)), u16(0);
  PutBytes(to, o);
}

// A copy of the export `from` with its manifest changed by `edit` and `extra` members added (name -> bytes).
template <class Edit>
static void Remake(const fs::path& from, const fs::path& to, Edit edit, const std::vector<std::pair<std::string, std::string>>& extra = {}) {
  std::ifstream f(from, std::ios::binary | std::ios::ate);
  const uint64_t sz = uint64_t(f.tellg());
  std::vector<tron_zip::detail::Member> ms;
  tron_zip::detail::ReadDirectory(f, sz, ms);
  const fs::path tmp = to.parent_path() / "remake.tmp";
  {
    mlauncher::zip::Writer w(to);
    for (const auto& m : ms) {
      tron_zip::detail::Extract(f, sz, m, tmp, nullptr);
      if (m.name == ss::kManifest) {
        nlohmann::json j = nlohmann::json::parse(Get(tmp));
        edit(j);
        w.AddText(m.name, j.dump(1));
      } else {
        w.AddFile(m.name, tmp);
      }
    }
    for (const auto& [n, d] : extra) w.AddText(n, d);
    w.Finish();
  }
  fs::remove(tmp);
}
// One byte of member `name`'s stored bytes changed in place (its CRC no longer matches).
static void FlipMemberByte(const fs::path& zip, const std::string& name) {
  uint64_t at = 0;
  {
    std::ifstream f(zip, std::ios::binary | std::ios::ate);
    const uint64_t sz = uint64_t(f.tellg());
    std::vector<tron_zip::detail::Member> ms;
    tron_zip::detail::ReadDirectory(f, sz, ms);
    for (const auto& m : ms)
      if (m.name == name) {
        uint8_t lh[30];
        tron_zip::detail::ReadAt(f, m.lho, lh, 30);
        at = uint64_t(m.lho) + 30 + tron_zip::detail::L16(lh + 26) + tron_zip::detail::L16(lh + 28);
      }
  }
  std::fstream g(zip, std::ios::binary | std::ios::in | std::ios::out);
  char c = 0;
  g.seekg(std::streamoff(at)), g.read(&c, 1), g.seekp(std::streamoff(at)), c = char(c ^ 0x5A), g.write(&c, 1);
}

static std::string Line(const fs::path& mods, int id) {
  for (const auto& l : ss::detail::ReadSongLines(mods))
    if (l.id == id) return l.file;
  return "";
}

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: save_slots_test WORKDIR [FROZEN_MIRROR]\n");
    return 2;
  }
  const fs::path w = fs::u8path(argv[1]);
  std::error_code ec;
  fs::remove_all(w, ec);
  fs::create_directories(w);

  // ---------------------------------------------------------------- migration
  const fs::path A = w / "A";
  MakeSave(A);
  const auto save_before = SaveSnap(A), shared_before = Snap(A, SharedOnly);
  // 11: the all-zero marketplace folder's record is shared, not the save's (S115 SLOTCORE review, the main session's call)
  Check(save_before.size() == 11, "the synthetic save has its 11 per-save files (" + std::to_string(save_before.size()) + ")");
  Check(fs::exists(A / "0000000000000000") && !ss::IsSaveItem("0000000000000000") && ss::IsShared("0000000000000000"),
        "the all-zero folder (marketplace content) is shared, never a save item");
  Check(ss::MigrateIfNeeded(A).empty(), "migration: the save in the root moves into a slot");
  Check(ss::SlotExists(A, 1) && ss::Active(A) == 1, "migration: slot 1 exists and is active");
  Check(SaveSnap(ss::SlotDir(A, 1)) == save_before, "migration: slot 1 holds the save byte for byte");
  Check(SaveSnap(A).empty(), "migration: no per-save item is left in the root");
  Check(Snap(A, SharedOnly) == shared_before, "migration: the shared things (cache, cache_partition, achievements, keybinds.toml) and a stranger's file stay");
  Check(!fs::exists(A / "slots" / ss::kJournal), "migration: the record is gone when done");
  {
    const auto all = AllSnap(A);
    Check(ss::MigrateIfNeeded(A).empty() && AllSnap(A) == all, "migration: a second call does nothing (idempotent)");
  }
  {  // planted twin 2: a byte changes during the move -> the check must refuse, and nothing is deleted
    const fs::path B = w / "B";
    MakeSave(B);
    const size_t files = AllSnap(B).size();
    ss::detail::g_plant = 2;
    const std::string e = ss::MigrateIfNeeded(B);
    ss::detail::g_plant = 0;
    Check(!e.empty(), "planted twin (a byte changed in the move): the migration check refuses it: " + e);
    Check(!fs::exists(B / "slots" / ss::kJournal) && !ss::SlotExists(B, 1) && AllSnap(B).size() == files && SaveSnap(B).size() == 11,
          "planted twin: the move is rolled back (every file back in the save folder, no record, no slot), never left stuck in a hidden folder");
    Check(ss::MigrateIfNeeded(B).empty() && ss::SlotExists(B, 1) && SaveSnap(B).empty(), "after the roll-back the next start moves the save");
  }
  {  // a FILE with a save item's name at the top (not a folder): moved with the rest, not a check that never passes
    const fs::path T = w / "T";
    MakeSave(T);
    fs::remove_all(T / "titles");
    Put(T / "titles", "a file");
    const auto before = SaveSnap(T);
    const std::string e = ss::MigrateIfNeeded(T);
    Check(e.empty() && SaveSnap(ss::SlotDir(T, 1)) == before && SaveSnap(T).empty(), "a top-level FILE named like a save item moves with the save " + e);
  }
  {  // a kill in the middle: one item moved, the rest still in the root
    const fs::path C = w / "C";
    MakeSave(C);
    const auto before = SaveSnap(C);
    std::vector<ss::detail::FileSum> sums;
    ss::detail::SaveTree(C, sums);
    fs::create_directories(C / "slots");
    const auto items = ss::detail::RootSaveItems(C);
    ss::detail::WriteJson(C / "slots" / ss::kJournal, {{"target", 1}, {"name", "My save"}, {"items", items}, {"files", ss::detail::SumsJson(sums)}});
    fs::create_directories(ss::detail::Staging(C, 1, "migrating"));
    fs::rename(C / "superstars", ss::detail::Staging(C, 1, "migrating") / "superstars");
    Check(ss::MigrateIfNeeded(C).empty() && SaveSnap(ss::SlotDir(C, 1)) == before, "migration resumed after a kill: slot 1 byte for byte");
  }
  // S115 SAVEMOVEFAIL review: the save moved and checked, but slot 1 cannot be put in place (a folder with a file in it is in the way): the
  // move is undone whole like a refused rename, never left locked behind the record. Planted twin 8: not put back.
  for (const int plant : {0, 8}) {
    const fs::path H = w / (plant ? "H8" : "H");
    MakeSave(H);
    const auto before = SaveSnap(H);
    std::vector<ss::detail::FileSum> sums;
    ss::detail::SaveTree(H, sums);
    Put(H / "slots" / "01" / "stray.txt", "in the way");
    ss::detail::WriteJson(H / "slots" / ss::kJournal,
                          {{"target", 1}, {"name", "My save"}, {"items", ss::detail::RootSaveItems(H)}, {"files", ss::detail::SumsJson(sums)}});
    ss::detail::g_plant = plant;
    const std::string e = ss::MigrateIfNeeded(H);
    ss::detail::g_plant = 0;
    const bool whole = SaveSnap(H) == before && !ss::MoveUnfinished(H) && !fs::exists(ss::detail::Staging(H, 1, "migrating")) &&
                       !ss::SlotExists(H, 1) && ss::Active(H) == 0;
    if (plant) {
      Check(!whole && ss::MoveUnfinished(H), "planted twin 8 (a slot that cannot be put in place, not put back): the check below would catch it");
      continue;
    }
    Check(!e.empty() && whole, "slot 1 cannot be put in place: the move is undone whole (the save in the root, no record, no staging folder): " + e);
  }
#if defined(_WIN32)
  // S115 SAVEMOVEFAIL (the player's "Acesso negado"): Windows refuses a folder rename while a file inside it is open elsewhere, here after a
  // killed run had moved the first item. S115 SAVEMOVECOPY: the refused item is copied instead, so what still stops the move is a file NO
  // other program may read (opened with no read sharing): the copy cannot read it, the move is undone WHOLE (every item back in the root,
  // the cut-short copy dropped, no record, no staging folder), the message names the file, and the next start moves it. Planted twin 6:
  // not put back (the old rule).
  for (const int plant : {0, 6}) {
    const fs::path F = w / (plant ? "F6" : "F");
    MakeSave(F);
    const auto before = SaveSnap(F);
    const auto items = ss::detail::RootSaveItems(F);
    std::vector<ss::detail::FileSum> sums;
    ss::detail::SaveTree(F, sums);
    fs::create_directories(F / "slots");
    ss::detail::WriteJson(F / "slots" / ss::kJournal, {{"target", 1}, {"name", "My save"}, {"items", items}, {"files", ss::detail::SumsJson(sums)}});
    const fs::path stage = ss::detail::Staging(F, 1, "migrating");
    fs::create_directories(stage);
    fs::rename(F / items.front(), stage / items.front());  // (the killed run's first move)
    std::error_code why;
    std::string e;
    int fd = -1;  // (titles\ is the last item: a file in it open elsewhere, no other program may read it)
    _wsopen_s(&fd, (F / "titles" / "logos" / "t.lgx").c_str(), _O_RDONLY | _O_BINARY, _SH_DENYRW, 0);
    ss::detail::g_plant = plant;
    e = ss::MigrateIfNeeded(F, &why);
    ss::detail::g_plant = 0;
    if (fd >= 0) _close(fd);
    const bool whole = SaveSnap(F) == before && !ss::MoveUnfinished(F) && !fs::exists(stage) && !ss::SlotExists(F, 1) && ss::Active(F) == 0;
    if (plant) {
      Check(!whole && ss::MoveUnfinished(F), "planted twin 6 (a refused move not put back): the check above would catch it");
      continue;
    }
    Check(fd >= 0 && !e.empty() && ss::detail::RenameRefused(why) && items.back() == "titles" && e.find("titles/logos/t.lgx") != std::string::npos,
          "a file inside the save no other program may read: the copy cannot read it (" + std::to_string(why.value()) + "), said by name: " + e);
    Check(whole, "a move the copy cannot finish is undone whole, the killed run's item and the cut-short copy too: the save byte for byte in the root, no record, no staging folder, no slot");
    Check(ss::MigrateIfNeeded(F).empty() && SaveSnap(ss::SlotDir(F, 1)) == before && SaveSnap(F).empty(),
          "the file closed: the next start moves the save into slot 1");
  }
  // S115 SAVEMOVECOPY (the player's v0.5.4.2 report: "could not move B13EBABEBABEBABE into slot 1 (Acesso negado.)", nothing of ours
  // open): a program that only READS a file inside the profile folder (an indexer, an antivirus scan, a sync client: read sharing on, delete
  // sharing off, as std::ifstream opens) refuses the folder's rename AND its delete. The profile folder is COPIED: slot 1 holds the save byte
  // for byte, the other items moved; the original profile folder stays, listed as a leftover: a second start (the reader still there) moves
  // nothing again (no slot 2), and once the reader closes the next start deletes it quietly.
  // Planted twins: 9 no copy (the v0.5.4.2 rule: undone whole, no slot); 10 the listed leftovers taken for a save at the second start.
  const fs::path held_rel = fs::path("B13EBABEBABEBABE") / "545408B2" / "00000001" / "00CustomArena.car" / "SaveData.Dat";
  const std::vector<std::string> profile = {"B13EBABEBABEBABE"};
  for (const int plant : {0, 9, 10}) {
    const fs::path K = w / ("K" + (plant ? std::to_string(plant) : std::string()));
    MakeSave(K);
    const auto before = SaveSnap(K), shared = Snap(K, SharedOnly);
    std::error_code why;
    {
      std::ifstream held(K / held_rel, std::ios::binary);
      ss::detail::g_plant = plant == 9 ? 9 : 0;
      const std::string e = ss::MigrateIfNeeded(K, &why);
      ss::detail::g_plant = 0;
      const bool copied = e.empty() && !why && ss::SlotExists(K, 1) && ss::Active(K) == 1 && SaveSnap(ss::SlotDir(K, 1)) == before && !ss::MoveUnfinished(K);
      if (plant == 9) {
        Check(!copied && !ss::SlotExists(K, 1), "planted twin 9 (a refused rename not copied): no slot; the check below would catch it (" + e + ")");
        continue;
      }
      Check(copied, "a reader holds a file inside the profile folder: its refused rename is copied, slot 1 holds the save byte for byte " + e);
      bool subset = fs::exists(K / held_rel);  // what is left in the root: the reader's file, and only files of the save as they were
      for (const auto& [rel, bytes] : SaveSnap(K)) subset = subset && rel.rfind("B13EBABEBABEBABE/", 0) == 0 && before.count(rel) && before.at(rel) == bytes;
      Check(subset && ss::LeftoverItems(K) == profile && Snap(K, SharedOnly) == shared,
            "its delete refused too: the original profile folder stays (only its own files), listed as a leftover; the other items moved, the shared things untouched");
      ss::detail::g_plant = plant;
      const std::string e2 = ss::MigrateIfNeeded(K);
      ss::detail::g_plant = 0;
      const bool none_again = e2.empty() && !ss::SlotExists(K, 2) && ss::Active(K) == 1 && ss::LeftoverItems(K) == profile && !ss::MoveUnfinished(K);
      if (plant == 10) {
        Check(!none_again && ss::SlotExists(K, 2), "planted twin 10 (the leftovers taken for a save): the second start moves them into slot 2; the check below would catch it");
        continue;
      }
      Check(none_again, "a second start with the reader still there: the leftover is not moved again (no slot 2), slot 1 stays active, still listed " + e2);
    }
    Check(ss::MigrateIfNeeded(K).empty() && SaveSnap(K).empty() && ss::LeftoverItems(K).empty() && !fs::exists(K / "slots" / ss::kLeftovers) &&
              !ss::SlotExists(K, 2) && SaveSnap(ss::SlotDir(K, 1)) == before,
          "the reader closed: the next start deletes the leftover quietly (no list left), slot 1 unchanged");
  }
  // S115 SAVEMOVECOPY review: what makes a listed leftover a save again is its CONTENT (each file's size + CRC-32 against the slot's copy),
  // never its file times. (1) An indexer or an antivirus that only touches a file's times leaves it a leftover: not moved again, no slot 2.
  // (2) A byte changed in it (the game started by hand on the Save folder) makes it a save again: moved into slot 2, never deleted.
  // Planted twin 12: a changed leftover taken for the slot's copy (deleted at that start: the change would be lost).
  for (const int plant : {0, 12}) {
    const fs::path T = w / ("LC" + (plant ? std::to_string(plant) : std::string()));
    MakeSave(T);
    const auto before = SaveSnap(T);
    {
      std::ifstream held(T / held_rel, std::ios::binary);
      Check(ss::MigrateIfNeeded(T).empty() && ss::LeftoverItems(T) == profile && fs::exists(T / held_rel),
            "a copied move whose original could not be deleted (the leftover the next checks use)");
      fs::last_write_time(T / held_rel, fs::last_write_time(T / held_rel) + std::chrono::hours(1));  // (its times only, the reader still there)
      Check(ss::MigrateIfNeeded(T).empty() && ss::LeftoverItems(T) == profile && !ss::SlotExists(T, 2) && ss::Active(T) == 1,
            "a leftover whose file times changed (an indexer, an antivirus) stays a leftover: not moved again, no slot 2");
    }
    {
      std::fstream f(T / held_rel, std::ios::binary | std::ios::in | std::ios::out);
      char c = 0;
      f.read(&c, 1), f.seekp(0), c = char(c ^ 0x5A), f.write(&c, 1);
    }
    const auto changed = SaveSnap(T);
    ss::detail::g_plant = plant;
    const std::string e = ss::MigrateIfNeeded(T);
    ss::detail::g_plant = 0;
    const bool kept = e.empty() && !changed.empty() && ss::SlotExists(T, 2) && SaveSnap(ss::SlotDir(T, 2)) == changed && SaveSnap(T).empty() &&
                      ss::LeftoverItems(T).empty() && SaveSnap(ss::SlotDir(T, 1)) == before;
    if (plant) {
      Check(!kept && !fs::exists(T / held_rel) && !ss::SlotExists(T, 2),
            "planted twin 12 (a changed leftover taken for the slot's copy): deleted, the change lost; the check below would catch it");
      continue;
    }
    Check(kept, "a byte changed in a leftover: a save again, moved into slot 2 byte for byte (never deleted), slot 1 unchanged " + e);
  }
  // S115 SAVEMOVECOPY: a file NO other program may read, held from the first start on: nothing is moved, the message names the file, the
  // save stays whole in the root (no record: the starts play it there).
  {
    const fs::path N = w / "N";
    MakeSave(N);
    const auto before = SaveSnap(N);
    int fd = -1;
    _wsopen_s(&fd, (N / held_rel).c_str(), _O_RDONLY | _O_BINARY, _SH_DENYRW, 0);
    std::error_code why;
    const std::string e = ss::MigrateIfNeeded(N, &why);
    if (fd >= 0) _close(fd);
    Check(fd >= 0 && !e.empty() && e.find("00CustomArena.car/SaveData.Dat") != std::string::npos && ss::detail::RenameRefused(why) &&
              SaveSnap(N) == before && !ss::SlotExists(N, 1) && !ss::MoveUnfinished(N) && ss::Active(N) == 0,
          "a file no other program may read: nothing moved, the file named (" + std::to_string(why.value()) + "): " + e);
    Check(ss::MigrateIfNeeded(N).empty() && SaveSnap(ss::SlotDir(N, 1)) == before && SaveSnap(N).empty(), "the file closed: the next start moves the save");
  }
  // S115 SAVEMOVECOPY: the launcher killed at each step of a copied move (detail::KillPoint 1 mid-copy, 2 all moved / copied, 3 the slot in
  // place, 4 the leftover listed, 5 the record gone), the reader still there: until step 5 the record stays (no start plays the save), and
  // the next start finishes the move: slot 1 byte for byte, the original listed, never a second slot. Planted twin 11 (killed at step 3):
  // the resumed move takes the copied original for a half-moved save (the v0.5.4.2 rule) and never finishes.
  for (const int step : {1, 2, 3, 4, 5}) {
    for (const int plant : {0, 11}) {
      if (plant && step != 3) continue;
      const fs::path P = w / ("kill" + std::to_string(step) + (plant ? "p" : ""));
      MakeSave(P);
      const auto before = SaveSnap(P);
      std::string e;
      {
        std::ifstream held(P / held_rel, std::ios::binary);
        bool killed = false;
        ss::detail::g_kill = step;
        try {
          ss::MigrateIfNeeded(P);
        } catch (const ss::detail::Killed&) {
          killed = true;
        }
        ss::detail::g_kill = 0;
        const bool record = ss::MoveUnfinished(P) == (step < 5);
        ss::detail::g_plant = plant;
        e = ss::MigrateIfNeeded(P);
        ss::detail::g_plant = 0;
        const bool done = killed && record && e.empty() && ss::Active(P) == 1 && SaveSnap(ss::SlotDir(P, 1)) == before && !ss::MoveUnfinished(P) &&
                          !ss::SlotExists(P, 2) && ss::LeftoverItems(P) == profile;
        if (plant) {
          Check(!done, "planted twin 11 (a resumed move takes the copied original for a half-moved save): the check below would catch it (" + e + ")");
          continue;
        }
        Check(done, "killed at step " + std::to_string(step) + " of a copied move, then a start (the reader still there): slot 1 byte for byte, the original listed, no second slot " + e);
      }
      Check(ss::MigrateIfNeeded(P).empty() && SaveSnap(P).empty() && ss::LeftoverItems(P).empty() && SaveSnap(ss::SlotDir(P, 1)) == before && !ss::SlotExists(P, 2),
            "killed at step " + std::to_string(step) + ": the reader closed, the next start deletes the leftover");
    }
  }
  // S115 SAVEMOVEFAIL review (the main session's call): EXPORT of the save a failed move left in the Save folder (ExportRoot). Read only,
  // the save's files only (never cache\, slots\, the marketplace folder, keybinds or a stranger's file); a file another program holds open
  // for reading still exports; a file with a byte range locked by another program is said by name and no zip is left (planted twin 7: a
  // short read taken as the whole file gives a zip that looks whole).
  {
    const fs::path G = w / "G", GM = w / "Gmods";
    MakeSave(G);
    MakeMods(GM);
    fs::create_directories(G / "slots");  // (what a put-back leaves: an empty slots\ folder)
    const auto before = AllSnap(G);
    const fs::path z = w / "root.zip";
    std::string e;
    {
      std::ifstream held(G / "titles" / "logos" / "t.lgx", std::ios::binary);
      e = ss::ExportRoot(G, GM, 20, z);
    }
    std::set<std::string> want = {ss::kManifest};
    for (const auto& kv : SaveSnap(G)) want.insert("save/" + kv.first);
    const std::set<std::string> got = Members(z);
    bool extra = false;  // anything but the manifest, the save's files, its songs and its trons
    for (const std::string& m : got) extra = extra || !(want.count(m) || m.rfind("music/new/", 0) == 0 || m.rfind("trons/", 0) == 0);
    Check(e.empty() && std::includes(got.begin(), got.end(), want.begin(), want.end()) && !extra && AllSnap(G) == before,
          "export of the save in the Save folder (a file in it held open elsewhere): its files only, the folder untouched " + e);
    const ss::ImportInfo i = ss::Inspect(z);
    Check(i.error.empty() && i.name == "My save" && i.caws == 2 && i.logo_slots == 20 && i.songs == 2,
          "export of the save in the Save folder: the manifest (its name, counts, the 20 logo slots it plays with, its 2 songs)");
    const fs::path lf = G / "B13EBABEBABEBABE" / "545408B2" / "00000001" / "00CustomSuperStar.cas" / "SaveData.Dat";
    for (const int plant : {0, 7}) {
      const fs::path zl = w / (plant ? "root_lock7.zip" : "root_lock.zip");
      fs::path part = zl;
      part += ".part";
      int fd = -1;
      _wsopen_s(&fd, lf.c_str(), _O_RDWR | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE);
      const bool locked = fd >= 0 && _locking(fd, _LK_NBLCK, 16) == 0;  // (bytes 0..15: another handle's read of them fails)
      ss::detail::g_plant = plant;
      e = ss::ExportRoot(G, GM, 20, zl);
      ss::detail::g_plant = 0;
      if (fd >= 0) _close(fd);
      if (plant) {
        Check(locked && e.empty() && fs::exists(zl), "planted twin 7 (a short read taken as the whole file): a zip that looks whole; the check below would catch it");
        continue;
      }
      Check(locked && !e.empty() && e.find("00CustomSuperStar.cas") != std::string::npos && !fs::exists(zl) && !fs::exists(part),
            "export with a byte range of a save file locked by another program: said by name, no zip and no part file: " + e);
    }
    Check(AllSnap(G) == before, "export never writes the Save folder");
  }
#endif
  {
    const fs::path E = w / "E";
    fs::create_directories(E);
    Check(ss::MigrateIfNeeded(E).empty() && ss::SlotExists(E, 1) && ss::Active(E) == 1 && !ss::Info(E, 1).has_save,
          "a folder with no save gets an empty slot 1");
    MakeSave(E, 'q');
    const auto before = SaveSnap(E);
    // S115 (the main session's call): the slot a moved save lands in becomes active (the phone's COPY MY OLD FILES after START FRESH)
    Check(ss::MigrateIfNeeded(E).empty() && SaveSnap(ss::SlotDir(E, 2)) == before && ss::Active(E) == 2,
          "a save found in the root while slot 1 is taken goes into slot 2, and slot 2 becomes ACTIVE (PLAY starts the save just moved in)");
  }

  // ---------------------------------------------------------------- what a slot shows
  {
    const ss::SlotInfo s = ss::Info(A, 1);
    Check(s.exists && s.has_save && s.error.empty(), "slot 1 reads (" + s.error + ")");
    Check(s.caws == 2 && s.arenas == 2 && s.logos == 3, "counts: 2 CAWs (the attire not counted), 2 arenas, 3 logos (got " +
                                                          std::to_string(s.caws) + " / " + std::to_string(s.arenas) + " / " + std::to_string(s.logos) + ")");
    Check(s.needs_dlc == std::vector<std::string>{"2", "6"}, "needs_dlc from the save's pack mask: 2 and 6");
    Check(s.logo_slots == 100 && ss::LogoSlotsOf(A, 1) == 100, "logo slots: 100 (the launchers' default)");
    Check(ss::List(A).size() == 10 && !ss::List(A)[1].exists, "List: 10 rows, slot 2 empty");
    Check(ss::MissingDlc(s.needs_dlc, {1, 2, 3}) == std::vector<std::string>{"6"}, "MissingDlc: pack 6 missing");
    const auto args = ss::GameRootArgs(A, 1);
    Check(args.size() == 2 && args[0].rfind("--user_data_root=", 0) == 0 && args[1].rfind("--wwe2k14_shared_root=", 0) == 0 &&
              fs::u8path(args[0].substr(17)) == ss::SlotDir(A, 1) && fs::u8path(args[1].substr(22)) == A,
          "GameRootArgs: the slot as --user_data_root, the root as --wwe2k14_shared_root");
  }

  // ---------------------------------------------------------------- export / import
  const fs::path M = w / "mods";
  MakeMods(M);
  const fs::path zipA = w / "slot1.zip";
  Check(ss::Export(A, 1, M, zipA).empty() && fs::exists(zipA) && !fs::exists(w / "slot1.zip.part"), "export: slot 1 -> one zip");
  {
    const ss::ImportInfo i = ss::Inspect(zipA);
    Check(i.error.empty() && i.name == "My save" && i.needs_dlc == std::vector<std::string>{"2", "6"} && i.logo_slots == 100 && i.songs == 2 &&
              i.caws == 2,
          "export: the manifest lists the name, the DLC packs 2 and 6, 100 logo slots and the 2 songs the superstars use");
    ss::detail::g_plant = 3;
    const fs::path z3 = w / "plant3.zip";
    ss::Export(A, 1, M, z3);
    ss::detail::g_plant = 0;
    Check(ss::Inspect(z3).needs_dlc.empty(), "planted twin (the manifest drops the DLC): the check above would catch it");
  }
  {
    ss::ImportResult r;
    Check(ss::Import(A, zipA, 3, false, M, &r).empty(), "import: the zip into slot 3");
    Check(SaveSnap(ss::SlotDir(A, 3)) == SaveSnap(ss::SlotDir(A, 1)), "import: slot 3 = slot 1 byte for byte (save + sidecars)");
    Check(r.songs_added.empty() && r.clashes.empty(), "import: the same songs at the same ids: nothing added");
    Check(ss::Info(A, 3).needs_dlc == std::vector<std::string>{"2", "6"} && ss::Info(A, 3).name == "My save",
          "missing DLC never refuses: the slot lists packs 2 and 6");
  }
  {  // a phone-made / re-zipped export into another device's folder, its mods without the songs
    const fs::path zipP = w / "phone.zip", P = w / "P", PM = w / "Pmods";
    Rezip(zipA, zipP);
    fs::create_directories(P);
    ss::ImportResult r;
    const std::string e = ss::Import(P, zipP, 1, false, PM, &r);
    Check(e.empty() && SaveSnap(ss::SlotDir(P, 1)) == SaveSnap(ss::SlotDir(A, 1)), "a re-zipped (deflated, '\\' names) export imports byte for byte " + e);
    Check(r.songs_added.size() == 2 && Line(PM, 6001) == "Kingdom.mp3" && Line(PM, 6002) == "Other Song.mp3" &&
              Get(PM / "music" / "new" / "Kingdom.mp3") == std::string(4000, 'K'),
          "its songs go in under the save's own ids 6001 / 6002");
  }

  // ---------------------------------------------------------------- 10 slots, new / duplicate / rename / delete
  Check(!ss::NewEmpty(A, 11, "x").empty() && !ss::Import(A, zipA, 11, false, M).empty() && !ss::Duplicate(A, 1, 0).empty() &&
            ss::SlotDir(A, 11).empty() && !ss::SetActive(A, 11).empty(),
        "the 11th slot (and slot 0) is refused");
  Check(ss::NewEmpty(A, 5, "Fresh").empty() && ss::Info(A, 5).name == "Fresh" && !ss::Info(A, 5).has_save, "new empty slot 5");
  Check(!ss::NewEmpty(A, 5, "Again").empty(), "a slot in use is not made again");
  Check(ss::Duplicate(A, 1, 6).empty() && SaveSnap(ss::SlotDir(A, 6)) == SaveSnap(ss::SlotDir(A, 1)) && ss::Info(A, 6).name == "My save copy",
        "duplicate slot 1 -> 6, byte for byte");
  Check(ss::Rename(A, 6, "  The copy  ").empty() && ss::Info(A, 6).name == "The copy" && !ss::Rename(A, 6, "   ").empty(), "rename (trimmed; empty refused)");
  Check(ss::MarkPlayed(A, 6).empty() && !ss::Info(A, 6).last_played.empty(), "MarkPlayed sets last played");
  Check(ss::SetActive(A, 6).empty() && ss::Active(A) == 6, "SetActive");
  Check(ss::Delete(A, 6).empty() && !ss::SlotExists(A, 6) && !fs::exists(ss::SlotDir(A, 6)) && ss::Active(A) == 1,
        "delete slot 6 (folder gone; the active slot falls back to slot 1)");
  {
    ss::ImportResult r;
    Check(!ss::Import(A, zipA, 3, false, M).empty(), "import into a used slot without replace is refused");
    const std::string e = ss::Import(A, zipA, 3, true, M, &r);
    Check(e.empty() && !r.backup.empty() && fs::exists(r.backup / ss::kSlotFile) && SaveSnap(r.backup) == SaveSnap(ss::SlotDir(A, 1)),
          "import with replace: the old slot 3 is backed up first (" + e + ")");
  }

  // ---------------------------------------------------------------- song clashes
  auto clash_mods = [&](const fs::path& q) {
    Put(q / "music" / "new" / "slots.txt", "6001\tTheirs.mp3\n");
    Put(q / "music" / "new" / "Theirs.mp3", std::string(999, 'T'));
    Put(q / "music" / "new" / "Other Song.mp3", std::string(555, 'X'));  // the same NAME as the save's 6002, different song, no line yet
  };
  {
    const fs::path R = w / "R", Q = w / "Qmods";
    clash_mods(Q);
    fs::create_directories(R);
    ss::ImportResult r;
    Check(ss::Import(R, zipA, 1, false, Q, &r).empty(), "import with clashing songs");
    Check(Get(Q / "music" / "new" / "Theirs.mp3") == std::string(999, 'T') && Line(Q, 6001) == "Theirs.mp3",
          "a song id clash never overwrites the importer's song (6001 stays Theirs.mp3, bytes unchanged)");
    Check(r.clashes.size() == 1 && r.clashes[0].save_id == 6001 && r.clashes[0].new_id == 6003 && r.clashes[0].renumbered &&
              Line(Q, 6003) == "Kingdom.mp3" && W16(PayloadOf(ss::SlotDir(R, 1)), L::kA + L::kCaw + L::kCawMusic) == 6003,
          "the save's 6001 song is added under the next free id (6003: 6002 is the save's own) and its superstar's word follows it");
    Check(Get(Q / "music" / "new" / "Other Song.mp3") == std::string(555, 'X') && Line(Q, 6002) == "Other Song (2).mp3" &&
              Get(Q / "music" / "new" / "Other Song (2).mp3") == std::string(3000, 'O'),
          "a free id whose file name is taken: the song goes in under that id with a new name; theirs untouched");
  }
  {  // planted twin 1: the overwrite the rule forbids
    const fs::path R = w / "R2", Q = w / "Q2mods";
    clash_mods(Q);
    fs::create_directories(R);
    ss::detail::g_plant = 1;
    ss::Import(R, zipA, 1, false, Q);
    ss::detail::g_plant = 0;
    Check(Get(Q / "music" / "new" / "Theirs.mp3") != std::string(999, 'T'), "planted twin (overwrite): the clash check above would catch it");
  }

  {  // a song whose bytes are damaged in the zip: the save goes in, the song does not, and no slots.txt line is left holding its id
    const fs::path z = w / "badsong.zip", R = w / "R3", Q = w / "Q3mods";
    fs::copy_file(zipA, z);
    FlipMemberByte(z, "music/new/Kingdom.mp3");
    fs::create_directories(R);
    ss::ImportResult r;
    std::string e = "threw";
    try {
      e = ss::Import(R, z, 1, false, Q, &r);
    } catch (...) {
    }
    Check(e.empty() && !r.music_error.empty() && Line(Q, 6001).empty() && !fs::exists(Q / "music" / "new" / "Kingdom.mp3") &&
              Line(Q, 6002) == "Other Song.mp3",
          "a damaged song: no line and no file for it (its id stays free), the other song goes in (" + e + " / " + r.music_error + ")");
  }
  {  // a damaged manifest song list (a number, a crc that is text) and a member name that is not UTF-8: imported or refused, never thrown
    const fs::path z = w / "odd.zip", R = w / "R4", Q = w / "Q4mods";
    Remake(zipA, z, [](nlohmann::json& j) {
      j["music"] = nlohmann::json::array({5, {{"id", 6001}, {"file", "Kingdom.mp3"}, {"crc", "x"}}});
    });
    fs::create_directories(R);
    std::string e = "threw";
    try {
      e = ss::Import(R, z, 1, false, Q);
    } catch (...) {
    }
    Check(e.empty() && ss::Info(R, 1).has_save, "a manifest whose song list is damaged: the save imports, no exception (" + e + ")");
    const fs::path z2 = w / "badname.zip";
    Remake(zipA, z2, [](nlohmann::json&) {}, {{std::string("save/superstars/bad\xff.bin"), "x"}});
    std::string e2 = "threw", e3 = "threw";
    try {
      e2 = ss::Import(w / "R5", z2, 1, false, Q);
    } catch (...) {
    }
    try {
      e3 = ss::Inspect(z2).error;
    } catch (...) {
    }
    Check(!e2.empty() && e2 != "threw" && !e3.empty() && e3 != "threw" && !ss::SlotExists(w / "R5", 1),
          "a member name that is not UTF-8: Inspect and Import refuse it, no exception (" + e2 + ")");
  }
  {  // slots.txt edited in a non-UTF-8 editor: export and import read it without an exception
    const fs::path R = w / "R6", Q = w / "Q6mods";
    MakeMods(Q);
    Put(Q / "music" / "new" / "slots.txt", "6001\tKingdom.mp3\n6002\tBeyonc\xe9.mp3\n");
    std::string e = "threw", e2 = "threw";
    try {
      e = ss::Export(A, 1, Q, w / "ansi.zip");
    } catch (...) {
    }
    fs::create_directories(R);
    try {
      e2 = ss::Import(R, zipA, 1, false, Q);
    } catch (...) {
    }
    Check(e.empty() && e2.empty(), "a slots.txt line that is not UTF-8: export and import go on, no exception (" + e + " / " + e2 + ")");
  }

  // ---------------------------------------------------------------- S115 SLOTTRONS: custom trons travel with the save; a clash renumbers
  {
    const fs::path TA = w / "TA", TM = w / "Tmods";
    MakeTronSave(TA);
    MakeTronMods(TM);
    Check(ss::MigrateIfNeeded(TA).empty(), "trons: the tron save moves into slot 1");
    const ss::SaveFacts tf = ss::ReadSaveFacts(ss::SlotDir(TA, 1));
    Check(tf.error.empty() && tf.trons == std::set<int>{823, 845} && tf.songs == std::set<int>{6001},
          "trons: the save's custom tron numbers are 823 (a CAW's default + current) and 845 (a profile row); 107 / 950 are disc numbers, not taken");
    const fs::path zipT = w / "trons.zip";
    Check(ss::Export(TA, 1, TM, zipT).empty(), "trons: export");
    const ss::ImportInfo ti = ss::Inspect(zipT);
    const auto names = Members(zipT);
    Check(ti.error.empty() && ti.trons == 1 && ti.songs == 1, "trons: Inspect counts 1 tron and 1 song");
    Check(names.count("trons/823.mp4") && names.count("trons/823.banner.mp4"), "trons: the zip carries trons/823.mp4 and its own banner video");
    bool stray = false;
    for (const auto& n : names) stray = stray || (n.rfind("trons/", 0) == 0 && n.rfind("trons/823.", 0) != 0);
    Check(!stray, "trons: no other tron file is carried (107 = a disc number's replacement, 824 = not used by the save, 845 = no video)");
    {
      ss::detail::Opened o;
      ss::detail::Open(zipT, o);
      Check(o.man["trons"].size() == 1 && o.man["trons"][0]["id"] == 823 && o.man["trons"][0]["name"] == "My Tron" &&
                o.man["trons"][0]["banner_mode"] == "file" && o.man["trons_missing"] == nlohmann::json::array({845}),
            "trons: the manifest lists 823 (name, banner) and 845 as missing");
    }
    {  // planted twin 5: a disc number exported -> the "no other tron file" check above would catch it
      const fs::path TB = w / "TB";
      MakeTronSave(TB);
      ss::MigrateIfNeeded(TB);
      ss::detail::g_plant = 5;
      ss::Export(TB, 1, TM, w / "plant5.zip");
      ss::detail::g_plant = 0;
      Check(Members(w / "plant5.zip").count("trons/107.mp4") == 1, "planted twin 5 (a disc tron exported): the check above would catch it");
    }
    {  // into another device: the tron there byte for byte, its line and banner; the save unchanged
      const fs::path TI = w / "TI", TIM = w / "TImods";
      fs::create_directories(TI);
      ss::ImportResult r;
      Check(ss::Import(TI, zipT, 1, false, TIM, &r).empty() && r.clashes.empty() && r.trons_added.size() == 1 && r.tron_error.empty(),
            "trons: import into an empty mods folder (" + r.tron_error + ")");
      Check(Get(TIM / "titantron" / "823.mp4") == Get(TM / "titantron" / "823.mp4") &&
                Get(TIM / "titantron" / "823.banner.mp4") == Get(TM / "titantron" / "823.banner.mp4") &&
                Get(TIM / "titantron" / "823.banner.txt") == "823.banner.mp4\n",
            "trons: 823's video and banner arrive byte for byte");
      const auto lib = wwe2k14::tron_slots_core::ReadSlots(TIM / "titantron");
      Check(lib.listed.size() == 1 && lib.listed[0].id == 823 && lib.listed[0].name == "My Tron", "trons: custom.txt lists 823 My Tron");
      Check(SaveSnap(ss::SlotDir(TI, 1)) == SaveSnap(ss::SlotDir(TA, 1)), "trons: no clash, the save goes in byte for byte");
    }
    {  // the same file at the same number: nothing to do
      const fs::path TS = w / "TS";
      fs::create_directories(TS);
      const auto before = AllSnap(TM);
      ss::ImportResult r;
      Check(ss::Import(TS, zipT, 1, false, TM, &r).empty() && r.clashes.empty() && r.trons_added.empty() && r.songs_added.empty() &&
                AllSnap(TM) == before,
            "trons: the importer has the same tron and song (same CRC): nothing added, the mods folder unchanged");
    }
    auto clash_mods = [&](const fs::path& q) {
      Put(q / "titantron" / "custom.txt", "823\tTheirs\n");
      Put(q / "titantron" / "823.mp4", std::string(999, 'X'));
      Put(q / "music" / "new" / "slots.txt", "6001\tTheirs.mp3\n");
      Put(q / "music" / "new" / "Theirs.mp3", std::string(999, 'T'));
    };
    {  // a clash: the importer's 823 and 6001 are other files -> the imported ones get the next free numbers and the save follows
      const fs::path CR = w / "CR", CM = w / "Cmods";
      clash_mods(CM);
      fs::create_directories(CR);
      ss::ImportResult r;
      Check(ss::Import(CR, zipT, 1, false, CM, &r).empty(), "clash: the import goes in");
      Check(Get(CM / "titantron" / "823.mp4") == std::string(999, 'X') && Get(CM / "music" / "new" / "Theirs.mp3") == std::string(999, 'T'),
            "clash: the importer's own 823 and 6001 are untouched");
      Check(Get(CM / "titantron" / "824.mp4") == Get(TM / "titantron" / "823.mp4") && Get(CM / "titantron" / "824.banner.txt") == "824.banner.mp4\n" &&
                Get(CM / "titantron" / "824.banner.mp4") == Get(TM / "titantron" / "823.banner.mp4") && Line(CM, 6002) == "Kingdom.mp3",
            "clash: the imported tron is 824 (video + its renamed banner), the imported song 6002");
      const auto lib = wwe2k14::tron_slots_core::ReadSlots(CM / "titantron");
      Check(lib.listed.size() == 2 && lib.listed[1].id == 824 && lib.listed[1].name == "My Tron", "clash: custom.txt lists 824 My Tron beside their 823");
      const ss::SongClash* tc = nullptr;
      const ss::SongClash* sc = nullptr;
      for (const auto& c : r.clashes) (c.tron ? tc : sc) = &c;
      Check(r.clashes.size() == 2 && tc && tc->save_id == 823 && tc->new_id == 824 && tc->renumbered && tc->words == 2 && sc && sc->save_id == 6001 &&
                sc->new_id == 6002 && sc->words == 1,
            "clash: both listed (tron 823 -> 824, 2 save words; song 6001 -> 6002, 1 word)");
      Check(tc && ss::ClashWarning(*tc).find("number 823 was already used by a different tron here") != std::string::npos,
            "clash: the warning names the number and why: " + (tc ? ss::ClashWarning(*tc) : std::string("?")));
      const auto p = PayloadOf(ss::SlotDir(CR, 1));
      const size_t e0 = L::kA + L::kCaw + L::kCawEntrance, e1 = e0 + L::kCawStride;
      const size_t p5 = L::kB + L::kProfile + L::kProfileStride * 5 + L::kProfileEntrance, p6 = p5 + L::kProfileStride;
      Check(W16(p, e0 + 2) == 824 && W16(p, e0 + 18) == 824 && W16(p, e0 + 16) == 6002,
            "clash: the imported superstar's movie words (+2 / +18) read back 824 and his music word 6002");
      Check(W16(p, e1 + 18) == 107 && W16(p, p5 + 18) == 950 && W16(p, p6 + 18) == 845, "clash: every other movie word is left (107, 950, 845)");
      Check(p.size() == L::kPayload && ss::detail::PayloadSum(p) == uint32_t(W16(p, 24) << 16 | W16(p, 26)),
            "clash: the payload's byte sum is written again (the game's load check)");
      const std::string a = Get(ss::detail::FindSaveFolder(ss::SlotDir(TA, 1)) / "SaveData.dat" / "SaveData.Dat");
      const std::string b = Get(ss::detail::FindSaveFolder(ss::SlotDir(CR, 1)) / "SaveData.dat" / "SaveData.Dat");
      Check(a.substr(0, L::kMainPrefix + 8) == b.substr(0, L::kMainPrefix + 8) && b.size() > 9 && a.substr(a.size() - 9) == b.substr(b.size() - 9),
            "clash: the prefix, the block's word and the tail after the block are kept byte for byte");
      const ss::SaveFacts cf = ss::ReadSaveFacts(ss::SlotDir(CR, 1));
      Check(cf.error.empty() && cf.trons == std::set<int>{824, 845} && cf.songs == std::set<int>{6002}, "clash: the rewritten save reads (trons 824 / 845, song 6002)");
    }
    {  // planted twin 4: the rewrite skipped -> the words read back 823
      const fs::path CR = w / "CR4", CM = w / "C4mods";
      clash_mods(CM);
      fs::create_directories(CR);
      ss::detail::g_plant = 4;
      ss::Import(CR, zipT, 1, false, CM);
      ss::detail::g_plant = 0;
      Check(W16(PayloadOf(ss::SlotDir(CR, 1)), L::kA + L::kCaw + L::kCawEntrance + 18) == 823,
            "planted twin 4 (the save words not rewritten): the read-back above would catch it");
    }
    {  // every band number used here: the importer's 823 stays, the import goes in, the clash says it was not renumbered
      const fs::path FR = w / "FR", FM = w / "Fmods";
      std::string lines;
      for (int n : wwe2k14::tron_slots_core::BandIds()) lines += std::to_string(n) + "\tT " + std::to_string(n) + "\n";
      Put(FM / "titantron" / "custom.txt", lines);
      Put(FM / "titantron" / "823.mp4", std::string(999, 'X'));
      fs::create_directories(FR);
      ss::ImportResult r;
      const std::string e = ss::Import(FR, zipT, 1, false, FM, &r);
      const bool kept = r.clashes.size() == 1 && r.clashes[0].tron && !r.clashes[0].renumbered && r.clashes[0].why.find("no free") != std::string::npos;
      Check(e.empty() && kept && Get(FM / "titantron" / "823.mp4") == std::string(999, 'X') &&
                W16(PayloadOf(ss::SlotDir(FR, 1)), L::kA + L::kCaw + L::kCawEntrance + 18) == 823,
            "band full: the import goes in, 823 is not renumbered, the importer's file and the save's word stay (" + e + ")");
    }
    {  // a save whose own byte sum is wrong cannot be rewritten: the import still goes in, the clash says why
      const fs::path BA = w / "BA", BR = w / "BR", BM = w / "Bmods";
      MakeTronSave(BA, true);
      ss::MigrateIfNeeded(BA);
      const fs::path zb = w / "badsum.zip";
      ss::Export(BA, 1, TM, zb);
      clash_mods(BM);
      fs::create_directories(BR);
      ss::ImportResult r;
      const std::string e = ss::Import(BR, zb, 1, false, BM, &r);
      bool said = r.clashes.size() == 2;
      for (const auto& c : r.clashes) said = said && !c.renumbered && c.why.find("could not be changed") != std::string::npos;
      Check(e.empty() && said && !fs::exists(BM / "titantron" / "824.mp4") && SaveSnap(ss::SlotDir(BR, 1)) == SaveSnap(ss::SlotDir(BA, 1)),
            "a save that cannot be rewritten: imported as it is, nothing renumbered, the clashes say why (" + e + ")");
    }
    {  // S115 review: a renumbered tron whose file cannot be put in (a damaged zip member) leaves the save's words at 823 (the importer's own
       // tron plays, as before the import; no word names a number that holds no file) and the clash says so; the song still goes to 6002
      const fs::path DZ = w / "damaged.zip", DR = w / "DR", DM = w / "Dmods";
      fs::copy_file(zipT, DZ, fs::copy_options::overwrite_existing);
      FlipMemberByte(DZ, "trons/823.mp4");
      clash_mods(DM);
      fs::create_directories(DR);
      ss::ImportResult r;
      const std::string e = ss::Import(DR, DZ, 1, false, DM, &r);
      const auto p = PayloadOf(ss::SlotDir(DR, 1));
      const size_t e0 = L::kA + L::kCaw + L::kCawEntrance;
      bool said = false;
      for (const auto& c : r.clashes) said = said || (c.tron && !c.renumbered && c.new_id == 823 && !c.why.empty());
      Check(e.empty() && !r.tron_error.empty() && said && !fs::exists(DM / "titantron" / "824.mp4") && W16(p, e0 + 2) == 823 &&
                W16(p, e0 + 18) == 823 && W16(p, e0 + 16) == 6002,
            "review: a renumbered tron that cannot be put in keeps the save's words at 823 and says so; the song follows to 6002");
    }
    {  // S115 review: the next free number is never one the save itself names, whatever its manifest lists (here a manifest without
       // trons_missing: profile row 6's 845 is listed nowhere); the importer holds 823..843, so 845 would be next
      const fs::path HZ = w / "held.zip", HR = w / "HR", HM = w / "Hmods";
      Remake(zipT, HZ, [](nlohmann::json& j) { j.erase("trons_missing"); });
      std::string lines;
      for (int n = 823; n <= 843; ++n) lines += std::to_string(n) + "\tT " + std::to_string(n) + "\n";
      Put(HM / "titantron" / "custom.txt", lines);
      Put(HM / "titantron" / "823.mp4", std::string(999, 'X'));
      fs::create_directories(HR);
      ss::ImportResult r;
      const std::string e = ss::Import(HR, HZ, 1, false, HM, &r);
      const auto p = PayloadOf(ss::SlotDir(HR, 1));
      const size_t p6 = L::kB + L::kProfile + L::kProfileStride * 6 + L::kProfileEntrance;
      Check(e.empty() && r.clashes.size() == 1 && r.clashes[0].tron && r.clashes[0].new_id == 846 && W16(p, p6 + 18) == 845 &&
                W16(p, L::kA + L::kCaw + L::kCawEntrance + 18) == 846,
            "review: the renumbered tron skips 845, which the save's profile row 6 already names (846; row 6 keeps 845)");
    }
  }

  // ---------------------------------------------------------------- the frozen mirror (a real save), copied
  if (argc >= 3 && fs::is_directory(fs::u8path(argv[2]))) {
    const fs::path F = w / "frozen";
    fs::copy(fs::u8path(argv[2]), F, fs::copy_options::recursive);
    const auto before = SaveSnap(F), shared = Snap(F, SharedOnly);
    Check(ss::MigrateIfNeeded(F).empty() && SaveSnap(ss::SlotDir(F, 1)) == before && Snap(F, SharedOnly) == shared,
          "frozen mirror copy: migration byte for byte, shared left (" + std::to_string(before.size()) + " files)");
    const ss::SlotInfo s = ss::Info(F, 1);
    std::string dlc;
    for (const auto& d : s.needs_dlc) dlc += d + " ";
    std::printf("      frozen: %d CAWs, %d arenas, %d logos, DLC [%s], logo slots %d %s\n", s.caws, s.arenas, s.logos, dlc.c_str(), s.logo_slots,
                s.error.c_str());
    Check(s.error.empty() && s.has_save, "frozen mirror copy: the save reads");
    const fs::path z = w / "frozen.zip";
    Check(ss::Export(F, 1, w / "nomods", z).empty() && ss::Import(F, z, 2, false, w / "nomods").empty() &&
              SaveSnap(ss::SlotDir(F, 2)) == SaveSnap(ss::SlotDir(F, 1)),
          "frozen mirror copy: export -> import into slot 2, byte for byte");
  } else {
    std::printf("SKIP  the frozen mirror (no path given)\n");
  }

  std::printf("%s: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
