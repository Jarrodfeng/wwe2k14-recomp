// S113 LOGOSLOTS-A (docs\research\s113\LOGOSLOTS_A.md): the unit of src\logo_slots_file_core.h (the Create-a-Logo file's rules at any
// slot count, which src\logo_slots_file.h's hooks run when the switch is 100). Built and run by tools\tests\logo_slots_file_test.ps1
// (argv[1] = the repo root, for the static checks). 0 game runs.
//   (a) the slot sum is the launchers' LogoSlotSum (proved there against the game's own files) on random slots;
//   (b) at 20 slots the rules give the launchers' trailing word and file check (good file and a planted one-byte twin);
//   (c) the new-file init: at 20 slots byte for byte a model of sub_833D0978 + sub_827D9FF8 read off their listings; at 100 the same per slot;
//   (d) the Paint Tool's sums at 100: only the changed slots dated and summed, the trailing word at the 100-slot end, the check passes;
//   (e) the picker's sums at 100: every stored sum, the launchers' CheckLogoBlob passes over all 100;
//   (f) a stock file in a 100-slot buffer (tail garbage): padded (its bytes kept, slot 21's used word, which held the old trailer, 0 and
//       every new slot fresh), passes at 100 and in the launchers' check; a damaged stock file padded still fails the check; a 57-slot file
//       pads the same way;
//   (g) the count follows the file (src\logo_slots.h CountFor): the file's count always, the switch's 100 only with mem_unbound on;
//       FileSlotsOf / ScanUserRoot read a file's block headers (20, 100, a bad sum, no file, the largest of two profiles);
//   (h) static: every hook once, each replacing hook runs the game's original at 20, the include once right after logo_slots.h, Install
//       called in OnPostSetup, the boot compare's registers and the holder's one formula.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "launcher/logo_write.h"
#include "logo_slots.h"
#include "logo_slots_file_core.h"

int32_t wwe2k14_logo_slots = 20;   // the cvars logo_slots.h declares (the stub's REXCVAR_DECLARE is an extern)
bool wwe2k14_mem_unbound = true;

namespace lf = wwe2k14::logo_slots_file;
namespace ls = wwe2k14::logo_slots;

// A logo file of `full` inflated bytes as 4 "ZLIB" block headers, each followed by `packed` filler bytes.
static void WriteBlocks(const std::filesystem::path& p, uint64_t full, uint32_t packed) {
  std::filesystem::create_directories(p.parent_path());
  std::ofstream f(p, std::ios::binary);
  for (int k = 0; k < 4; ++k) {
    const uint32_t q = uint32_t(full / 4);
    const unsigned char h[16] = {'Z', 'L', 'I', 'B', 0x12, 0x30, 0, 0, uint8_t(packed), uint8_t(packed >> 8), uint8_t(packed >> 16),
                                 uint8_t(packed >> 24), uint8_t(q), uint8_t(q >> 8), uint8_t(q >> 16), uint8_t(q >> 24)};
    f.write(reinterpret_cast<const char*>(h), 16);
    f << std::string(packed, 'x');
  }
}

static int g_fail = 0;
static void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++g_fail;
}

static uint32_t g_seed = 12345;
static uint8_t Rnd() {
  g_seed = g_seed * 1664525u + 1013904223u;
  return uint8_t(g_seed >> 24);
}
static void Scribble(uint8_t* s) {  // a used slot with random contents (the stored sum is not set)
  for (uint32_t o = 0; o < lf::kSlotBytes; ++o) s[o] = Rnd();
  lf::Put32(s, 1);
}
static bool IsFresh(const uint8_t* s) {
  std::vector<uint8_t> f(lf::kSlotBytes);
  lf::FreshSlot(f.data());
  return std::memcmp(s, f.data(), lf::kSlotBytes) == 0;
}
static std::string ReadText(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  std::string s = ss.str();
  std::erase(s, '\r');  // a CRLF checkout (core.autocrlf) reads as LF: the multi-line needles below are written with \n
  return s;
}
// A source file as text with LF line ends (a checkout with core.autocrlf has CRLF; the static checks below match LF).
static std::string ReadSource(const std::string& p) {
  std::string s = ReadText(p), out;
  out.reserve(s.size());
  for (const char c : s)
    if (c != '\r') out.push_back(c);
  return out;
}
static int Count(const std::string& hay, const std::string& needle) {
  int c = 0;
  for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1)) ++c;
  return c;
}

int main(int argc, char** argv) {
  const lf::Date when{2026, 12, 2, 19, 45, 30, 4};

  // (a)
  {
    bool same = true;
    std::vector<uint8_t> s(lf::kSlotBytes);
    for (int k = 0; k < 4; ++k) {
      Scribble(s.data());
      same = same && lf::SlotSum(s.data()) == launcher::LogoSlotSum(s.data());
    }
    Check(same, "(a) SlotSum equals the launchers' LogoSlotSum on 4 random slots");
  }

  // (b) + (c) at 20
  std::vector<uint8_t> b20(lf::BlobBytes(20));
  {
    std::vector<uint8_t> model(lf::BlobBytes(20), 0);  // sub_833D0978: clear, words 0x02A78E9A / 7; per slot sub_827D9FF8(slot+8), word 7
    lf::Put32(model.data(), 0x02A78E9A);
    lf::Put32(model.data() + 4, 7);
    for (uint32_t i = 0; i < 20; ++i) {
      uint8_t* rec = model.data() + 8 + i * 0x50468 + 8;
      std::memset(rec, 0, 56);
      rec[40] = 1;
      lf::Put32(rec, 7);
    }
    lf::NewBlob(b20.data(), 20);
    Check(b20 == model, "(c) NewBlob(20) is the game's new-file init byte for byte");
    Scribble(b20.data() + lf::SlotOffset(3));
    Scribble(b20.data() + lf::SlotOffset(17));
    std::vector<uint8_t> dirty(4 * 20, 0);
    lf::Put32(dirty.data() + 4 * 3, 1);
    lf::Put32(dirty.data() + 4 * 17, 1);
    const uint32_t t = lf::SumSlots(b20.data(), 20, dirty.data(), true, when);
    Check(t == launcher::LogoTotal(b20) && lf::Be32(b20.data() + 0x645828) == t,
          "(b) SumSlots(20) stores the launchers' trailing word at +0x645828");
    Check(lf::CheckBlob(b20.data(), 20) && launcher::CheckLogoBlob(b20, {3, 17}).empty(), "(b) the 20-slot file passes both checks");
    std::vector<uint8_t> twin = b20;
    twin[lf::SlotOffset(9) + 0x1000] ^= 1;
    Check(!lf::CheckBlob(twin.data(), 20) && !launcher::CheckLogoBlob(twin, {}).empty(), "(b) a one-byte twin in a free slot fails both");
  }

  // (c) at 100, (d), (e)
  {
    std::vector<uint8_t> b(lf::BlobBytes(100), 0xCD);
    lf::NewBlob(b.data(), 100);
    bool fresh = lf::Be32(b.data()) == lf::kMagic && lf::Be32(b.data() + 4) == lf::kVersion && lf::Be32(b.data() + lf::TrailerOffset(100)) == 0;
    for (uint32_t i = 0; i < 100; ++i) fresh = fresh && IsFresh(b.data() + lf::SlotOffset(i));
    Check(fresh, "(c) NewBlob(100): the header, 100 fresh slots, the rest cleared");
    Scribble(b.data() + lf::SlotOffset(2));
    Scribble(b.data() + lf::SlotOffset(64));
    Scribble(b.data() + lf::SlotOffset(99));
    const uint32_t old64 = lf::Be32(b.data() + lf::SlotOffset(64) + lf::kSumAt);
    std::vector<uint8_t> dirty(4 * 100, 0);
    lf::Put32(dirty.data() + 4 * 2, 1);
    lf::Put32(dirty.data() + 4 * 99, 1);
    const uint32_t t = lf::SumSlots(b.data(), 100, dirty.data(), true, when);
    const uint8_t* s99 = b.data() + lf::SlotOffset(99);
    Check(lf::Be16(s99 + lf::kDateAt) == 2026 && s99[lf::kDateAt + 2] == 12 && s99[lf::kDateAt + 7] == 4 &&
              lf::Be32(s99 + lf::kSumAt) == lf::SlotSum(s99),
          "(d) a changed slot (100) is dated and its sum stored");
    Check(lf::Be32(b.data() + lf::SlotOffset(64) + lf::kSumAt) == old64, "(d) an unchanged slot (65) keeps its stored sum");
    Check(lf::Be32(b.data() + lf::TrailerOffset(100)) == t && lf::CheckBlob(b.data(), 100), "(d) the trailing word at the 100-slot end; the check passes");
    const uint32_t t2 = lf::SumSlots(b.data(), 100, nullptr, false, {});
    Check(t2 == t, "(d) without write nothing is stored and the total is the same");
    lf::StoreAllSums(b.data(), 100);
    Check(launcher::LogoSlotCount(b.size()) == 100 && launcher::CheckLogoBlob(b, {2, 64, 99}).empty(),
          "(e) StoreAllSums(100): every stored sum, the launchers' check passes over 100 slots");
  }

  // (f2) the pad's added slots marked changed in the Paint Tool's holder, so the game's next save dates and sums them (run 7427 finding)
  {
    std::vector<uint8_t> stock = b20;  // a game-made stock file: every slot's sum stored (its fresh path marks all 20)
    lf::StoreAllSums(stock.data(), 20);
    const uint32_t holder_bytes = ls::HolderDirty(100) + 4 * 100;
    std::vector<uint8_t> holder(holder_bytes, 0xCD);
    std::memset(holder.data() + ls::HolderDirty(100), 0, 4 * 100);  // the holder's build clears its dirty words
    std::memcpy(holder.data(), stock.data(), stock.size());
    lf::PadFile(holder.data(), 20, 100);
    lf::PadRecords rec;
    rec.Note(0x40001000, 20);
    const uint32_t m = rec.Take(0x40001000);
    Check(m == 20 && rec.Take(0x40001000) == 0, "(f2) the pad record is taken once, with the file's slot count");
    rec.Note(0x40002000, 20);
    rec.Forget(0x40002000);
    Check(rec.Take(0x40002000) == 0 && rec.Take(0) == 0, "(f2) a new read into the buffer forgets its old record; address 0 is never a record");
    std::vector<uint8_t> twin = holder;
    lf::MarkAdded(holder.data() + ls::HolderDirty(100), m, 100);
    bool marks = true;
    for (uint32_t i = 0; i < 100; ++i) marks = marks && lf::Be32(holder.data() + ls::HolderDirty(100) + 4 * i) == (i < 20 ? 0u : 1u);
    Check(marks, "(f2) after a pad, slots 21..100 are marked changed in the holder's dirty words, slots 1..20 untouched");
    lf::SumSlots(holder.data(), 100, holder.data() + ls::HolderDirty(100), true, when);
    std::vector<uint8_t> saved(holder.begin(), holder.begin() + lf::BlobBytes(100));
    std::vector<int> all;
    for (int i = 0; i < 100; ++i) all.push_back(i);
    const uint8_t* s99 = saved.data() + lf::SlotOffset(99);
    Check(launcher::CheckLogoBlob(saved, all).empty() && lf::Be16(s99 + lf::kDateAt) == 2026,
          "(f2) the next save dates and sums every added slot: the launchers' check passes over all 100 stored sums");
    lf::SumSlots(twin.data(), 100, twin.data() + ls::HolderDirty(100), true, when);
    std::vector<uint8_t> twin_saved(twin.begin(), twin.begin() + lf::BlobBytes(100));
    Check(!launcher::CheckLogoBlob(twin_saved, all).empty(), "(f2) twin: without the marks the added slots keep no stored sum (the finding)");
  }

  // (f) a stock file in a 100-slot buffer
  {
    std::vector<uint8_t> buf(lf::BlobBytes(100), 0xCD);
    std::memcpy(buf.data(), b20.data(), b20.size());
    Check(lf::Be32(buf.data() + lf::SlotOffset(20)) != 0, "(f) before the pad slot 21's used word holds the old trailer");
    Check(lf::PadFile(buf.data(), 20, 100), "(f) padded: the old file passed its own check");
    bool kept = std::memcmp(buf.data(), b20.data(), lf::TrailerOffset(20)) == 0;
    for (uint32_t i = 20; i < 100; ++i) kept = kept && IsFresh(buf.data() + lf::SlotOffset(i));
    Check(kept && lf::Be32(buf.data() + lf::SlotOffset(20)) == 0, "(f) its header and 20 slots kept byte for byte, slot 21's used word 0, slots 21..100 fresh");
    Check(lf::CheckBlob(buf.data(), 100) && launcher::CheckLogoBlob(buf, {3, 17}).empty(), "(f) the padded blob passes at 100 and in the launchers' check");

    std::vector<uint8_t> bad(lf::BlobBytes(100), 0);
    std::memcpy(bad.data(), b20.data(), b20.size());
    bad[lf::SlotOffset(3) + 0x100] ^= 1;
    Check(!lf::PadFile(bad.data(), 20, 100) && !lf::CheckBlob(bad.data(), 100), "(f) a damaged stock file padded still fails the check");

    std::vector<uint8_t> f57(lf::BlobBytes(100), 0xCD);
    lf::NewBlob(f57.data(), 57);
    Scribble(f57.data() + lf::SlotOffset(40));
    lf::StoreAllSums(f57.data(), 57);
    Check(lf::PadFile(f57.data(), 57, 100) && lf::CheckBlob(f57.data(), 100) && IsFresh(f57.data() + lf::SlotOffset(57)),
          "(f) a 57-slot file pads to 100 the same way");
  }

  // (g) the count follows the file
  {
    Check(ls::CountFor(20, true, 0) == 20 && ls::CountFor(20, false, 20) == 20 && ls::CountFor(100, true, 0) == 100 &&
              ls::CountFor(100, true, 20) == 100,
          "(g) no file or a 20-slot file: the switch decides (20 / 100 with mem_unbound on)");
    Check(ls::CountFor(100, false, 0) == 20 && ls::CountFor(100, false, 20) == 20, "(g) the switch's 100 needs mem_unbound on");
    Check(ls::CountFor(20, true, 100) == 100 && ls::CountFor(20, false, 100) == 100 && ls::CountFor(100, false, 100) == 100 &&
              ls::CountFor(20, false, 57) == 100 && ls::CountFor(7, false, 100) == 100,
          "(g) a file above 20 slots always gives 100, the switch and mem_unbound whatever they are");
    Check(ls::SlotsOfBytes(ls::BlobBytes(20)) == 20 && ls::SlotsOfBytes(ls::BlobBytes(100)) == 100 && ls::SlotsOfBytes(ls::BlobBytes(57)) == 57 &&
              ls::SlotsOfBytes(ls::BlobBytes(101)) == 0 && ls::SlotsOfBytes(ls::BlobBytes(20) + 4) == 0 && ls::SlotsOfBytes(0) == 0,
          "(g) SlotsOfBytes: 20, 57, 100 slots; 101 slots, a stray word and nothing are 0");
    Check(ls::HolderDirty(20) == 0x695C94 && ls::HolderDirty(100) == ls::BlobBytes(100) + ls::kSlotBytes, "(g) the holder's changed words: one formula");
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "logo_slots_file_test_root";
    std::error_code ec;
    fs::remove_all(root, ec);
    const auto logo = [&](const char* profile) { return root / profile / "545408B2" / "00000001" / "00PaintTool.pt" / "SaveData.Dat"; };
    const ls::FileSlots none = ls::ScanUserRoot(root);
    WriteBlocks(logo("E000000000000001"), ls::BlobBytes(20), 33);
    const ls::FileSlots one = ls::FileSlotsOf(logo("E000000000000001"));
    WriteBlocks(logo("E000000000000002"), ls::BlobBytes(100), 7);
    const ls::FileSlots two = ls::ScanUserRoot(root);
    WriteBlocks(logo("E000000000000003"), ls::BlobBytes(101), 5);
    const ls::FileSlots three = ls::ScanUserRoot(root);
    const auto read = [](const fs::path& p) { return ReadText(p.string()); };
    const std::vector<fs::path> made = ls::BackupSmallLogoFiles(root, 100, "20261202_203000");
    const fs::path dir = ls::LogoBackupDir(root);
    const fs::path want1 = dir / "E000000000000001_00PaintTool_before100_20261202_203000.Dat";
    const fs::path want3 = dir / "E000000000000003_00PaintTool_before100_20261202_203000.Dat";
    const bool made_ok = made.size() == 2 && fs::exists(want1) && fs::exists(want3) &&
                         read(want1) == read(logo("E000000000000001")) && read(want3) == read(logo("E000000000000003")) &&
                         !fs::exists(dir / "E000000000000002_00PaintTool_before100_20261202_203000.Dat");
    const std::string first = read(want1);
    const std::vector<fs::path> again = ls::BackupSmallLogoFiles(root, 100, "20261202_203000");
    const bool again_ok = again.size() == 2 && fs::exists(dir / "E000000000000001_00PaintTool_before100_20261202_203000_2.Dat") &&
                          read(want1) == first;
    const bool none_at_20 = ls::BackupSmallLogoFiles(root, 20, "x").size() == 1;  // only the bad file; the 20- and 100-slot files are not smaller
    const ls::FileSlots after = ls::ScanUserRoot(root);
    fs::remove_all(root, ec);
    Check(none.missing && none.slots == 0 && !none.bad, "(g) no profile folder: no file");
    Check(!one.missing && one.slots == 20 && !one.bad, "(g) a stock file's 4 block headers name 20 slots");
    Check(!two.missing && two.slots == 100 && !two.bad, "(g) two profiles (20 and 100): the largest, 100");
    Check(three.slots == 100 && three.bad, "(g) a third profile whose blocks sum to 101 slots: bad (its boot read bounded), the count stays 100");
    Check(made_ok, "(g) the backup before a 100-slot write: the 20-slot and the bad file copied byte for byte to logo_backups, the 100-slot file not");
    Check(again_ok, "(g) a second backup with the same stamp never overwrites the first (_2)");
    Check(none_at_20, "(g) at 20 slots only the bad file is smaller-or-bad: one copy");
    Check(after.slots == 100 && after.bad, "(g) the logo_backups folder is not taken for a profile");
  }

  // (h) static
  if (argc > 1) {
    const std::string root = argv[1];
    // S115 SPLIT: the hooks live in src/logo_slots_file.hooks.cpp (tools/compile/hook_units.py); the module's text is the header + its part
    const std::string h = ReadSource(root + "/src/logo_slots_file.h") + ReadSource(root + "/src/logo_slots_file.hooks.cpp");
    const std::string app = ReadSource(root + "/CMakeLists.txt") + ReadSource(root + "/src/app/app_post_setup.cpp");  // S115 S3: the unit list + the App's OnPostSetup
    bool once = !h.empty();
    for (const char* f : {"sub_833D0978", "sub_833D0D10", "sub_833D11A0", "sub_8341A528", "sub_8290CF00", "sub_8291C120",
                          "sub_829635E0", "sub_8291D480", "sub_8291D590", "sub_8291D610", "sub_8291A820", "sub_829034F0"})
      once = once && Count(h, std::string("REX_HOOK_RAW(") + f + ")") == 1 && Count(h, std::string("__imp__") + f + "(ctx, base)") >= 1;
    Check(once, "(h) each of the 12 hooks once, each calling the game's original");
    Check(Count(h, "REX_HOOK_RAW(sub_8294E360)") == 0 && Count(h, "REX_HOOK_RAW(sub_82903850)") == 0,
          "(h) sub_8294E360 (family C's) and sub_82903850 (its compare: the mid-asm hook at 0x829038B4) are not hooked here");
    bool passes = true;
    for (const char* f : {"sub_833D0978", "sub_833D0D10", "sub_833D11A0", "sub_8341A528", "sub_8290CF00", "sub_8291A820"})
      passes = passes && Count(h, std::string("kConsoleSlots) return __imp__") + f + "(ctx, base);") == 1;
    passes = passes && Count(h, "if (!lf::BootReadOurs()) return __imp__sub_829034F0(ctx, base);") == 1 &&
             Count(h, "return logo_slots::Count() > logo_slots::kConsoleSlots || logo_slots::g_bad_file.load();") == 1;
    Check(passes, "(h) each replacing hook runs the game's original when the count is 20 (the boot reader: and no bad file on disk)");
    const std::string toml = ReadSource(root + "/config/logo_slots_file_hooks.toml"), manifest = ReadSource(root + "/wwe2k14_manifest.toml");
    Check(Count(toml, "address = 0x829038B4\nname = \"wwe2k14_logo_boot_trailer\"\nregisters = [\"r21\"]") == 1 &&
              Count(manifest, "\"config/logo_slots_file_hooks.toml\"") == 1 &&
              Count(h, "void wwe2k14_logo_boot_trailer(PPCRegister& r21) { r21.u64 = wwe2k14::logo_slots::TrailerOffset(wwe2k14::logo_slots::Count()); }") == 1,
          "(h) the boot check's r21 (0x829038B4) is the run's trailer offset: the toml, its include, the body");
    Check(Count(h, "ctx.lr") == 0 && Count(h, "ctx.r18") == 0 && Count(h, "ctx.r21") == 0, "(h) no hook keys on a return address or writes a caller's register");
    Check(Count(h, "holder + wwe2k14::logo_slots::HolderDirty(n)") == 1, "(h) the sums read the changed words at logo_slots::HolderDirty(n)");
    Check(Count(h, "if (good && m != 0) lf::MarkAdded(lf::At(base, blob + wwe2k14::logo_slots::HolderDirty(n)), m, n);") == 1 &&
              Count(h, "Reads().pads.Note(Ld(base, task + kTaskDest), m);") == 1 && Count(h, "Reads().pads.Forget(Ld(base, task + kTaskDest));") == 1,
          "(h) the read task records a pad, forgets it at the next read into the buffer, and the Paint Tool's check marks the added slots");
    Check(Count(h, "wwe2k14::logo_slots_file::BackupBeforeGrownWrite(ctx.r8.u32, wwe2k14::logo_slots::Count());\n  __imp__sub_8291D480(ctx, base);") == 1 &&
              Count(h, "wwe2k14::logo_slots_file::BackupBeforeGrownWrite(ctx.r6.u32, wwe2k14::logo_slots::Count());\n  __imp__sub_8291D590(ctx, base);") == 1 &&
              Count(h, "Root() = user_data_root;") == 1 && Count(h, "g_backup_done.exchange(true)") == 1,
          "(h) the backup runs once a run, before the save manager's create / write request of a grown logo file");
    const std::string cvars = ReadSource(root + "/src/cvars/cvars_5.cpp");
    Check(Count(cvars, "REXCVAR_DEFINE_INT32(wwe2k14_logo_slots, 100,") == 1, "(h) the switch defaults to 100 (Jarrod, 2026-12-02)");
    Check(Count(app, "src/logo_slots_file.hooks.cpp") == 1, "(h) its part (src/logo_slots_file.hooks.cpp) is a unit of the game (S115 S3)");
    const size_t post = app.find("void Wwe2k14App::OnPostSetup() {"), inst = app.find("wwe2k14::logo_slots_file::Install(user_data_root());");
    Check(post != std::string::npos && inst != std::string::npos && inst > post && Count(app, "logo_slots_file::Install(") == 1,
          "(h) Install is called once, in OnPostSetup (before the module launches)");
  }

  std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "PASSED", g_fail);
  return g_fail ? 1 : 0;
}
