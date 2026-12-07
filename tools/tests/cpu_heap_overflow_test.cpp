// entry: wwe2k14::cpu_heap_overflow::OwnedBlocks
// Unit test for src/cpu_heap_overflow_core.h (S113 CPUGROW) + static checks of the hooks. Build: clang++ -std=c++20 -I src
// tools/tests/cpu_heap_overflow_test.cpp (tools\tests\cpu_heap_overflow_test.ps1 does it and passes the repo root as argv[1]). 0 game
// runs. A chunk is laid on a synthetic word map; a model of the game's first-fit allocate (the steps of sub_82C2DCD8 +54..+148) and
// free (the coalescing of sub_82C2E808, both directions) runs on it, so the walk is checked on the block chain the game's own code
// leaves, and a free that coalesces next to a stamped block is shown not to hide it.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "cpu_heap_overflow_core.h"
namespace cho = wwe2k14::cpu_heap_overflow;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

struct Mem {
  std::map<uint32_t, uint32_t> w;
  uint32_t Rd(uint32_t a) const {
    const auto it = w.find(a);
    return it == w.end() ? 0u : it->second;
  }
  void Wr(uint32_t a, uint32_t v) { w[a] = v; }
};
static const uint32_t kTable = 0x8392ED70u;

// The game's first-fit allocate in heap `id` (sub_82C2DCD8 +54..+148: units = ceil(bytes / 16); the first free block with
// next - i - 1 >= units; an exact fit unlinks it, a bigger one splits after the payload; +12 = the heap id).
static uint32_t Alloc(Mem& m, uint32_t id, uint32_t bytes) {
  const uint32_t d = cho::Desc(kTable, id), start = m.Rd(d), n = (m.Rd(d + 4) - start) >> 4, units = (bytes + 15) >> 4;
  uint32_t prev = start, i = m.Rd(start + 8);
  while (i < n) {
    const uint32_t hdr = start + 16 * i, next = m.Rd(hdr) & cho::kIndexMask;
    if (next - i - 1 >= units) {
      if (next - i - 1 == units) {
        m.Wr(prev + 8, m.Rd(hdr + 8));
      } else {
        const uint32_t ni = i + units + 1, nh = start + 16 * ni;
        m.Wr(nh, m.Rd(hdr));
        m.Wr(nh + 4, i);
        m.Wr(nh + 8, m.Rd(hdr + 8));
        m.Wr(nh + 12, m.Rd(hdr + 12));
        m.Wr(hdr, ni);
        m.Wr(prev + 8, ni);
        if (next != n) m.Wr(start + 16 * next + 4, ni);
      }
      m.Wr(hdr + 8, 0);
      m.Wr(hdr + 12, id);
      return hdr + 16;
    }
    prev = hdr;
    i = m.Rd(hdr + 8);
  }
  return 0;
}

// The game's free of a block (sub_82C2E808): back into the address-ordered free list, merged with a free next block and into a
// free previous block (the merged-away header zeroed, so the chain never reaches it again).
static void Free(Mem& m, uint32_t buf) {
  const uint32_t id = m.Rd(buf - 4) & 0xFFu, d = cho::Desc(kTable, id), start = m.Rd(d), n = (m.Rd(d + 4) - start) >> 4;
  uint32_t hdr = buf - 16, i = (hdr - start) >> 4;
  // into the free list, in index order
  uint32_t link = start + 8;
  while (m.Rd(link) < i) link = start + 16 * m.Rd(link) + 8;
  m.Wr(hdr + 8, m.Rd(link));
  m.Wr(link, i);
  // merge with a free next block
  const uint32_t next = m.Rd(hdr) & cho::kIndexMask;
  if (next < n && m.Rd(start + 16 * next + 8) != 0) {
    const uint32_t nh = start + 16 * next, nn = m.Rd(nh) & cho::kIndexMask;
    m.Wr(hdr, nn);
    m.Wr(hdr + 8, m.Rd(nh + 8));
    m.Wr(nh, 0), m.Wr(nh + 4, 0), m.Wr(nh + 8, 0), m.Wr(nh + 12, 0);
    if (nn != n) m.Wr(start + 16 * nn + 4, i);
  }
  // merge into a free previous block
  const uint32_t p = m.Rd(hdr + 4);
  if (p != 0 && m.Rd(start + 16 * p + 8) != 0) {
    const uint32_t ph = start + 16 * p, nx = m.Rd(hdr) & cho::kIndexMask;
    m.Wr(ph, nx);
    m.Wr(ph + 8, m.Rd(hdr + 8));
    m.Wr(hdr, 0), m.Wr(hdr + 4, 0), m.Wr(hdr + 8, 0), m.Wr(hdr + 12, 0);
    if (nx != n) m.Wr(start + 16 * nx + 4, p);
  }
}

static std::vector<uint32_t> Owned(const Mem& m, uint32_t id, uint32_t first, uint32_t last, bool* ok = nullptr) {
  std::vector<uint32_t> out;
  const bool good = cho::OwnedBlocks([&](uint32_t a) { return m.Rd(a); }, kTable, id, first, last, &out);
  if (ok) *ok = good;
  return out;
}

static std::string Slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
static size_t Count(const std::string& s, const std::string& what) {
  size_t n = 0;
  for (size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + what.size())) ++n;
  return n;
}

int main(int argc, char** argv) {
  // (a) the elastic set: the game's 56 heaps except the loader's (13, or the loader object's id), never an overflow heap
  CHECK(cho::Elastic(0, 13) && cho::Elastic(22, 13) && cho::Elastic(42, 13) && cho::Elastic(54, 13) && cho::Elastic(55, 13));
  CHECK(!cho::Elastic(13, 13) && !cho::Elastic(12, 12) && !cho::Elastic(56, 13) && !cho::Elastic(63, 13) && !cho::Elastic(200, 13));
  // (b) the slots: 56..63 are the ones past the boot's 56 heaps; the descriptors end at the thread table, the locks at 0x8392FFB0
  CHECK(cho::kFirstChunk == 56 && cho::kMaxChunks == 8);
  CHECK(cho::Desc(kTable, cho::kHeapSlots) == 0x8392F670u);
  CHECK(cho::Lock(cho::kHeapSlots) == 0x8392FFB0u);
  // (c) the stamp: the low byte stays the chunk id (the free's [buf-4] & 255, the size query's and loader's byte at buf-1)
  for (uint32_t c = 56; c < 64; ++c)
    for (uint32_t k = 0; k < 56; ++k) {
      CHECK((cho::Stamp(c, k) & 0xFFu) == c);
      CHECK(cho::Owner(cho::Stamp(c, k)) == int(k));
    }
  CHECK(cho::Owner(56) == -1 && cho::Owner(22) == -1 && cho::Owner(cho::Stamp(22, 5)) == -1);
  // (d) chunk sizes: 128 MB, or the request + 1 MB rounded to 64 KB; nothing past 1 GB
  CHECK(cho::ChunkBytes(1) == (128u << 20) && cho::ChunkBytes(100u << 20) == (128u << 20));
  CHECK(cho::ChunkBytes(200u << 20) == (201u << 20) && cho::ChunkBytes(200u << 20) % cho::kChunkAlign == 0);
  CHECK(cho::ChunkBytes(0xF0000000u) == 0);
  // (d2) review: the request's true size, saturated (sub_82C2F5A8 units * 16 and sub_82C2F718 bytes + alignment wrapped in 32 bits,
  // so a 4 GB+ request looked small and laid chunk after chunk it could never fit)
  CHECK(cho::UnitBytes(1) == 16 && cho::UnitBytes(0x0FFFFFFFu) == 0xFFFFFFF0u && cho::UnitBytes(0x10000001u) == 0xFFFFFFFFu);
  CHECK(cho::AlignedBytes(0, 64) == 0 && cho::AlignedBytes(100, 64) == 164 && cho::AlignedBytes(0xFFFFFFF0u, 64) == 0xFFFFFFFFu);
  // (d3) review: what the retry does once the chunks it has are full. A request no chunk can hold (over ~1 GB: a negative count,
  // PLACESIGNED) returns 0 and spends nothing; only the 8 slots used up or a STANDARD chunk refused ends the growth for the session
  // (an own-size chunk refused says nothing about the next ordinary request).
  CHECK(cho::NextStep(0, 0xFFFFFFF0u) == cho::Grow::kTooBig && cho::NextStep(8, 0xFFFFFFF0u) == cho::Grow::kTooBig);
  CHECK(cho::NextStep(0, 1000) == cho::Grow::kLay && cho::NextStep(7, 200u << 20) == cho::Grow::kLay);
  CHECK(cho::NextStep(8, 1000) == cho::Grow::kSpent);
  CHECK(cho::RefusalEndsGrowth(1000) && cho::RefusalEndsGrowth(100u << 20) && !cho::RefusalEndsGrowth(200u << 20));
  // (d4) review: an overflow heap the game names ITSELF is retried too (the loader keeps a destination block's heap byte at
  // request +116, sub_82C36600 -> sub_82C363D8, and asks its read buffer in that heap, sub_82C36DA0 / sub_82C37070 ->
  // sub_82C36308 -> sub_82C2DE28 + sub_82C2F718): served from the other overflow heaps, never stamped with an owner
  CHECK(cho::Retried(56, 13) && cho::Retried(63, 13) && cho::Retried(22, 13) && !cho::Retried(13, 13) && !cho::Retried(64, 13));
  CHECK(cho::OwnerOf(22) == 22 && cho::OwnerOf(55) == 55 && cho::OwnerOf(56) == -1 && cho::OwnerOf(63) == -1);
  // (d5) S113 LOADBIG: the loader's cache heap stays bounded except a read buffer it can NEVER place. sub_82C2F718 asks the size and
  // the alignment, each rounded up to 16 bytes; a heap of n cells holds at most n - 2. Heap 13 = 11,264 KB = 720,896 cells: the
  // stock 11,056 KB read (11,321,344 bytes, 2048-aligned: 707,712 cells) fits; 720,895 cells never does.
  CHECK(cho::AlignedUnits(11321344u, 2048) == 707712u && cho::AlignedUnits(1, 2048) == 129 && cho::AlignedUnits(17, 64) == 6);
  CHECK(cho::AlignedUnits(0xFFFFFFFFu, 0xFFFFFFFFu) == 0x20000000u);
  CHECK(!cho::NeverFits(707712u, 720896u) && !cho::NeverFits(720894u, 720896u) && cho::NeverFits(720895u, 720896u));
  CHECK(cho::NeverFits(1, 0) && cho::NeverFits(1, 2) && !cho::NeverFits(1, 3));
  CHECK(cho::IsLoaderHeap(13, 13) && cho::IsLoaderHeap(12, 12) && cho::IsLoaderHeap(13, 12) && !cho::IsLoaderHeap(22, 13));
  CHECK(!cho::IsLoaderHeap(56, 56) && !cho::IsLoaderHeap(64, 13));
  // (e) LayChunk: the descriptor as the boot cut writes it, the cells as the game's reset lays them
  Mem m;
  const uint32_t start = 0x70000000u, chunk = 1u << 20, bytes = chunk - cho::kChunkSlack, n = bytes >> 4;
  cho::LayChunk([&](uint32_t a, uint32_t v) { m.Wr(a, v); }, kTable, 56, start, chunk);
  const uint32_t d = cho::Desc(kTable, 56);
  // the end cell (index n, where a split at the heap's top writes its +4 link) lies whole inside the chunk (runs 7403-7405)
  CHECK(m.Rd(d + 4) - m.Rd(d) == bytes && uint64_t(start) + 16ull * n + 16 <= uint64_t(start) + chunk);
  CHECK(m.Rd(d) == start && m.Rd(d + 4) == start + bytes && m.Rd(d + 8) == start && m.Rd(d + 12) == start + bytes);
  CHECK(m.Rd(d + 16) == 0xFFFFFFFFu && m.Rd(d + 20) == 1);
  CHECK(m.Rd(start) == 1 && m.Rd(start + 4) == 0 && m.Rd(start + 8) == 1 && m.Rd(start + 12) == 0);
  CHECK(m.Rd(start + 16) == n && m.Rd(start + 20) == 0 && m.Rd(start + 24) == n && m.Rd(start + 28) == 0);
  CHECK(Owned(m, 56, 0, 55).empty());
  // (f) the model allocator works on the laid chunk; blocks stamped for owners 22, 30, 44, 54 and one left unstamped
  const uint32_t a22 = Alloc(m, 56, 1000), a30 = Alloc(m, 56, 64), raw = Alloc(m, 56, 32), a44 = Alloc(m, 56, 5000), a54 = Alloc(m, 56, 16);
  CHECK(a22 == start + 32 && a30 && raw && a44 && a54);
  m.Wr(a22 - 4, cho::Stamp(56, 22));
  m.Wr(a30 - 4, cho::Stamp(56, 30));
  m.Wr(a44 - 4, cho::Stamp(56, 44));
  m.Wr(a54 - 4, cho::Stamp(56, 54));
  bool ok = false;
  CHECK((Owned(m, 56, 14, 54, &ok) == std::vector<uint32_t>{a22, a30, a44, a54}) && ok);  // sub_82C2EA70(14)
  CHECK((Owned(m, 56, 22, 43) == std::vector<uint32_t>{a22, a30}));                       // sub_82C2F000(22, 43)
  CHECK((Owned(m, 56, 44, 54) == std::vector<uint32_t>{a44, a54}));                       // sub_82C2EA70(44)
  CHECK(Owned(m, 56, 0, 13).empty());
  // (g) a free block is never returned, and a free that merges both ways does not hide a stamped neighbour
  Free(m, raw);
  CHECK((Owned(m, 56, 14, 54) == std::vector<uint32_t>{a22, a30, a44, a54}));
  Free(m, a30);  // merges with the free `raw` after it
  CHECK((Owned(m, 56, 14, 54) == std::vector<uint32_t>{a22, a44, a54}));
  const uint32_t again = Alloc(m, 56, 48);  // reuses the merged room, unstamped
  CHECK(again == a30 && (Owned(m, 56, 14, 54) == std::vector<uint32_t>{a22, a44, a54}));
  Free(m, again);
  Free(m, a22);  // merges into nothing before (cell 0 is the head) and with the free room after it
  CHECK((Owned(m, 56, 14, 54) == std::vector<uint32_t>{a44, a54}));
  // (h) the release frees what the walk found; a walk after it finds nothing, and the chunk is one free run again
  for (const uint32_t b : Owned(m, 56, 14, 54)) Free(m, b);
  CHECK(Owned(m, 56, 0, 55).empty());
  CHECK((m.Rd(start + 16) & cho::kIndexMask) == n && m.Rd(start + 8) == 1);
  // (i) a broken chain is reported, not walked
  Mem bad = m;
  bad.Wr(start + 16, 0);
  std::vector<uint32_t> none;
  CHECK(!cho::OwnedBlocks([&](uint32_t a) { return bad.Rd(a); }, kTable, 56, 0, 55, &none));
  // (j) another chunk's block in this chunk's range is not taken (the id byte must match)
  Mem two;
  cho::LayChunk([&](uint32_t a, uint32_t v) { two.Wr(a, v); }, kTable, 57, start, chunk);
  const uint32_t b57 = Alloc(two, 57, 100);
  two.Wr(b57 - 4, cho::Stamp(56, 22));
  CHECK(Owned(two, 57, 0, 55).empty());
  two.Wr(b57 - 4, cho::Stamp(57, 22));
  CHECK((Owned(two, 57, 0, 55) == std::vector<uint32_t>{b57}));

  // (k) the hooks (static): src/cpu_heap_overflow.h hooks the heap-id read, the aligned allocator and the two re-cuts; the two
  // allocator hooks in src/heap_alloc_log.h retry after the original; kernel_overrides.h includes the header once, before
  // heap_alloc_log.h; every hook reads the switch before its original.
  if (argc > 1) {
    const std::string root = argv[1];
    // S115 SPLIT-4: each module = its header + its hooks part (tools\compile\hook_units.py moved the hooks there)
    const std::string hk = Slurp(root + "/src/cpu_heap_overflow.h") + Slurp(root + "/src/cpu_heap_overflow.hooks.cpp");
    const std::string log = Slurp(root + "/src/heap_alloc_log.h") + Slurp(root + "/src/heap_alloc_log.hooks.cpp");
    const std::string ko = Slurp(root + "/src/kernel_overrides.h") + Slurp(root + "/src/kernel_overrides.hooks.cpp");
    CHECK(!hk.empty() && !log.empty() && !ko.empty());
    for (const char* fn : {"sub_82C2D8C0", "sub_82C2F718", "sub_82C2EA70", "sub_82C2F000", "sub_82C2DC88"}) {
      CHECK(Count(hk, std::string("REX_HOOK_RAW(") + fn + ")") == 1);
      CHECK(Count(hk, std::string("__imp__") + fn + "(ctx, base);") >= 1);
    }
    for (const char* fn : {"sub_82C2DCD8", "sub_82C2F5A8"}) {
      const size_t at = log.find(std::string("REX_HOOK_RAW(") + fn + ")");
      CHECK(at != std::string::npos);
      const std::string body = log.substr(at, log.find("\n}\n", at) - at);
      const size_t orig = body.find(std::string("__imp__") + fn + "(ctx, base);");
      const size_t sw = body.find("REXCVAR_GET(wwe2k14_mem_unbound)");
      const size_t retry = body.find(std::string("cpu_heap_overflow::Retry(ctx, base, __imp__") + fn);
      CHECK(orig != std::string::npos && sw != std::string::npos && retry != std::string::npos && sw < orig && orig < retry);
    }
    CHECK(Count(ko, "#include \"cpu_heap_overflow.h\"") == 1);
    CHECK(ko.find("#include \"cpu_heap_overflow.h\"") < ko.find("#include \"heap_alloc_log.h\""));
    CHECK(Count(hk, "REXCVAR_GET(wwe2k14_mem_unbound)") == 3);
    CHECK(Count(hk, "TWICE-ORIGINAL:") == 1 && Count(log, "TWICE-ORIGINAL:") == 2);
    // review: the release runs inside the re-cut, after sub_82C2DC88 has entered all 64 heap locks (overflow heaps 56..63 among
    // them), never before the re-cut's original: once, in the sub_82C2DC88 hook, after its original
    CHECK(Count(hk, "cpu_heap_overflow::Release(ctx, base") == 1);
    {
      const size_t at = hk.find("REX_HOOK_RAW(sub_82C2DC88)");
      const std::string body = at == std::string::npos ? std::string() : hk.substr(at, hk.find("\n}\n", at) - at);
      const size_t orig = body.find("__imp__sub_82C2DC88(ctx, base);"), rel = body.find("cpu_heap_overflow::Release(ctx, base");
      CHECK(orig != std::string::npos && rel != std::string::npos && orig < rel);
    }
  } else {
    std::printf("hook check SKIPPED: no repo root (tools\\tests\\cpu_heap_overflow_test.ps1 passes it)\n");
  }
  if (fails) {
    std::printf("cpu_heap_overflow_test: %d FAILED\n", fails);
    return 1;
  }
  std::printf("cpu_heap_overflow_test: all checks passed\n");
  return 0;
}
