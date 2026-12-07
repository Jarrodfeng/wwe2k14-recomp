// entry: wwe2k14::entrance_preread::GateSize
// Unit test for src/entrance_preread_core.h (S113 ENTPRE) + static checks of the hook in src/entrance_preread.h. Build: clang++ -std=c++20
// -I src tools/tests/entrance_preread_test.cpp (tools\tests\entrance_preread_test.ps1 does it and passes the repo root as argv[1]).
// 0 game runs. The numbers are the listings' (sub_827E47B0, sub_827E48E0; ENTPRE.md "What I read"); the static checks pin the hook's
// shape: one hook of sub_82C35FC0, the switch read before the original, kernel_overrides.h includes it once, the passthrough row exists.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include "entrance_preread_core.h"
namespace ep = wwe2k14::entrance_preread;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static std::string Slurp(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
static int Count(const std::string& s, const std::string& w) {
  int n = 0;
  for (size_t at = s.find(w); at != std::string::npos; at = s.find(w, at + w.size())) ++n;
  return n;
}

int main(int argc, char** argv) {
  // (a) the listing's numbers: the gate's return, the game's size, the manager words from r27 = manager + 300 + 4 i
  CHECK(ep::kGateReturn == 0x827E4A50u);
  CHECK(ep::kGameSize == 0x500000u);
  CHECK(ep::kRowWord - ep::kBufferBack == 276u);   // sub_827E47B0 stores the buffer at manager + 276 + 4 i
  CHECK(ep::kRowWord + ep::kReaderAhead == 312u);  // and reads the reader from manager + 312 + 4 i
  CHECK(ep::kReaderBuffer == 56u && ep::kReaderSize == 60u);
  CHECK(ep::kGameHeap == 43u && ep::kTag == 2u && ep::kSlots == 3u);
  // (b) the site: only the gate's return, only a slot the loop can hold
  CHECK(ep::AtGate(0x827E4A50u, 0u) && ep::AtGate(0x827E4A50u, 2u));
  CHECK(!ep::AtGate(0x827E4A50u, 3u));
  CHECK(!ep::AtGate(0x827E4A60u, 0u));  // the refusal path's second lookup
  CHECK(!ep::AtGate(0u, 0u));
  // (c) the heap per slot
  CHECK(ep::HeapFor(0u, true, 54u) == 43u && ep::HeapFor(1u, true, 54u) == 43u);
  CHECK(ep::HeapFor(2u, true, 54u) == 54u && ep::HeapFor(2u, false, 54u) == 43u);
  // (d) grow only past the buffer the slot holds
  CHECK(!ep::NeedsGrow(0x500000u, 0x500000u));
  CHECK(ep::NeedsGrow(0x500100u, 0x500000u));
  CHECK(!ep::NeedsGrow(0u, 0x500000u));
  CHECK(ep::NeedsGrow(0x4000000u, 0x500000u));  // a 64 MB row
  // (e) units
  CHECK(ep::UnitsFor(0x500000u) == 0x50000u);
  CHECK(ep::UnitsFor(0x500100u) == 0x50010u);
  CHECK(ep::UnitsFor(17u) == 2u);
  // (f) the gate's limit after the decision: the slot's own buffer, never another slot's
  CHECK(ep::GateSize(0x500000u, 0x300000u, 0u) == 0x500000u);           // fits: the game's 5 MB, unchanged
  CHECK(ep::GateSize(0x500000u, 0x900000u, 0x40000000u) == 0x900000u);  // grown: the row's size, so the compare passes
  CHECK(ep::GateSize(0x500000u, 0x900000u, 0u) == 0x500000u);           // no room: the game's refusal stands
  CHECK(ep::GateSize(0x900000u, 0x600000u, 0u) == 0x900000u);           // a slot already grown keeps its size
  // a slot after a grown one compares with its OWN 5 MB, not the 9 MB left in r20 by the slot before
  CHECK(ep::GateSize(0x500000u, 0x600000u, 0u) == 0x500000u);
  // (g) the loader writes whole 2 KB sectors into a caller's buffer (sub_82C37070: ((size units + 7) >> 3) sectors into request +96),
  // so a grown buffer holds the row rounded up to 2048: a row of 0x900100 bytes gets 0x900800, never 0x900100 (1,792 bytes overrun)
  CHECK(ep::GateSize(0x500000u, 0x900100u, 0x40000000u) == 0x900800u);
  CHECK(ep::GateSize(0x500000u, 0x900800u, 0x40000000u) == 0x900800u);
  CHECK(!ep::NeedsGrow(0x4FFF00u, 0x500000u));  // the stock buffer already holds the rounded read of any row up to 5 MB

  if (argc > 1) {
    const std::string root = argv[1];
    const std::string hk = Slurp(root + "/src/entrance_preread.h") + Slurp(root + "/src/entrance_preread.hooks.cpp");   // S115 SPLIT-4: header + hooks part
    CHECK(Count(hk, "REX_HOOK_RAW(sub_82C35FC0)") == 1);
    const size_t hook = hk.find("REX_HOOK_RAW(sub_82C35FC0)");
    const size_t sw = hk.find("REXCVAR_GET(wwe2k14_mem_unbound)", hook == std::string::npos ? 0 : hook);
    const size_t orig = hk.find("__imp__sub_82C35FC0(ctx, base);", hook == std::string::npos ? 0 : hook);
    CHECK(hook != std::string::npos && sw != std::string::npos && orig != std::string::npos && sw < orig);
    CHECK(hk.find("if (grow) wwe2k14::entrance_preread::AtGateLookup(ctx, base, return_address);", orig) != std::string::npos);
    // the grow asks and records the sector-rounded size, never the bare row
    CHECK(Count(hk, "call(sub_82C2DCD8, {bytes, kTag, 0u})") == 1 && Count(hk, "call(sub_82C2F5A8, {UnitsFor(bytes), kTag, 0u})") == 1);
    CHECK(Count(hk, "nmp::St32(base, reader + kReaderSize, bytes);") == 1 && Count(hk, "{row, kTag") == 0);
    const std::string ko = Slurp(root + "/src/kernel_overrides.h") + Slurp(root + "/src/kernel_overrides.hooks.cpp");
    CHECK(Count(ko, "#include \"entrance_preread.h\"") == 1);
    const std::string hp = Slurp(root + "/tools/equiv/hook_passthrough.py");
    CHECK(Count(hp, "'sub_82C35FC0': {'file': 'src\\\\entrance_preread.h', 'flags': {'wwe2k14_mem_unbound': 'false'}") == 1);
  } else {
    std::printf("FAIL: no repo root given, the static checks did not run\n");
    ++fails;
  }
  std::printf("entrance_preread_test: %s (%d failed)\n", fails ? "FAIL" : "OK", fails);
  return fails ? 1 : 0;
}
