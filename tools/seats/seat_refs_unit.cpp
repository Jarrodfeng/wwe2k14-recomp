// S112 REFLEAK: host unit of src\seat_refs_core.h (docs\research\s112\REFLEAK.md). No game, no files.
//   seat_refs_unit.exe     every check must PASS (exit 0). Built and run (with its planted twins) by tools\seats\seat_refs_selftest.py.
#include <cstdio>
#include <set>
#include <vector>

#include "seat_refs_core.h"

namespace sr = wwe2k14::seat_refs;
namespace st = wwe2k14::seats;

static int g_checks = 0, g_fail = 0;
static void Check(bool ok, const char* what) {
  ++g_checks;
  if (!ok) ++g_fail, std::printf("FAIL %s\n", what);
}

static std::vector<uint8_t> Row(std::initializer_list<int> allies, std::initializer_list<int> rivals) {
  std::vector<uint8_t> r(204, 0);
  for (size_t k = 0; k < sr::kRefSlots; ++k) st::PutBe16(r.data() + sr::kAllyOff + 2 * k, sr::kNoChar), st::PutBe16(r.data() + sr::kRivalOff + 2 * k, sr::kNoChar);
  size_t k = 0;
  for (int a : allies) st::PutBe16(r.data() + sr::kAllyOff + 2 * k++, uint16_t(a));
  k = 0;
  for (int v : rivals) st::PutBe16(r.data() + sr::kRivalOff + 2 * k++, uint16_t(v));
  r[59] = 0x11, r[80] = 0x22;  // the bytes around the slots must never change
  return r;
}
static int Ally(const std::vector<uint8_t>& r, size_t k) { return st::Be16(r.data() + sr::kAllyOff + 2 * k); }
static int Rival(const std::vector<uint8_t>& r, size_t k) { return st::Be16(r.data() + sr::kRivalOff + 2 * k); }

static void TestClear() {
  std::vector<uint8_t> r = Row({450, 120, 450}, {451, 450});
  const int n = sr::ClearRowRefs(r.data(), 450);
  Check(n == 3, "ClearRowRefs empties every ally and rival slot naming the seat (3)");
  Check(Ally(r, 0) == 512 && Ally(r, 1) == 120 && Ally(r, 2) == 512, "allies: the seat's slots emptied, the others kept");
  Check(Rival(r, 0) == 451 && Rival(r, 1) == 512, "rivals: the seat's slot emptied, the other kept");
  Check(r[59] == 0x11 && r[80] == 0x22, "ClearRowRefs writes only the ten slots");
  Check(sr::ClearRowRefs(r.data(), 499) == 0, "a seat nobody names: nothing emptied");
}

static void TestUniverse() {
  std::vector<uint8_t> e(sr::kCounterStride, 0xAB);
  sr::ResetCounters(e.data());
  bool zero = true;
  for (size_t i = 0; i < 344; ++i) zero = zero && e[i] == 0;
  Check(zero, "the per-title counters (+0 .. +343) are zero");
  Check(st::Be32(e.data() + 344) == 0x3C000000u, "+344 is the new-save word 0x3C000000");
  Check(st::Be32(e.data() + 348) == 0 && e[352] == 0 && e[353] == 0 && e[354] == 14 && e[355] == 0, "+348 .. +355 are the new-save bytes (+354 = 14)");
  Check(st::Be32(e.data() + 356) == 0, "+356 .. +359 are zero");
  std::vector<uint8_t> f(sr::kFriendStride + 2, 0xCD);
  sr::ResetFriends(f.data());
  bool all = true;
  for (size_t k = 0; k < 10; ++k) all = all && st::Be16(f.data() + 2 * k) == 512;
  Check(all, "the ten friend / enemy slots are empty (512)");
  Check(f[20] == 0xCD && f[21] == 0xCD, "ResetFriends writes only its 20 bytes");
}

int main() {
  TestClear();
  TestUniverse();
  std::printf("seat_refs_unit: %d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
