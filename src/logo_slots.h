// wwe2k14 - S113 LOGOSLOTS (docs\research\s113\LOGOSLOTS.md; Jarrod 2026-12-02: "see if you can remove the logo limit entirely. If not,
// 100 slots"). The ONE count every game-side logo-slot family reads: the Create-a-Logo save holds 20 slots on the console; the game fixes
// that count in ~45 functions and in fixed 20-entry tables inside objects sized when a mode starts (LOGOSLOTS section 1), so the count is
// fixed per run, never grown while a mode runs. Families A (the file + save manager), B (the Paint Tool + grid), C (the picker), D (Create
// a Superstar), E (the other loaders) each take the count from Count() below; one family at 100 with another at 20 corrupts memory.
//
// The count FOLLOWS THE FILE (S113 LOGOSLOTS-A review, the main session's rule): the game never reads a file bigger than its buffer, and the
// boot check's reader (sub_829034F0) inflates each block to the size its header names with no bound, so a 100-slot file read into a 20-slot
// buffer writes 32.9 MB into 6.5 MB. Count() = 100 when any profile's logo file on disk holds more than 20 slots (Install reads the files'
// block headers before the game starts: FileSlotsOf), or when the switch asks for 100 AND --wwe2k14_mem_unbound is on (family D's review: at
// 100 the logo objects need +26 MB in heap 54 and +5.3 MB in heap 45, which only the elastic heaps of mem_unbound give); else 20. The
// switch defaults to 100 (Jarrod, 2026-12-02 20:3x: "I think the issue of going from 100 down to 20 warrants making 100 simply the default.
// It's a proper improvement for the players"); 20 is for tests. The file's own count always applies, mem_unbound or not. A file of 21..99
// slots (only a hand edit makes one: our launchers write 20 or 100) runs at 100. Before the game first writes a smaller file grown, the
// game itself copies it (BackupSmallLogoFiles: <user data root>\logo_backups\, once per run, never over an earlier copy), so an exe started
// without the launcher is protected too. An OLDER build (no file-aware count) booting on a grown file still overflows: that copy or the
// launcher's backup is the way back. Our launchers read the count from the FILE's size (src\launcher\logo_save_core.h LogoSlotCount).
// Pure apart from the two cvars, so tools\tests\logo_slots_file_test.cpp proves the rule (CountFor, FileSlotsOf, the backup) on the host.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <rex/cvar.h>

REXCVAR_DECLARE(int32_t, wwe2k14_logo_slots);
REXCVAR_DECLARE(bool, wwe2k14_mem_unbound);

namespace wwe2k14::logo_slots {

inline constexpr uint32_t kConsoleSlots = 20;
inline constexpr uint32_t kMaxSlots = 100;
inline constexpr uint32_t kSlotBytes = 0x50468;    // one slot (sub_833D0CD0's stride)
inline constexpr uint32_t kHeaderBytes = 8;        // magic 0x02A78E9A, 7
inline constexpr uint32_t kPerPage = 10;           // the grid and the pickers show 10 a page

inline constexpr uint32_t BlobBytes(uint32_t n) { return kHeaderBytes + n * kSlotBytes + 4; }  // + the trailer word
inline constexpr uint32_t TrailerOffset(uint32_t n) { return kHeaderBytes + n * kSlotBytes; }
inline constexpr uint32_t Pages(uint32_t n) { return (n + kPerPage - 1) / kPerPage; }
// The Paint Tool's blob holder (sub_833B0650): the blob (n slots), one working slot, then one "changed" word per slot. The one formula for
// family A (sub_833D0D10 reads the words here) and family B (lays the holder out).
inline constexpr uint32_t HolderDirty(uint32_t n) { return BlobBytes(n) + kSlotBytes; }

static_assert(BlobBytes(kConsoleSlots) == 0x64582C, "the console blob (sub_833D0978)");
static_assert(TrailerOffset(kConsoleSlots) == 0x645828, "the console trailer (sub_833D0D10)");
static_assert(HolderDirty(kConsoleSlots) == 0x695C94, "the console dirty words (sub_833D0D10 +0x2C)");

// The slot count of an inflated blob of `bytes`: N when bytes = BlobBytes(N), 20 <= N <= 100; else 0.
inline constexpr uint32_t SlotsOfBytes(uint64_t bytes) {
  if (bytes < BlobBytes(kConsoleSlots) || bytes > BlobBytes(kMaxSlots)) return 0;
  return (bytes - kHeaderBytes - 4) % kSlotBytes == 0 ? uint32_t((bytes - kHeaderBytes - 4) / kSlotBytes) : 0;
}

// What a logo file's "ZLIB" blocks name (16-byte header: "ZLIB", 4 bytes, LE packed size, LE full size; then the packed bytes): the sum of
// their full sizes as a slot count. missing = no file; bad = a file whose blocks do not sum to 20..100 whole slots (read bounded).
struct FileSlots {
  bool missing = true, bad = false;
  uint32_t slots = 0;
};
inline FileSlots FileSlotsOf(const std::filesystem::path& file) {
  FileSlots r;
  std::ifstream f(file, std::ios::binary);
  if (!f) return r;
  r.missing = false;
  uint64_t full = 0;
  unsigned char h[16];
  while (f.read(reinterpret_cast<char*>(h), 16) && h[0] == 'Z' && h[1] == 'L' && h[2] == 'I' && h[3] == 'B') {
    const uint32_t packed = uint32_t(h[8]) | uint32_t(h[9]) << 8 | uint32_t(h[10]) << 16 | uint32_t(h[11]) << 24;
    full += uint32_t(h[12]) | uint32_t(h[13]) << 8 | uint32_t(h[14]) << 16 | uint32_t(h[15]) << 24;
    f.seekg(packed, std::ios::cur);
  }
  r.slots = SlotsOfBytes(full);
  r.bad = r.slots == 0;
  return r;
}
// Every profile's logo file under the game's user data folder (<root>\<profile>\545408B2\00000001\00PaintTool.pt\SaveData.Dat): the
// largest count, and whether any file is bad.
inline FileSlots ScanUserRoot(const std::filesystem::path& root) {
  FileSlots all;
  std::error_code ec;
  for (const auto& e : std::filesystem::directory_iterator(root, ec)) {
    if (!e.is_directory(ec)) continue;
    const FileSlots f = FileSlotsOf(e.path() / "545408B2" / "00000001" / "00PaintTool.pt" / "SaveData.Dat");
    if (f.missing) continue;
    all.missing = false;
    all.bad = all.bad || f.bad;
    if (f.slots > all.slots) all.slots = f.slots;
  }
  return all;
}

// The rule (the header comment): the file's count always applies; the switch's 100 only with mem_unbound on. 20 or 100.
inline constexpr uint32_t CountFor(int32_t sw, bool mem_unbound, uint32_t file_slots) {
  return file_slots > kConsoleSlots || (sw == int32_t(kMaxSlots) && mem_unbound) ? kMaxSlots : kConsoleSlots;
}

// The game's own backup before a logo file is first written grown (Jarrod, 2026-12-02: the GAME backs a 20-slot file up once): every
// profile's logo file on disk holding fewer than n slots (or a bad one) is copied byte for byte, as it is on disk, to
// <root>\logo_backups\<profile>_00PaintTool_before<n>_<stamp>.Dat (_2, _3 ... when that name exists: never over an earlier copy). The
// user data root is where the game already writes beside its saves (keybinds.toml, superstars\); the profile folders' content packages
// are left alone. Returns the copies made.
inline std::filesystem::path LogoBackupDir(const std::filesystem::path& root) { return root / "logo_backups"; }
inline std::vector<std::filesystem::path> BackupSmallLogoFiles(const std::filesystem::path& root, uint32_t n, const std::string& stamp) {
  namespace fs = std::filesystem;
  std::vector<fs::path> made;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(root, ec)) {
    if (!e.is_directory(ec) || e.path() == LogoBackupDir(root)) continue;
    const fs::path file = e.path() / "545408B2" / "00000001" / "00PaintTool.pt" / "SaveData.Dat";
    const FileSlots f = FileSlotsOf(file);
    if (f.missing || (!f.bad && f.slots >= n)) continue;
    const fs::path dir = LogoBackupDir(root);
    fs::create_directories(dir, ec);
    const std::string stem = e.path().filename().string() + "_00PaintTool_before" + std::to_string(n) + "_" + stamp;
    fs::path to = dir / (stem + ".Dat");
    for (int k = 2; fs::exists(to, ec); ++k) to = dir / (stem + "_" + std::to_string(k) + ".Dat");
    std::error_code cec;
    if (fs::copy_file(file, to, fs::copy_options::none, cec)) made.push_back(to);
  }
  return made;
}

// What src\logo_slots_file.h Install found on disk (set in OnPostSetup, before the game's module starts; Count() is first read by a hook).
inline std::atomic<uint32_t> g_file_slots{0};
inline std::atomic<bool> g_bad_file{false};

// The run's slot count: 20 or 100, decided once at the first use (a later change of the switch or the file is ignored for the run).
inline uint32_t Count() {
  static const uint32_t n =
      CountFor(REXCVAR_GET(wwe2k14_logo_slots), REXCVAR_GET(wwe2k14_mem_unbound), g_file_slots.load(std::memory_order_acquire));
  return n;
}

}  // namespace wwe2k14::logo_slots
