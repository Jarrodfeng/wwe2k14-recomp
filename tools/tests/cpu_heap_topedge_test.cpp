// entry: wwe2k14::cpu_heap_topedge::TopCellFree
// Unit test for src/cpu_heap_topedge_core.h (S113 TOPEDGE) + static checks of the hook. Build: clang++ -std=c++20 -I src
// tools/tests/cpu_heap_topedge_test.cpp (tools\tests\cpu_heap_topedge_test.ps1 does it and passes the repo root as argv[1]). 0 game
// runs. Heaps are forged on a synthetic word map; a model of the game's top-down search (the steps of sub_82C2F3E0 +0x40..+0x1C0,
// its fit test unsigned as the game's cmplw) runs on them. The planted twin: the model alone on a heap whose last cell is an empty
// free block carves inside the live block below (the chain breaks); the hook's steps around the same model keep the chain whole.
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "cpu_heap_topedge_core.h"
namespace te = wwe2k14::cpu_heap_topedge;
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
static const uint32_t kStart = 0x40000000u, kHeap = 3, kTag = 0;
static uint32_t H(uint32_t i) { return kStart + 16u * i; }
static void Cell(Mem& m, uint32_t i, uint32_t next, uint32_t prev, uint32_t free_next, uint32_t id) {
  m.Wr(H(i), next), m.Wr(H(i) + 4, prev), m.Wr(H(i) + 8, free_next), m.Wr(H(i) + 12, id);
}

// The game's top-down search in a heap of n cells (sub_82C2F3E0 +0x40..+0x1C0): from the free list's last block down the +4 chain;
// a block fits when (next - (next == n)) - i - 1 >=u units and it is free (+8 != 0); an exact fit is unlinked (its list predecessor
// found down the +4 chain); a bigger one keeps its header and gives its top to the new block, whose previous index is i.
// `corrected` = the reference the hook must equal (S113 TOPEDGE review): the same search with the fit test signed, so the empty top
// cell (-1 cells) fits nothing.
static uint32_t TopDown(Mem& m, uint32_t n, uint32_t units, bool corrected = false) {
  uint32_t last = 0, f = m.Rd(H(0) + 8);
  while (f != n) last = f, f = m.Rd(H(f) + 8);
  uint32_t i = last;
  for (;;) {
    const uint32_t next = m.Rd(H(i)) & te::kIndexMask, top = next == n ? 1u : 0u;
    const uint32_t avail = next - top - i - 1;  // unsigned, as the game's compare
    const bool fits = corrected ? int32_t(avail) >= int32_t(units) : avail >= units;
    if (fits && m.Rd(H(i) + 8) != 0) {
      if (avail == units) {
        uint32_t p = m.Rd(H(i) + 4);
        while (m.Rd(H(p) + 8) != i) p = m.Rd(H(p) + 4);
        m.Wr(H(p) + 8, m.Rd(H(i) + 8));
        m.Wr(H(i) + 8, 0), m.Wr(H(i) + 12, kHeap);
        m.Wr(H(i), (m.Rd(H(i)) & te::kIndexMask) | (kTag << 28));
        return H(i) + 16;
      }
      const uint32_t k = i + (avail - units);
      Cell(m, k, next, i, 0, kHeap);
      m.Wr(H(i), k);
      if (!top) m.Wr(H(next) + 4, k);
      m.Wr(H(k), (m.Rd(H(k)) & te::kIndexMask) | (kTag << 28));
      return H(k) + 16;
    }
    i = m.Rd(H(i) + 4);
    if (i == 0) return 0;
  }
}

// The hook's steps around the model (src/cpu_heap_topedge.h Before / After): 0 when the top cell is the only free block, else the
// model with the top cell unlinked, then linked back.
static uint32_t Hooked(Mem& m, uint32_t n, uint32_t units) {
  auto rd = [&](uint32_t a) { return m.Rd(a); };
  auto wr = [&](uint32_t a, uint32_t v) { m.Wr(a, v); };
  uint32_t pred = 0;
  if (!te::TopCellFree(rd, kStart, n, &pred)) return TopDown(m, n, units);
  if (!pred) return 0;
  te::Hide(wr, kStart, n, pred);
  const uint32_t got = TopDown(m, n, units);
  CHECK(te::Restore(rd, wr, kStart, n));
  return got;
}

// The heap is sound: the +0 chain from cell 0 rises to n with each block's +4 = the block before it, and the free list (from cell 0's
// +8) rises through exactly the chain's free blocks to n.
static bool Sound(const Mem& m, uint32_t n) {
  uint32_t i = 1, prev = 0, frees = 0;
  if ((m.Rd(H(0)) & te::kIndexMask) != 1) return false;
  for (uint32_t s = 0; s <= n && i != n; ++s) {
    const uint32_t next = m.Rd(H(i)) & te::kIndexMask;
    if (next <= i || next > n || m.Rd(H(i) + 4) != prev) return false;
    frees += m.Rd(H(i) + 8) != 0;
    prev = i, i = next;
  }
  if (i != n) return false;
  uint32_t f = m.Rd(H(0) + 8), at = 0, listed = 0;
  for (uint32_t s = 0; s <= n && f != n; ++s) {
    if (f <= at || f >= n || m.Rd(H(f) + 8) == 0) return false;
    at = f, f = m.Rd(H(f) + 8), ++listed;
  }
  return f == n && listed == frees;
}

// The game's bottom-up units allocator (sub_82C2F5A8 +74..+168): the first free block up the free list with next - i - 1 >=u units;
// an exact fit is unlinked; a bigger one is split, the remainder's header units + 1 cells up with the old +0 / +8 / +12 and +4 = i.
static uint32_t BottomUp(Mem& m, uint32_t n, uint32_t units) {
  uint32_t prev = 0, f = m.Rd(H(0) + 8);
  while (f < n) {
    const uint32_t next = m.Rd(H(f)) & te::kIndexMask, avail = next - f - 1;
    if (avail >= units) {
      if (avail == units) {
        m.Wr(H(prev) + 8, m.Rd(H(f) + 8));
        m.Wr(H(f) + 8, 0);
      } else {
        const uint32_t r = f + units + 1;
        m.Wr(H(r), m.Rd(H(f))), m.Wr(H(r) + 4, f), m.Wr(H(r) + 8, m.Rd(H(f) + 8)), m.Wr(H(r) + 12, m.Rd(H(f) + 12));
        m.Wr(H(f), r), m.Wr(H(f) + 8, 0), m.Wr(H(prev) + 8, r);
        if (next != n) m.Wr(H(next) + 4, r);
      }
      m.Wr(H(f) + 12, kHeap);
      m.Wr(H(f), (m.Rd(H(f)) & te::kIndexMask) | (kTag << 28));
      return H(f) + 16;
    }
    prev = f, f = m.Rd(H(f) + 8);
  }
  return 0;
}

// The game's free of the block whose header is cell b (sub_82C2E808 +40..+164): merged into a free previous block, or linked into the
// free list in rising order; then a free next block is merged into it.
static void Free(Mem& m, uint32_t n, uint32_t b) {
  const uint32_t raw = m.Rd(H(b)), prev = m.Rd(H(b) + 4), nxt = raw & te::kIndexMask;
  uint32_t into = b;
  if (m.Rd(H(prev) + 8) != 0 && prev != 0) {
    m.Wr(H(prev), raw);
    if (nxt != n) m.Wr(H(nxt) + 4, prev);
    for (uint32_t k = 0; k < 16; k += 4) m.Wr(H(b) + k, 0);
    into = prev;
  } else {
    uint32_t slot = H(0) + 8, f = m.Rd(slot);
    while (f <= b) slot = H(f) + 8, f = m.Rd(slot);
    m.Wr(slot, b), m.Wr(H(b) + 8, f);
  }
  if ((m.Rd(H(into)) & te::kIndexMask) == n || m.Rd(H(nxt) + 8) == 0) return;
  const uint32_t nn = m.Rd(H(nxt)) & te::kIndexMask;
  m.Wr(H(into), m.Rd(H(nxt))), m.Wr(H(into) + 8, m.Rd(H(nxt) + 8));
  for (uint32_t k = 0; k < 16; k += 4) m.Wr(H(nxt) + k, 0);
  if (nn != n) m.Wr(H(nn) + 4, into);
}

// Every word of the two maps alike (a word never written reads 0).
static bool Same(const Mem& x, const Mem& y) {
  for (const auto& [a, v] : x.w)
    if (y.Rd(a) != v) return false;
  for (const auto& [a, v] : y.w)
    if (x.Rd(a) != v) return false;
  return true;
}

// Heap A, 32 cells: free 1..4, used 5 and 10, the empty top cell 31 free (the list 1 -> 31).
static Mem HeapA() {
  Mem m;
  Cell(m, 0, 1, 0, 1, 0);
  Cell(m, 1, 5, 0, 31, 0);
  Cell(m, 5, 10, 1, 0, kHeap);
  Cell(m, 10, 31, 5, 0, kHeap);
  Cell(m, 31, 32, 10, 32, 0);
  return m;
}
// Heap B, 16 cells: used 1, the empty top cell 15 the only free block (as the bottom-up split of 13 units leaves a fresh heap).
static Mem HeapB() {
  Mem m;
  Cell(m, 0, 1, 0, 15, 0);
  Cell(m, 1, 15, 0, 0, kHeap);
  Cell(m, 15, 16, 1, 16, 0);
  return m;
}

static std::string Slurp(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
static int Count(const std::string& s, const std::string& w) {
  int c = 0;
  for (size_t at = s.find(w); at != std::string::npos; at = s.find(w, at + w.size())) ++c;
  return c;
}

int main(int argc, char** argv) {
  auto rdA = [](const Mem& m) { return [&m](uint32_t a) { return m.Rd(a); }; };
  // (a) the forged heaps are sound and hold the edge; TopCellFree names the top cell's list predecessor
  {
    Mem a = HeapA(), b = HeapB();
    CHECK(Sound(a, 32) && Sound(b, 16));
    uint32_t pred = 99;
    CHECK(te::TopCellFree(rdA(a), kStart, 32, &pred) && pred == 1);
    CHECK(te::TopCellFree(rdA(b), kStart, 16, &pred) && pred == 0);
  }
  // (b) the planted twin: the game's search alone on heap A carves inside used block 10 (header 31 - 1 - 2 = 28, previous index 31,
  // above it) and the chain breaks; a second request carves lower again, previous index 31 too (the run-7418 pattern)
  {
    Mem a = HeapA();
    const uint32_t got = TopDown(a, 32, 2);
    CHECK(got == H(28) + 16);
    CHECK(a.Rd(H(28) + 4) == 31 && (a.Rd(H(28)) & te::kIndexMask) == 32);
    CHECK(!Sound(a, 32));
    const uint32_t got2 = TopDown(a, 32, 2);
    CHECK(got2 == H(25) + 16 && a.Rd(H(25) + 4) == 31 && (a.Rd(H(25)) & te::kIndexMask) == 28);
    Mem b = HeapB();
    CHECK(TopDown(b, 16, 3) == H(11) + 16 && !Sound(b, 16));
  }
  // (c) the hook on heap A: a split request goes to free block 1 (its top: header 2), the heap stays sound, the top cell is the
  // list's tail again; an exact fit takes block 1 whole and leaves the top cell the only free block
  {
    Mem a = HeapA();
    CHECK(Hooked(a, 32, 2) == H(2) + 16);
    CHECK(Sound(a, 32));
    CHECK(a.Rd(H(1) + 8) == 31 && a.Rd(H(31) + 8) == 32 && a.Rd(H(2) + 4) == 1 && a.Rd(H(5) + 4) == 2);
    Mem e = HeapA();
    CHECK(Hooked(e, 32, 3) == H(1) + 16);
    CHECK(Sound(e, 32) && e.Rd(H(0) + 8) == 31 && e.Rd(H(1) + 8) == 0);
    // a request no free block holds: 0, nothing changed
    Mem f = HeapA();
    const auto before = f.w;
    CHECK(Hooked(f, 32, 4) == 0 && f.w == before);
    // a zero-unit request (no other free block is skipped for it): the top of block 1, a zero-payload block at 4
    Mem z = HeapA();
    CHECK(Hooked(z, 32, 0) == H(4) + 16 && Sound(z, 32));
  }
  // (d) the hook on heap B (the top cell the only free block): 0 for any request, the heap untouched; the game alone carved inside
  // block 1 above
  {
    for (const uint32_t u : {0u, 1u, 5u, 13u}) {
      Mem b = HeapB();
      const auto before = b.w;
      CHECK(Hooked(b, 16, u) == 0 && b.w == before);
    }
  }
  // (e) no edge: the hook is the game's search, word for word. A heap whose top block is a large free block, and a heap whose
  // used top block's payload holds words that look like the empty top cell (n, x, n, y at cell n - 1) but the list never reaches it.
  {
    Mem g;
    Cell(g, 0, 1, 0, 1, 0);
    Cell(g, 1, 20, 0, 32, 0);
    Cell(g, 20, 32, 1, 0, kHeap);
    g.Wr(H(31), 32), g.Wr(H(31) + 8, 32);  // payload of block 20 that looks like an empty free top cell
    uint32_t pred = 0;
    CHECK(!te::TopCellFree(rdA(g), kStart, 32, &pred));
    for (const uint32_t u : {0u, 1u, 7u, 17u, 18u, 19u}) {
      Mem x = g, y = g;
      CHECK(TopDown(x, 32, u) == Hooked(y, 32, u) && x.w == y.w);
    }
    Mem t;  // the top block a large free block ending at n: the game's keep-the-last-cell rule, untouched
    Cell(t, 0, 1, 0, 6, 0);
    Cell(t, 1, 6, 0, 0, kHeap);
    Cell(t, 6, 32, 1, 32, 0);
    for (const uint32_t u : {1u, 23u, 24u, 25u}) {
      Mem x = t, y = t;
      CHECK(TopDown(x, 32, u) == Hooked(y, 32, u) && x.w == y.w);
    }
    Mem x = t;
    CHECK(TopDown(x, 32, 24) == H(6) + 16 && Sound(x, 32));  // 32 - 1 - 6 - 1 = 24 cells: the exact fit
  }
  // (f) a list that does not walk is left to the game: no edge reported
  {
    Mem a = HeapA();
    a.Wr(H(1) + 8, 1);  // a loop
    uint32_t pred = 0;
    CHECK(!te::TopCellFree(rdA(a), kStart, 32, &pred));
  }
  // (h) the hook against the corrected search, on heaps the game's own allocators and free make (S113 TOPEDGE review): a seeded walk
  // of bottom-up allocations, top-down allocations (the corrected search, as the hook makes them) and frees; at every state, for a set
  // of requests, the hook's result and every heap word equal the corrected search's. The walk must meet the empty top cell both alone
  // and behind other free blocks, and the game's unsigned search must differ from the corrected one there (else nothing was tested).
  {
    const uint32_t n = 48;
    uint32_t seed = 12345u, alone = 0, behind = 0, differ = 0, bad = 0, unsound = 0;
    auto rnd = [&] { return (seed = seed * 1103515245u + 12345u) >> 16; };
    Mem m;
    Cell(m, 0, 1, 0, 1, 0);
    Cell(m, 1, n, 0, n, 0);
    std::vector<uint32_t> live;
    for (int step = 0; step < 20000; ++step) {
      uint32_t pred = 0;
      const bool edge = te::TopCellFree(rdA(m), kStart, n, &pred);
      if (edge) ++(pred ? behind : alone);
      // An empty free list and a 0-unit request: the game's search tests cell 0, "fits" it exactly and its predecessor walk then
      // loops on cell 0 forever (sub_82C2F3E0 +0xF4..+0x128); the hook leaves that state to the game, so it is not asked here.
      const bool empty = m.Rd(H(0) + 8) == n;
      for (const uint32_t u : {0u, 1u, 2u, 3u, 5u, 8u, 13u, 40u}) {
        if (empty && u == 0) continue;
        Mem x = m, y = m, z = m;
        const uint32_t want = TopDown(x, n, u, true), got = Hooked(y, n, u);
        if (want != got || !Same(x, y)) {
          if (++bad <= 5) std::printf("FAIL (h) step %d units %u: corrected 0x%08X, hooked 0x%08X\n", step, u, want, got);
        }
        if (edge && (TopDown(z, n, u) != want || !Same(x, z))) ++differ;
      }
      const uint32_t op = rnd() % 10, u = rnd() % 6;
      if (op < 5) {
        const uint32_t got = BottomUp(m, n, u);
        if (got) live.push_back((got - 16 - kStart) / 16);
      } else if (op < 7 && !(empty && u == 0)) {
        const uint32_t got = TopDown(m, n, u, true);
        if (got) live.push_back((got - 16 - kStart) / 16);
      } else if (!live.empty()) {
        const size_t k = rnd() % live.size();
        Free(m, n, live[k]);
        live[k] = live.back(), live.pop_back();
      }
      unsound += !Sound(m, n);
    }
    std::printf("(h) %u states with the empty top cell alone, %u behind other free blocks, %u requests where the game's search "
                "differs\n", alone, behind, differ);
    CHECK(bad == 0 && unsound == 0);
    CHECK(alone > 0 && behind > 0 && differ > 0);
  }
  // (g) the hook (static): src/cpu_heap_topedge.h hooks sub_82C2F3E0 once, reads the switch before the original, calls it once,
  // marks its one skip; kernel_overrides.h includes it once, after cpu_heap_overflow.h; the equivalence tester lists it.
  if (argc > 1) {
    const std::string root = argv[1];
    // S115 SPLIT-4: each module = its header + its hooks part (tools\compile\hook_units.py moved the hooks there)
    const std::string hk = Slurp(root + "/src/cpu_heap_topedge.h") + Slurp(root + "/src/cpu_heap_topedge.hooks.cpp");
    const std::string ko = Slurp(root + "/src/kernel_overrides.h") + Slurp(root + "/src/kernel_overrides.hooks.cpp");
    const std::string pt = Slurp(root + "/tools/equiv/hook_passthrough.py");
    CHECK(!hk.empty() && !ko.empty() && !pt.empty());
    CHECK(Count(hk, "REX_HOOK_RAW(sub_82C2F3E0)") == 1);
    const size_t at = hk.find("REX_HOOK_RAW(sub_82C2F3E0)");
    const std::string body = at == std::string::npos ? std::string() : hk.substr(at);
    // GBF-4 (Jarrod 2026-12-02: "Apply always as a game bug level fix"): no switch is read; the fix runs before the original
    const size_t sw = body.find("te::Before(ctx, base)"), orig = body.find("__imp__sub_82C2F3E0(ctx, base);");
    CHECK(sw != std::string::npos && orig != std::string::npos && sw < orig);
    CHECK(Count(hk, "REXCVAR_GET(") == 0 && Count(hk, "GAME BUG FIX GBF-4") == 1);
    CHECK(Count(body, "__imp__sub_82C2F3E0(ctx, base);") == 1 && Count(body, "SKIP-ORIGINAL:") == 1);
    CHECK(Count(ko, "#include \"cpu_heap_topedge.h\"") == 1);
    CHECK(ko.find("#include \"cpu_heap_overflow.h\"") < ko.find("#include \"cpu_heap_topedge.h\""));
    CHECK(Count(pt, "'sub_82C2F3E0'") == 1);
    // the hook holds the lock of the heap it reads (S113 TOPEDGE review: a thread outside the thread table shares entry 0's heap word,
    // so the heap the hook reads need not be the one its caller locked): entered before the free list is read, left once after the
    // original, on the skip path too
    CHECK(Count(hk, "__imp__RtlEnterCriticalSection(ctx, base);") == 1 && Count(hk, "__imp__RtlLeaveCriticalSection(ctx, base);") == 1);
    CHECK(hk.find("__imp__RtlEnterCriticalSection(ctx, base);") < hk.find("TopCellFree(["));
    CHECK(Count(body, "te::After(ctx, base);") == 2);
  } else {
    std::printf("hook check SKIPPED: no repo root (tools\\tests\\cpu_heap_topedge_test.ps1 passes it)\n");
  }
  if (fails) {
    std::printf("cpu_heap_topedge_test: %d FAILED\n", fails);
    return 1;
  }
  std::printf("cpu_heap_topedge_test: all checks passed\n");
  return 0;
}
