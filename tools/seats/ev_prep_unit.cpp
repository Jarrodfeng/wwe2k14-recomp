// S112 SEATSTAMP: host unit for src\seat_ev_prep.h (a resident's EV file kept by its input stamp without reading his pac; built again when any input changed).
// No game files: the "pac" is made-up bytes and the build is a counting stand-in (BuildEvFile of made-up blobs); the unit writes only under argv[1]
// (default out\ev_prep_unit).   ev_prep_unit.exe [work dir]   every check must PASS (exit 0).   Built and run (with its planted twins) by tools\seats\seats_selftest.py.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "seat_ev_prep.h"

namespace fs = std::filesystem;
namespace ep = wwe2k14::seat_ev_prep;
namespace sb = wwe2k14::seat_bind;

static int g_checks = 0, g_fail = 0;
static void Check(bool ok, const std::string& what) {
  ++g_checks;
  if (!ok) {
    ++g_fail;
    std::printf("FAIL  %s\n", what.c_str());
  }
}

static void Spit(const fs::path& p, const std::vector<uint8_t>& b) {
  fs::create_directories(p.parent_path());
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}

static int g_builds = 0;
static uint8_t g_fill = 0x40;
static bool g_build_fails = false;
// the stand-in for SeatEvFile: two blobs of made-up bytes (BuildEvFile does not look inside)
static bool FakeBuild(sb::EvFile& out, std::string& err) {
  ++g_builds;
  if (g_build_fails) return err = "the pac cannot be read", false;
  std::vector<sb::EvIn> in;
  in.push_back({"11", std::vector<uint8_t>(300, g_fill)});
  in.push_back({"6397", std::vector<uint8_t>(700, uint8_t(g_fill + 1))});
  return sb::BuildEvFile(in, out, err);
}

static bool SameRows(const std::vector<sb::EvRow>& a, const std::vector<sb::EvRow>& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (a[i].name != b[i].name || a[i].sector != b[i].sector || a[i].size != b[i].size) return false;
  return true;
}

int main(int argc, char** argv) {
  const fs::path work = argc > 1 ? fs::path(argv[1]) : fs::path("out") / "ev_prep_unit";
  std::error_code ec;
  fs::remove_all(work, ec);
  const fs::path pac = work / "library" / "0000AAA1" / "pac" / "ch" / "ch497.pac";
  const fs::path ev = work / "seatev" / "S397.ev";
  fs::create_directories(ev.parent_path());
  Spit(pac, std::vector<uint8_t>(5000, 0x11));
  const std::string key = "0000AAA1", code = "0123456789abcdef";
  auto prep = [&](const std::string& k, int seat, int bank, const std::string& c) { return ep::PrepEv(pac, ev, k, seat, bank, c, FakeBuild); };

  // 1. the first call builds, writes the file and the stamp beside it
  const ep::Prep a = prep(key, 397, 11, code);
  Check(a.ok && !a.kept_by_input && a.wrote && g_builds == 1, "first call: built and written");
  Check(fs::is_regular_file(fs::path(ev.string() + ".in")), "first call: S397.ev.in is written beside the EV file");
  Check(a.rows.size() == 2 && a.bytes == fs::file_size(ev), "first call: two rows, the size is the file's");
  // 2. nothing changed: kept by the input stamp, the build is not called, the same rows come back
  const ep::Prep b = prep(key, 397, 11, code);
  Check(b.ok && b.kept_by_input && !b.wrote && g_builds == 1, "nothing changed: kept by the input stamp without a build");
  Check(SameRows(a.rows, b.rows) && a.bytes == b.bytes, "nothing changed: the kept rows and size are the built ones");
  // 3. no code id (a build without a clean stamp): always built (the content stamp then keeps the file unwritten)
  ep::Prep c = prep(key, 397, 11, "");
  Check(c.ok && !c.kept_by_input && !c.wrote && g_builds == 2, "no code id: built (the file itself kept by its content stamp)");
  c = prep(key, 397, 11, "");
  Check(c.ok && !c.kept_by_input && g_builds == 3, "no code id again: built again (no stamp is ever kept for an unknown code)");
  // 4. another build of the code: built
  c = prep(key, 397, 11, "fedcba9876543210");
  Check(c.ok && !c.kept_by_input && g_builds == 4, "another code id: built");
  c = prep(key, 397, 11, code);  // (the .in now names the other code's build, so built once more)
  Check(c.ok && !c.kept_by_input && g_builds == 5, "back to the first code id: built (the .in names the last build only)");
  c = prep(key, 397, 11, code);
  Check(c.kept_by_input && g_builds == 5, "settled again: kept");
  // 5. the seat, the bank, the character: each built
  c = prep(key, 398, 11, code);
  Check(c.ok && !c.kept_by_input && c.wrote && g_builds == 6, "another seat: built and written");
  c = prep(key, 398, 12, code);
  Check(c.ok && !c.kept_by_input && c.wrote && g_builds == 7, "another bank: built and written");
  c = prep("0000AAA2", 398, 12, code);
  Check(c.ok && !c.kept_by_input && c.wrote && g_builds == 8, "another character: built and written");
  c = prep("0000AAA2", 398, 12, code);
  Check(c.kept_by_input && g_builds == 8, "settled again: kept");
  // 6. the pac: a new size at the same time, then the same size at a new time: each built
  {
    const auto when = fs::last_write_time(pac);  // (put back after the rewrite: only the size tells the two pacs apart)
    Spit(pac, std::vector<uint8_t>(6000, 0x11));
    fs::last_write_time(pac, when);
  }
  c = prep("0000AAA2", 398, 12, code);
  Check(c.ok && !c.kept_by_input && g_builds == 9, "the pac's size changed (same time): built");
  fs::last_write_time(pac, fs::last_write_time(pac) + std::chrono::seconds(10));
  c = prep("0000AAA2", 398, 12, code);
  Check(c.ok && !c.kept_by_input && g_builds == 10, "the pac's time changed (same size): built");
  g_fill = 0x50;  // (the pac's new bytes: the stand-in builds other blob bytes)
  fs::last_write_time(pac, fs::last_write_time(pac) + std::chrono::seconds(10));
  c = prep("0000AAA2", 398, 12, code);
  Check(c.ok && !c.kept_by_input && c.wrote && g_builds == 11, "the pac rewritten with other bytes: built and the EV file written");
  // 7. the EV file changed under the stamp (a guest's bind wrote the seat's file, a damaged or cut file): built
  {
    sb::EvFile other;
    std::string err;
    std::vector<sb::EvIn> in;
    in.push_back({"11", std::vector<uint8_t>(300, 0x77)});  // (the same sizes: only the content stamp tells the files apart)
    in.push_back({"6397", std::vector<uint8_t>(700, 0x78)});
    sb::BuildEvFile(in, other, err);
    bool w = false;
    wwe2k14::seat_alias::WriteEvIfChanged(ev, other, "0000BBB1", 398, 12, w, err);
  }
  c = prep("0000AAA2", 398, 12, code);
  Check(c.ok && !c.kept_by_input && c.wrote && g_builds == 12 && c.rows.size() == 2, "the EV file is another one of the same size now: built and written again");
  fs::resize_file(ev, fs::file_size(ev) - 0x800);
  c = prep("0000AAA2", 398, 12, code);
  Check(c.ok && !c.kept_by_input && c.wrote && g_builds == 13, "the EV file was cut short: built and written again");
  fs::remove(ev);
  c = prep("0000AAA2", 398, 12, code);
  Check(c.ok && !c.kept_by_input && c.wrote && g_builds == 14 && fs::is_regular_file(ev), "the EV file is gone: built and written again");
  // 8. a damaged stamp file: built
  {
    std::fstream m(fs::path(ev.string() + ".in"), std::ios::in | std::ios::out | std::ios::binary);
    m.seekp(43), m.put(char(0x7F));  // the row count's low byte
  }
  c = prep("0000AAA2", 398, 12, code);
  Check(c.ok && !c.kept_by_input && g_builds == 15, "a damaged S398.ev.in (the row count): built");
  c = prep("0000AAA2", 398, 12, code);
  Check(c.kept_by_input && g_builds == 15, "and the rewritten stamp file keeps it again");
  // 9. a refused build: no file, the reason
  g_build_fails = true;
  c = prep("0000AAA3", 398, 12, code);
  Check(!c.ok && c.err == "the pac cannot be read" && g_builds == 16, "a refused build: not ok, the build's reason");
  g_build_fails = false;
  // 10. a missing pac: no stamp can be made, the build decides (here: the stand-in builds)
  fs::remove(pac);
  c = prep("0000AAA2", 398, 12, code);
  Check(c.ok && !c.kept_by_input && g_builds == 17, "a missing pac: no input stamp, built");

  fs::remove_all(work, ec);
  std::printf("ev_prep_unit: %d check(s), %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
