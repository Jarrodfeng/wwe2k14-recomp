// S113 LOGOSLOTS family D: the unit for src\logo_slots_cas_core.h (Create a Superstar's logo loader over more than 20 logos). 0 game runs.
//   pwsh -NoProfile -File tools\tests\logo_slots_cas_test.ps1
// 1. entries 0..19 are exactly where the game's loader writes them (the index forms read in sub_822DF718) and fill the 0x1457A0 object;
// 2. entries 20..99 lie inside one side block, none overlapping another, every TGA copy 16-aligned;
// 3. InitBlobSlots(20) writes the same bytes as the game's sub_822DF628 (its stores transcribed in the game's own r11 form), and over
//    100 slots stays inside BlobBytes(100);
// 4. LoadedBelow counts the loaded logos from slots 1-20.
#include <algorithm>
#include <cstdio>
#include <utility>
#include <vector>

#include "logo_slots_cas_core.h"

using namespace wwe2k14::logo_slots_cas;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++g_fail;
}

static uint32_t BlobBytes(uint32_t n) { return 8 + n * kSlotBytes + 4; }
// Big-endian stores into the test's own buffer at an offset (the game's stores, transcribed below).
static void St32(uint8_t* m, uint32_t a, uint32_t v) { PutBe32(m + a, v); }
static void St16(uint8_t* m, uint32_t a, uint16_t v) { PutBe16(m + a, v); }

// sub_822DF628 as the listing writes it: r11 = buffer - 66567, then per pass the stores at r11 + 66643 ... + 328808, r11 += 328808.
static void GameInit20(std::vector<uint8_t>& m, uint32_t blob) {
  uint32_t r11 = blob - 66567;
  for (int pass = 0; pass < 20; ++pass, r11 += 328808) {
    St32(m.data(), r11 + 66643, 0), St32(m.data(), r11 + 66639, 0);
    m[r11 + 328791] = 0, m[r11 + 328792] = 0, m[r11 + 328793] = 2;
    St16(m.data(), r11 + 328794, 0), St16(m.data(), r11 + 328796, 0);
    m[r11 + 328798] = 0;
    St16(m.data(), r11 + 328799, 0), St16(m.data(), r11 + 328801, 0), St16(m.data(), r11 + 328803, 0), St16(m.data(), r11 + 328805, 0);
    m[r11 + 328807] = 32, m[r11 + 328808] = 0;
  }
}

int main() {
  // ---- 1. the in-object entries
  {
    const uint32_t obj = 0x40000000;
    bool same = true;
    for (uint32_t k = 0; k < kInObject; ++k) {
      const Entry e = InObjectEntry(obj, k);
      same = same && e.type == obj + ((k + 8) << 2) && e.tex256 == obj + ((k + 28) << 2) && e.tex128 == obj + ((k + 48) << 2) &&
             e.slot == obj + ((k + 332968) << 2) && e.sum == obj + ((k + 332988) << 2) && e.header == obj + k * 56 + 1332032 &&
             e.tga == obj + k * 0x10414 + 272;
    }
    Check(same, "entries 0..19 sit where sub_822DF718 / the getters address them");
    Check(InObjectEntry(obj, kInObject - 1).header + kHeaderBytes == obj + kObjectBytes, "the last header ends at the object's last byte (0x1457A0)");
  }
  // ---- 2. the side block
  {
    const uint32_t side = 0x50000000, n = 100, end = side + SideBytes(n);
    std::vector<std::pair<uint32_t, uint32_t>> spans;
    bool inside = true, aligned = true;
    for (uint32_t k = kInObject; k < n; ++k) {
      const Entry e = SideEntry(side, k);
      const std::pair<uint32_t, uint32_t> s[] = {{e.type, 4}, {e.tex256, 4}, {e.tex128, 4}, {e.slot, 4},
                                                 {e.sum, 4},  {e.header, kHeaderBytes}, {e.tga, kTgaBytes}};
      for (const auto& x : s) {
        inside = inside && x.first >= side && x.first + x.second <= end;
        spans.push_back(x);
      }
      aligned = aligned && e.tga % 16 == 0;
    }
    std::sort(spans.begin(), spans.end());
    bool apart = true;
    for (size_t i = 1; i < spans.size(); ++i) apart = apart && spans[i - 1].first + spans[i - 1].second <= spans[i].first;
    Check(inside, "entries 20..99 lie inside the side block of (100 - 20) x kSideStride bytes");
    Check(apart, "no two side fields overlap");
    Check(aligned, "every side TGA copy starts 16-aligned");
    Check(SideBytes(20) == 0 && SideBytes(100) == 80 * kSideStride, "no side block at 20 slots");
  }
  // ---- 3. the buffer's slot init
  {
    const uint32_t blob = 0x1000, n = 100;
    std::vector<uint8_t> game(blob + BlobBytes(20) + 64, 0xCD), ours = game;
    GameInit20(game, blob);
    InitBlobSlots(ours.data() + blob, 20);
    Check(game == ours, "InitBlobSlots(20) writes exactly the bytes sub_822DF628 writes");
    std::vector<uint8_t> wide(blob + BlobBytes(n) + 64, 0xCD);
    InitBlobSlots(wide.data() + blob, n);
    bool tail = true;
    for (size_t i = blob + BlobBytes(n); i < wide.size(); ++i) tail = tail && wide[i] == 0xCD;
    bool head = true;
    for (uint32_t i = 0; i < blob; ++i) head = head && wide[i] == 0xCD;
    Check(tail && head, "over 100 slots it writes nothing outside BlobBytes(100)");
    const uint32_t last = blob + 99 * kSlotBytes, first = blob;
    bool alike = true;
    for (uint32_t off : {72u, 76u, 262224u, 262226u, 262236u, 262240u, 262241u}) alike = alike && wide[last + off] == wide[first + off];
    Check(alike && wide[last + 262226] == 2 && wide[last + 262240] == 32, "slot 100 is made as slot 1 (TGA type 2, 32 bits a pixel)");
  }
  // ---- 4. LoadedBelow
  {
    const std::vector<uint32_t> slots = {0, 3, 19, 20, 57};
    Check(LoadedBelow(uint32_t(slots.size()), 20, [&](uint32_t k) { return slots[k]; }) == 3, "3 of the 5 loaded logos are from slots 1-20");
    Check(LoadedBelow(0, 20, [&](uint32_t) { return 0u; }) == 0, "none loaded: 0");
    Check(LoadedBelow(1, 20, [&](uint32_t) { return 25u; }) == 0, "only slot 26 loaded: 0");
  }
  std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "PASSED", g_fail);
  return g_fail ? 1 : 0;
}
