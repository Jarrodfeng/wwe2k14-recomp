// S112 SIGNKEYS: host unit of src\sign_store_core.h (docs\research\s112\SIGNKEYS.md). No game; files only in a fresh temp folder (removed at the end).
//   sign_store_unit.exe     every check must PASS (exit 0). Built and run (with its planted twins) by tools\seats\sign_store_selftest.py.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <system_error>

#include "sign_store_core.h"

namespace ss = wwe2k14::sign_store;
namespace fs = std::filesystem;

static int g_checks = 0, g_fail = 0;
static void Check(bool ok, const char* what) {
  ++g_checks;
  if (!ok) ++g_fail, std::printf("FAIL %s\n", what);
}

// A picture as the game holds it: "DDS " then a byte pattern of its own.
static ss::Picture Pic(uint8_t tag) {
  ss::Picture p{};
  p[0] = 'D', p[1] = 'D', p[2] = 'S', p[3] = ' ';
  for (size_t i = 4; i < p.size(); ++i) p[i] = uint8_t(tag + i);
  return p;
}
static bool Same(const uint8_t* a, const ss::Picture& b) { return std::memcmp(a, b.data(), b.size()) == 0; }
static void WriteText(const fs::path& p, const std::string& t) {
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  f << t;
}
static std::string ReadText(const fs::path& p) {
  std::string s;
  wwe2k14::seat_card::detail::ReadAll(p, s);
  return s;
}

static void TestPath(const fs::path& root) {
  Check(ss::SignPath(root, "0A1B2C3D") == root / "superstars" / "signs" / "0A1B2C3D.bin", "a key's store is <root>\\superstars\\signs\\<KEY>.bin");
  Check(ss::SignPath(root, "0a1b2c3d").empty(), "a key that is not 8 upper-case hex digits has no store");
  Check(ss::SignPath(root, "..\\..\\x").empty(), "a key with a path in it has no store");
  Check(ss::SignPath(fs::path(), "0A1B2C3D").empty(), "no user data root: no store");
  Check(ss::WrittenPath(root) == root / "superstars" / "signs" / "written.txt", "the written seats are <root>\\superstars\\signs\\written.txt");
}

static void TestStore(const fs::path& root) {
  const std::string a = "AAAA0001", b = "BBBB0002";
  ss::Picture out{};
  out.fill(0x5A);
  Check(!ss::Stored(root, a, 0, out.data()), "nothing stored: no picture of his");
  Check(out[0] == 0x5A && out[100] == 0x5A, "nothing stored: the buffer is not touched by Stored");

  const ss::Picture a0 = Pic(1), a1 = Pic(2), a2 = Pic(3), a3 = Pic(4);
  std::string why;
  Check(ss::Store(root, a, {a0.data(), a1.data(), a2.data(), a3.data()}, why), "a Threads write is stored under its key");
  Check(fs::file_size(ss::SignPath(root, a)) == ss::kFileBytes, "the store file is 8 + 4 + 4 x 2176 bytes");
  Check(ss::Stored(root, a, 2, out.data()) && Same(out.data(), a2), "picture 2 is laid from the key's store");

  // two gap-seat imports (the game maps both to one block): each keeps his own
  const ss::Picture b0 = Pic(11), b1 = Pic(12), b2 = Pic(13), b3 = Pic(14);
  Check(ss::Store(root, b, {b0.data(), b1.data(), b2.data(), b3.data()}, why), "a second key's write is stored");
  Check(ss::Stored(root, a, 0, out.data()) && Same(out.data(), a0), "the first key keeps his own picture 0 after the second key's write");
  Check(ss::Stored(root, b, 0, out.data()) && Same(out.data(), b0), "the second key reads his own picture 0");

  // a write that copied no buffer for a picture (the game skips a null buffer) keeps what was stored for it
  const ss::Picture a1n = Pic(21);
  Check(ss::Store(root, a, {nullptr, a1n.data(), nullptr, nullptr}, why), "a write of one picture is stored");
  Check(ss::Stored(root, a, 1, out.data()) && Same(out.data(), a1n), "the written picture is the new one");
  Check(ss::Stored(root, a, 3, out.data()) && Same(out.data(), a3), "a picture the write did not copy keeps the stored one");
  Check(!ss::Stored(root, a, 4, out.data()), "picture 4 does not exist");

  // a slot never written is not his, whatever its bytes: the caller decides (blank or adopt), never the zero slot as "his picture"
  const std::string c = "CCCC0003";
  const ss::Picture c0 = Pic(31);
  Check(ss::Store(root, c, {c0.data(), nullptr, nullptr, nullptr}, why), "a first write of picture 0 only");
  out.fill(0x77);
  Check(!ss::Stored(root, c, 1, out.data()) && out[0] == 0x77, "a slot never written is not his (Stored says no, the buffer untouched)");
  Check(ss::Stored(root, c, 0, out.data()) && Same(out.data(), c0), "the written slot is his");

  // a picture the game holds that is NOT a DDS (a zero block from a never-authored seat, written back by the page) is still his, byte for byte
  const std::string z = "DDDD0004";
  ss::Picture zero{};
  Check(ss::Store(root, z, {zero.data(), zero.data(), zero.data(), zero.data()}, why), "a write of four empty pictures is stored");
  out.fill(0x33);
  Check(ss::Stored(root, z, 2, out.data()) && Same(out.data(), zero), "his own empty picture is laid as he wrote it (zero), not the seat's block");
}

static void TestAdopt(const fs::path& root) {
  const std::string d = "EEEE0005";
  const ss::Picture blk = Pic(51), other = Pic(52), threads = Pic(53);
  std::string why;
  ss::Picture out{};
  Check(ss::Adopt(root, d, 1, blk.data(), why), "his seat's block is adopted as his picture 1");
  Check(ss::Stored(root, d, 1, out.data()) && Same(out.data(), blk), "the adopted picture is his from then on");
  Check(!ss::Stored(root, d, 0, out.data()), "adopting picture 1 does not make picture 0 his");
  Check(!ss::Adopt(root, d, 1, other.data(), why), "a slot already his is never adopted again");
  Check(ss::Stored(root, d, 1, out.data()) && Same(out.data(), blk), "the second adoption changed nothing");
  Check(ss::Store(root, d, {nullptr, threads.data(), nullptr, nullptr}, why) && ss::Stored(root, d, 1, out.data()) && Same(out.data(), threads),
        "his Threads write replaces an adopted picture (the store rules)");
  Check(!ss::Adopt(root, d, 4, blk.data(), why), "picture 4 is not adopted");
}

static void TestWritten(const fs::path& root) {
  const fs::path w = ss::WrittenPath(root);
  std::set<int> s;
  Check(ss::ReadWritten(w, s) && s.empty(), "no written.txt: no seat written");
  std::string why;
  Check(ss::MarkWritten(w, 410, why) && ss::MarkWritten(w, 120, why) && ss::MarkWritten(w, 410, why), "seats are marked (twice is once)");
  Check(ss::ReadWritten(w, s) && s == std::set<int>{120, 410}, "written.txt reads back the marked seats");
  Check(ss::MarkWritten(w, 50, why) && ss::ReadWritten(w, s) && s.count(50) == 0, "a CAW id (not a seat) is not recorded");
  WriteText(w, "signs 1\nwritten 410 x\n");
  Check(!ss::ReadWritten(w, s), "a damaged written.txt is refused (the caller takes every seat as written)");
  Check(!ss::MarkWritten(w, 411, why) && ReadText(w) == "signs 1\nwritten 410 x\n", "a damaged written.txt is never overwritten");
  WriteText(w, "signs 1\nwritten 410\nsomething else\n");
  Check(!ss::ReadWritten(w, s), "a written.txt with a line it does not know is refused");
  WriteText(w, "signs 2\nwritten 410\n");
  Check(!ss::ReadWritten(w, s), "another version is refused");
  WriteText(w, "");
  Check(ss::ReadWritten(w, s) && s.empty(), "an empty written.txt: no seat written");
}

static void TestDecide() {
  ss::History h;
  h.owner_is_him = true;
  Check(ss::Decide(true, h) == ss::Source::Stored && ss::Decide(true, ss::History{}) == ss::Source::Stored, "a stored picture always wins");
  Check(ss::Decide(false, h) == ss::Source::Adopt, "his own seat's block (the save names him there), not a gap seat, never written since: adopted");
  h.gap_seat = true;
  Check(ss::Decide(false, h) == ss::Source::Blank, "a gap seat's block (block 335, shared) is never adopted: blank");
  h.gap_seat = false, h.block_written = true;
  Check(ss::Decide(false, h) == ss::Source::Blank, "a block written since this store exists is nobody's history: blank");
  h.block_written = false, h.owner_is_him = false;
  Check(ss::Decide(false, h) == ss::Source::Blank, "a seat the save names another man (or nobody) at: blank, never the previous occupant's sign");
}

static void TestParse() {
  ss::Pictures p;
  ss::Pictures q;
  q.pic[1] = Pic(41), q.have[1] = true;
  const std::string s = ss::Serialise(q);
  Check(s.size() == ss::kFileBytes && ss::Parse(s, p) && p.pic[1] == q.pic[1] && p.have == q.have, "a store file reads back what was written");
  std::string bad = s;
  bad[0] = 'X';
  Check(!ss::Parse(bad, p), "a file without the magic is refused");
  Check(!ss::Parse(s.substr(0, s.size() - 1), p), "a short file is refused");
  bad = s;
  bad[8] = '\x02';
  Check(!ss::Parse(bad, p), "a have byte that is not 0 / 1 is refused");
}

static void TestPlan() {
  ss::Words w;
  w.bufs = {0x40001000, 0x40002000, 0x40003000, 0x40004000};
  w.id = 450;

  // the four-block read (sub_834131F8): picture n lands in buffer n
  w.state = 22, w.write = 0, w.four = 1, w.n = 2;
  ss::Plan p = ss::Before(w);
  Check(p.act == ss::Act::Lay && p.n == 2 && p.buf == 0x40003000 && p.id == 450, "four-block read: picture 2 is laid into buffer 2");
  Check(!ss::Done(p, 22), "a read still waiting for the device (state stays 22) is not laid");
  Check(ss::Done(p, 17) && ss::Done(p, 23), "a read the device answered (17: the next picture, 23: the last) is laid");

  // the single read (sub_834130C8): buffer +32, picture +56
  w.four = 0, w.n = 3;
  p = ss::Before(w);
  Check(p.act == ss::Act::Lay && p.n == 3 && p.buf == 0x40001000, "single read: picture 3 into the one buffer");
  Check(ss::Done(p, 23) && ss::Done(p, 28), "single read: both ends (23, 28) are laid");

  w.bufs[0] = 0;
  Check(ss::Before(w).act == ss::Act::None, "a read with no buffer (the game skips the read) lays nothing");
  w.bufs[0] = 0x40001000;

  // the Threads write (sub_83413318): state 17, all four
  w.state = 17, w.write = 1, w.n = 4, w.copy = 0;
  p = ss::Before(w);
  Check(p.act == ss::Act::Store && p.bufs == w.bufs, "the four-block write is stored with its four buffers");
  Check(ss::Done(p, 18) && !ss::Done(p, 17), "stored only when the call copied (state 18)");
  w.copy = 1;
  Check(ss::Before(w).act == ss::Act::Store, "+56 == 4 is the four-block write whatever +68 holds (the game tests +56 first, +5C0)");

  w.copy = 1, w.n = 0;
  p = ss::Before(w);
  Check(p.act == ss::Act::Mark && p.id == 450 && ss::Done(p, 18), "the id-to-id copy (+68) is not stored but marks the target id's block");
  w.copy = 0, w.n = 1;
  Check(ss::Before(w).act == ss::Act::Mark, "a one-block write (+678) marks the block");
  w.state = 17, w.write = 0, w.n = 0;
  Check(ss::Before(w).act == ss::Act::None, "a read's seek (state 17, +64 == 0) does nothing");
  w.state = 22, w.write = 1;
  Check(ss::Before(w).act == ss::Act::None, "state 22 of a write task does nothing");
}

int main() {
  const fs::path root = fs::temp_directory_path() /
                        ("sign_store_unit_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  std::error_code ec;
  fs::create_directories(root, ec);
  TestPath(root);
  TestStore(root);
  TestAdopt(root);
  TestWritten(root);
  TestDecide();
  TestParse();
  TestPlan();
  fs::remove_all(root, ec);
  std::printf("sign_store_unit: %d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
