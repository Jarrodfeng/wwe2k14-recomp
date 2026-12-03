// S113 SNAPVIRT unit: src/snapshot_ranges.h (the heap snapshot's ranges from the game's CYMem heap descriptors, and the file's
// range table). Forged descriptor tables for the console layout, the unbound layout (the heap block in guest virtual memory plus
// overflow heaps) and garbage; the header's bytes; static checks that src/scenario.h SnapshotTick writes the heap file through
// them. `--forge PATH` writes a forged two-range heap file (header from EncodeHeader, every word = its own guest address,
// big-endian) that tools/snapshot/snap_mem_test.py reads back through every reader. 0 game runs.
#include "snapshot_ranges.h"

#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace sr = wwe2k14::snapshot_ranges;

static int g_fail = 0;
#define CHECK(c)                                                  \
  do {                                                            \
    if (!(c)) {                                                   \
      std::printf("FAIL line %d: %s\n", __LINE__, #c);            \
      ++g_fail;                                                   \
    }                                                             \
  } while (0)

struct Mem {
  std::map<uint32_t, uint32_t> w;
  uint32_t operator()(uint32_t a) const {
    auto it = w.find(a);
    return it == w.end() ? 0u : it->second;
  }
  void Desc(uint32_t table, uint32_t id, uint32_t first, uint32_t end) {
    w[table + sr::kDescBytes * id] = first;
    w[table + sr::kDescBytes * id + 4] = end;
  }
};

constexpr uint32_t kTable = 0x8392ED70u;

static uint32_t Get32(const std::vector<uint8_t>& b, size_t at) {
  uint32_t v = 0;
  for (int k = 3; k >= 0; --k) v = (v << 8) | b[at + k];
  return v;
}
static uint64_t Get64(const std::vector<uint8_t>& b, size_t at) {
  uint64_t v = 0;
  for (int k = 7; k >= 0; --k) v = (v << 8) | b[at + k];
  return v;
}

static int Forge(const char* path) {
  const std::vector<sr::Range> ranges{{0xA0000000u, 0xA0020000ull}, {0x40000000u, 0x40010000ull}};
  const std::vector<uint8_t> head = sr::EncodeHeader(ranges);
  std::FILE* f = std::fopen(path, "wb");
  if (!f) return 2;
  std::fwrite(head.data(), 1, head.size(), f);
  for (const auto& r : ranges)
    for (uint64_t a = r.start; a < r.end; a += 4) {
      const uint8_t be[4] = {uint8_t(a >> 24), uint8_t(a >> 16), uint8_t(a >> 8), uint8_t(a)};
      std::fwrite(be, 1, 4, f);
    }
  std::fclose(f);
  std::printf("forged %s: 2 ranges\n", path);
  return 0;
}

int main(int argc, char** argv) {
  if (argc >= 3 && std::string(argv[1]) == "--forge") return Forge(argv[2]);
  const std::string root = argc >= 2 ? argv[1] : ".";

  // (a) no descriptor table yet (boot): the physical view alone.
  {
    Mem m;
    const auto r = sr::HeapRanges(m);
    CHECK(r.size() == 1 && r[0].start == 0xA0000000u && r[0].end == 0xC0000000ull);
  }
  // (b) the console layout: 56 heaps inside the physical view: nothing added.
  {
    Mem m;
    m.w[sr::kHeapTablePtr] = kTable;
    uint32_t a = 0xA4000000u;
    for (uint32_t id = 0; id < 56; ++id, a += 0x00300000u) m.Desc(kTable, id, a, a + 0x00300000u);
    const auto r = sr::HeapRanges(m);
    CHECK(r.size() == 1 && r[0].start == 0xA0000000u);
  }
  // (c) unbound: the block's 56 heaps back to back in guest virtual memory (one heap ends off a 64 KB line), two overflow
  //     heaps top-down (63 above 62), a garbage slot and an inverted one: physical view, the merged block, the merged overflow.
  {
    Mem m;
    m.w[sr::kHeapTablePtr] = kTable;
    uint32_t a = 0x40000000u;
    for (uint32_t id = 0; id < 56; ++id) {
      const uint32_t bytes = id == 7 ? 0x00012340u : 0x00350000u;
      m.Desc(kTable, id, a, a + bytes);
      a += bytes;
    }
    const uint32_t block_end = a;
    m.Desc(kTable, 56, 0x77000000u, 0x7F000000u);
    m.Desc(kTable, 57, 0x6F000000u, 0x77000000u);
    m.Desc(kTable, 58, 0x00001000u, 0x00002000u);   // below the floor: not a heap
    m.Desc(kTable, 59, 0x50000000u, 0x4F000000u);   // end before first
    m.Desc(kTable, 60, 0x10000000u, 0x60000000u);   // 1.25 GB: garbage
    const auto r = sr::HeapRanges(m);
    CHECK(r.size() == 3);
    CHECK(r[0].start == 0xA0000000u && r[0].end == 0xC0000000ull);
    CHECK(r[1].start == 0x40000000u && r[1].end == ((uint64_t(block_end) + 0xFFFF) & ~0xFFFFull));
    CHECK(r[2].start == 0x6F000000u && r[2].end == 0x7F000000ull);
  }
  // (d) the header: magic, version, count, data start, each entry's start / length / offset back to back.
  {
    const std::vector<sr::Range> ranges{{0xA0000000u, 0xC0000000ull}, {0x40000000u, 0x4BD10000ull}};
    const auto h = sr::EncodeHeader(ranges);
    CHECK(h.size() == 0x10000u);
    CHECK(std::string(h.begin(), h.begin() + 8) == "W14SNAPH");
    CHECK(Get32(h, 8) == 1 && Get32(h, 12) == 2 && Get32(h, 16) == 0x10000u);
    CHECK(Get32(h, 32) == 0xA0000000u && Get32(h, 36) == 0 && Get64(h, 40) == 0x20000000ull && Get64(h, 48) == 0x10000ull);
    CHECK(Get32(h, 56) == 0x40000000u && Get64(h, 64) == 0x0BD10000ull && Get64(h, 72) == 0x20010000ull);
  }
  // (e) the writer uses them: SnapshotTick builds the ranges from the game's descriptors and writes the heap file with them.
  {
    std::ifstream f(root + "/src/scenario.h");
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string s = ss.str();
    CHECK(s.find("#include \"snapshot_ranges.h\"") != std::string::npos);
    CHECK(s.find("snapshot_ranges::HeapRanges(") != std::string::npos);
    CHECK(s.find("SnapHeap(ph, heap)") != std::string::npos);
    CHECK(s.find("SnapRange(ph, 0xA0000000u") == std::string::npos);
  }
  if (g_fail) {
    std::printf("SNAPSHOT RANGES UNIT FAILED (%d)\n", g_fail);
    return 1;
  }
  std::printf("SNAPSHOT RANGES UNIT PASSED\n");
  return 0;
}
