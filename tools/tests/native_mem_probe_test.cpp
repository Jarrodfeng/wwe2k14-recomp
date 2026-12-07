// entry: wwe2k14::native_mem_probe::Answer
// Unit test for src/native_mem_probe_core.h (S112 MEMPROBE) + static checks of the hook. Build: clang++ -std=c++20 -I src
// tools/tests/native_mem_probe_test.cpp (tools\tests\native_mem_probe_test.ps1 does it and passes the repo root as argv[1]). 0 game runs.
// The reference is a page-for-page model of the SDK's top-down search (BaseHeap::AllocRange, thirdparty\rexglue-sdk-src\src\system\
// xmemory.cpp: the highest stride-aligned base whose pages are all free, inside [low_page, high_page]) driven by the S100 probe's own
// sequence (src\native_mem_probe.h Run: pass 1 kept blocks, the frees, pass 2 binary search), with the override's fast fail as a size
// limit. Answer must give the same two words on every random page map, range and limit.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>
#include "native_mem_probe_core.h"
namespace nmp = wwe2k14::native_mem_probe;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

// The SDK's search, top-down, as BaseHeap::AllocRange does it (state: 0 free). Returns the base page or -1; marks the pages.
struct Sim {
  std::vector<uint8_t> state;
  uint32_t low = 0, high = 0, stride = 16;
  uint64_t limit = UINT64_MAX;  // bytes: the fast fail
  uint32_t page_bytes = 4096;
  int64_t Alloc(uint32_t bytes) {
    if (bytes > limit) return -1;
    const uint32_t pc = (bytes + page_bytes - 1) / page_bytes;
    const uint32_t avail = high - low + 1;
    if (!pc || pc > avail) return -1;
    int64_t maxb = int64_t(high) + 1 - pc;
    maxb -= maxb % stride;
    for (int64_t b = maxb; b >= int64_t(low); b -= stride) {
      if (state[size_t(b)]) continue;
      bool taken = false;
      for (uint32_t p = uint32_t(b); p <= uint32_t(b) + pc - 1; ++p) {
        if (state[p]) {
          taken = true;
          if (pc > p) {
            b = -1;
          } else {
            b = int64_t(p) - pc;
            b -= b % stride;
            b += stride;
          }
          break;
        }
      }
      if (!taken) {
        for (uint32_t p = uint32_t(b); p < uint32_t(b) + pc; ++p) state[p] = 2;
        return b;
      }
    }
    return -1;
  }
  void Free(int64_t b, uint32_t bytes) {
    const uint32_t pc = (bytes + page_bytes - 1) / page_bytes;
    for (uint32_t p = uint32_t(b); p < uint32_t(b) + pc; ++p) state[p] = 0;
  }
};

// The S100 probe (native_mem_probe.h Run) on the model.
static nmp::Room Probe(Sim sim) {
  nmp::Room r;
  std::vector<std::pair<int64_t, uint32_t>> kept;
  uint32_t n1 = 0, n2 = 0;
  bool big_failed = false;
  while (n1 < 512) {
    const int64_t a = sim.Alloc(0x100000u);
    if (a < 0) { big_failed = true; break; }
    kept.push_back({a, 0x100000u});
    ++n1;
  }
  if (big_failed) {
    while (n2 < 16) {
      const int64_t a = sim.Alloc(0x10000u);
      if (a < 0) { r.counted = ((n1 << 4) + n2) << 16; break; }
      kept.push_back({a, 0x10000u});
      ++n2;
    }
  }
  for (auto& k : kept) sim.Free(k.first, k.second);
  uint32_t good = 0, lo = 1, hi = 481u * 16u;
  while (lo <= hi) {
    const uint32_t mid = lo + (hi - lo) / 2;
    const int64_t a = sim.Alloc(mid * 0x10000u);
    if (a >= 0) { sim.Free(a, mid * 0x10000u); good = mid; lo = mid + 1; } else { hi = mid - 1; }
  }
  r.largest = good * 0x10000u;
  return r;
}

static std::vector<nmp::FreeRun> Runs(const std::vector<uint8_t>& st) {
  std::vector<nmp::FreeRun> out;
  for (uint32_t p = 0; p < st.size();) {
    if (st[p]) { ++p; continue; }
    uint32_t q = p;
    while (q + 1 < st.size() && !st[q + 1]) ++q;
    out.push_back({p, q});
    p = q + 1;
  }
  return out;
}

static nmp::Room Fast(const Sim& sim) {
  nmp::Shape s;
  s.low_page = sim.low;
  s.high_page = sim.high;
  s.stride = 0x10000u / sim.page_bytes;
  s.unit_pages = 0x10000u / sim.page_bytes;
  s.mb_pages = 0x100000u / sim.page_bytes;
  s.big_reaches = 0x100000u <= sim.limit;
  s.small_reaches = 0x10000u <= sim.limit;
  s.max_units = uint32_t(std::min<uint64_t>(nmp::kMaxSearchUnits, sim.limit / 0x10000u));
  const auto runs = Runs(sim.state);
  return nmp::Answer(s, runs.data(), runs.size());
}

static std::string Slurp(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

int main(int argc, char** argv) {
  // (a) hand cases: an empty 6.5 MB window (the attire window size of the report, 0x680000 = 1664 pages of 4 KB)
  {
    Sim sim;
    sim.state.assign(4096, 0);
    sim.low = 1024, sim.high = 1024 + 1664;  // the SDK's high page is inclusive and rounded up: one page past the window
    const nmp::Room a = Probe(sim), b = Fast(sim);
    CHECK(a.largest == b.largest && a.counted == b.counted);
    CHECK(b.largest == 0x680000u);  // 104 units: the window, aligned
  }
  // (b) a full range: every request fails, both words 0
  {
    Sim sim;
    sim.state.assign(2048, 1);
    sim.low = 16, sim.high = 1500;
    const nmp::Room a = Probe(sim), b = Fast(sim);
    CHECK(a.largest == 0 && a.counted == 0 && b.largest == 0 && b.counted == 0);
  }
  // (c) random maps: page runs of random lengths, random ranges, the fast fail on and off, 4 KB and 64 KB pages
  std::mt19937 rng(20261205u);
  int cases = 0;
  for (int t = 0; t < 4000; ++t) {
    Sim sim;
    sim.page_bytes = (t % 5 == 4) ? 0x10000u : 0x1000u;
    sim.stride = 0x10000u / sim.page_bytes;
    const uint32_t pages = (sim.page_bytes == 0x1000u) ? 2048u + rng() % 12000u : 256u + rng() % 800u;
    sim.state.assign(pages, 0);
    const uint32_t fill = rng() % 100;  // percent used
    for (uint32_t p = 0; p < pages;) {
      const uint32_t len = 1 + rng() % ((rng() % 4 == 0) ? 600u : 40u);
      const uint8_t used = (rng() % 100) < fill ? 1 : 0;
      for (uint32_t q = p; q < pages && q < p + len; ++q) sim.state[q] = used;
      p += len;
    }
    uint32_t a = rng() % pages, b = rng() % pages;
    if (a > b) std::swap(a, b);
    a = a / sim.stride * sim.stride;  // the SDK's low end is aligned up to 64 KB
    if (a > b) continue;
    sim.low = a, sim.high = b;
    if (rng() % 3 == 0) sim.limit = uint64_t(b - a + 1) * sim.page_bytes + 0x10000u + sim.page_bytes + 0x10000u;
    if (rng() % 7 == 0) sim.limit = 0x8000u + rng() % 0x200000u;  // small limits: pass 1 refused before the search
    const nmp::Room x = Probe(sim), y = Fast(sim);
    ++cases;
    if (x.largest != y.largest || x.counted != y.counted) {
      std::printf("MISMATCH case %d: pages %u range %u..%u limit %llu: probe %08X/%08X answer %08X/%08X\n", t, pages, a, b,
                  (unsigned long long)sim.limit, x.largest, x.counted, y.largest, y.counted);
      ++fails;
      if (fails > 5) break;
    }
  }
  std::printf("random cases compared: %d\n", cases);
  // (d) the hook: the ranged probe answers from the table first, the allocating search stays the fallback, the unranged one keeps Run
  if (argc > 1) {
    const std::string root = argv[1];
    // S115 SPLIT-3: the hooks are in native_mem_probe.hooks.cpp (tools\compile\hook_units.py); the module = header + part
    const std::string hook = Slurp(root + "/src/native_mem_probe.h") + Slurp(root + "/src/native_mem_probe.hooks.cpp");
    CHECK(hook.find("#include \"native_mem_probe_room.h\"") != std::string::npos);
    const size_t ranged = hook.find("REX_HOOK_RAW(sub_8225ED80)");
    const size_t unranged = hook.find("REX_HOOK_RAW(sub_8225EB58)");
    CHECK(ranged != std::string::npos && unranged != std::string::npos);
    if (ranged != std::string::npos) {
      const std::string body = hook.substr(ranged);
      CHECK(body.find("RunFromTable(ctx, base, p)") != std::string::npos);
      CHECK(body.find("RunFromTable(ctx, base, p)") < body.find("::Run(ctx, base, p)"));
    }
    if (unranged != std::string::npos && ranged != std::string::npos && unranged < ranged) {
      const std::string body = hook.substr(unranged, ranged - unranged);
      CHECK(body.find("RunFromTable") == std::string::npos);
    }
  } else {
    std::printf("hook checks SKIPPED: no repo root (tools\\tests\\native_mem_probe_test.ps1 passes it)\n");
  }
  std::printf(fails ? "native_mem_probe_test: %d FAILED\n" : "native_mem_probe_test: all passed\n", fails);
  return fails ? 1 : 0;
}
