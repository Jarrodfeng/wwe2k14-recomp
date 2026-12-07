// entry: wwe2k14::mem_unbound::Decide
// Unit test for src/mem_unbound_core.h (S113 CPUOUT) + static checks of the boot step and its dispatch. Build: clang++ -std=c++20 -I src
// tools/tests/mem_unbound_test.cpp (tools\tests\mem_unbound_test.ps1 does it and passes the repo root and the guest image). 0 game runs.
// The twin: the game's seven pair tables (each table's ids in the game's order, ids 22..42 at the game's sizes from mem_plan_core.h's
// kTables, sizes of our own elsewhere, the 22..43 re-cut tables summing to the boot table's 22..43 as the game's do) and the config block.
// On it and on the real image: the unbound plan writes only the two config words without the squeeze; with it, every row but the exempt
// ones is divided (boot up, mode down) and every layout the game cuts from the tables still fits (heap 55 / window 55 and the re-cut
// rests never negative, the 22..43 re-cuts inside the boot layout's 22..43).
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "mem_unbound_core.h"
namespace mub = wwe2k14::mem_unbound;
namespace mpl = wwe2k14::mem_plan;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

struct Mem {
  std::map<uint32_t, uint32_t> w;
  bool Rd(uint32_t a, uint32_t* v) const {
    const auto it = w.find(a);
    if (it == w.end()) return false;
    *v = it->second;
    return true;
  }
};
static const uint32_t kCfg = 0x8392479Cu;
static const uint32_t kBootHeaps = 0x83625BF8u, kD70 = 0x83625D70u, kE28 = 0x83625E28u, kEE0 = 0x83625EE0u, kF78 = 0x83625F78u;
static const uint32_t kBootWins = 0x83626020u, kCawWins = 0x83626190u;

static std::vector<uint32_t> Ids(uint32_t addr) {
  std::vector<uint32_t> v;
  if (addr == kBootHeaps) {
    for (uint32_t k = 0; k <= 44; ++k) v.push_back(k);
    v.push_back(54);
  } else if (addr == kD70 || addr == kE28) {
    for (uint32_t k = 22; k <= 44; ++k) v.push_back(k);
  } else if (addr == kEE0 || addr == kF78) {
    v = {14, 22, 23, 27, 34, 35, 39, 21, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53};
  } else if (addr == kBootWins) {
    for (uint32_t k = 0; k <= 20; ++k) v.push_back(k);
    for (uint32_t k = 22; k <= 44; ++k) v.push_back(k);
    v.push_back(54);
  } else if (addr == kCawWins) {
    v = {14, 22, 23, 27, 34, 35, 39};
    for (uint32_t k = 44; k <= 53; ++k) v.push_back(k);
  }
  return v;
}
static const mpl::Table& T(uint32_t addr) {
  for (const mpl::Table& t : mpl::kTables)
    if (t.addr == addr) return t;
  std::printf("no table 0x%08X\n", addr);
  return mpl::kTables[0];
}
static uint32_t GameKb(uint32_t addr, uint32_t id) {
  return id >= mpl::kIdFirst && id < mpl::kIdFirst + mpl::kIdCount ? T(addr).game_kb[id - mpl::kIdFirst] : 0;
}
static uint32_t OwnKb(uint32_t addr, uint32_t id) {
  if (id == 44 && (addr == kBootHeaps || addr == kD70 || addr == kE28)) return 0;
  if (id == 43 && (addr == kD70 || addr == kE28)) {
    uint32_t freed = 0;
    for (uint32_t i = 0; i < mpl::kIdCount; ++i) freed += T(kBootHeaps).game_kb[i] - T(addr).game_kb[i];
    return 4000 + freed;
  }
  if (id == 43) return 4000;
  return 100 + id + (addr & 0xFF);
}
static Mem GameLike() {
  Mem m;
  for (const mpl::Table& t : mpl::kTables) {
    const std::vector<uint32_t> ids = Ids(t.addr);
    for (uint32_t k = 0; k < ids.size(); ++k) {
      const uint32_t id = ids[k];
      const bool planned = id >= mpl::kIdFirst && id < mpl::kIdFirst + mpl::kIdCount;
      m.w[t.addr + 8 * k] = id;
      m.w[t.addr + 8 * k + 4] = planned ? GameKb(t.addr, id) : OwnKb(t.addr, id);
    }
  }
  m.w[kCfg + mpl::kBlockWord] = mpl::kGameBlock;
  m.w[kCfg + mpl::kSpanWord] = mpl::kGameSpan;
  return m;
}
static auto RdOf(Mem& m) {
  return [&m](uint32_t a, uint32_t* v) { return m.Rd(a, v); };
}
static auto WrOf(Mem& m) {
  return [&m](uint32_t a, uint32_t v) { m.w[a] = v; };
}
// The KB of id `id` in table `addr` by the table's own id words (0 when absent), and the sum of ids lo..hi.
static uint32_t Kb(const Mem& m, uint32_t addr, uint32_t id) {
  const mpl::Table& t = T(addr);
  for (uint32_t k = 0; k < t.pairs; ++k)
    if (m.w.at(addr + 8 * k) == id) return m.w.at(addr + 8 * k + 4);
  return 0;
}
static int64_t Sum(const Mem& m, uint32_t addr, uint32_t lo, uint32_t hi) {
  int64_t s = 0;
  for (uint32_t id = lo; id <= hi; ++id) s += Kb(m, addr, id);
  return s;
}
// The layouts the game cuts (KB), with the block and the span given: every rest must stay >= 0 and the 22..43 re-cuts inside the boot
// layout's 22..43 (the cut rules: docs\research\s110\REPLAN.md section 1).
static bool LayoutsFit(const Mem& m, int64_t block_kb, int64_t span_kb) {
  bool ok = block_kb - Sum(m, kBootHeaps, 0, 54) >= 0;                              // heap 55
  for (const uint32_t t : {kEE0, kF78}) ok = ok && Sum(m, kBootHeaps, 14, 54) - Sum(m, t, 14, 53) >= 0;   // Create a Superstar heap 54
  for (const uint32_t t : {kD70, kE28}) ok = ok && Sum(m, kBootHeaps, 22, 43) - Sum(m, t, 22, 43) >= 0;   // 22..43 re-cuts
  ok = ok && span_kb - Sum(m, kBootWins, 0, 54) >= 0;                               // window 55
  ok = ok && span_kb - Sum(m, kBootWins, 0, 13) - Sum(m, kCawWins, 14, 53) >= 0;     // Create a Superstar window 54
  return ok;
}
// Every row squeezed by the rule (boot up, mode down) or, for an exempt row, left at the game's size; ids untouched.
static void CheckSqueezed(const Mem& before, const Mem& after, uint32_t n) {
  for (const mpl::Table& t : mpl::kTables) {
    for (uint32_t k = 0; k < t.pairs; ++k) {
      const uint32_t id = before.w.at(t.addr + 8 * k), kb = before.w.at(t.addr + 8 * k + 4), now = after.w.at(t.addr + 8 * k + 4);
      CHECK(after.w.at(t.addr + 8 * k) == id);
      const bool exempt = mub::Exempt(t.kind, t.boot, id);
      const uint32_t want = exempt ? kb : t.boot ? (kb + n - 1) / n : kb / n;
      if (now != want) std::printf("table 0x%08X id %u: %u KB, want %u\n", t.addr, id, now, want);
      CHECK(now == want);
    }
  }
}
static std::string Slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  std::string s = ss.str();
  for (size_t r; (r = s.find('\r')) != std::string::npos;) s.erase(r, 1);
  return s;
}
static size_t Count(const std::string& s, const std::string& what) {
  size_t n = 0;
  for (size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + 1)) ++n;
  return n;
}

int main(int argc, char** argv) {
  const std::string root = argc > 1 ? argv[1] : ".";
  // (a) no squeeze: the plan writes the two config words only (the 64 KB stub, pool 1 = [0x01C00000, 0x1FC00000))
  {
    Mem m = GameLike();
    const Mem before = m;
    const mub::Plan p = mub::Decide(RdOf(m), kCfg, 0);
    CHECK(p.ok && p.words == 0 && p.exempt == 0);
    CHECK(m.w == before.w);  // Decide writes nothing
    CHECK(p.block_bytes == 0x0BD00000u && p.span_from == 0x10400000u && p.span_to == 0x1E000000u);
    mub::Write(WrOf(m), kCfg, p);
    size_t changed = 0;
    for (const auto& [a, v] : before.w)
      if (m.w.at(a) != v) ++changed;
    CHECK(changed == 2 && m.w.size() == before.w.size());
    CHECK(m.w.at(kCfg + mpl::kBlockWord) == 0x10000u && m.w.at(kCfg + mpl::kSpanWord) == 0x1E000000u);
    CHECK(mpl::kSpanTop - m.w.at(kCfg + mpl::kSpanWord) == mub::kPoolFloor);
    CHECK(LayoutsFit(m, int64_t(p.block_bytes) >> 10, int64_t(p.span_to) >> 10));
    CHECK(!mub::Decide(RdOf(m), kCfg, 0).ok);  // a second call: the config words are no longer the game's
    CHECK(mub::DescribeSqueeze(p) == "off");
  }
  // (b) squeeze 4 and 37: every row by the rule, the exempt rows at the game's size, the layouts still fit
  for (const uint32_t n : {4u, 37u}) {
    Mem m = GameLike();
    const Mem before = m;
    const mub::Plan p = mub::Decide(RdOf(m), kCfg, n);
    CHECK(p.ok && p.squeeze == n);
    mub::Write(WrOf(m), kCfg, p);
    CheckSqueezed(before, m, n);
    CHECK(Kb(m, kBootHeaps, 13) == Kb(before, kBootHeaps, 13) && Kb(m, kBootHeaps, 43) == 4000);  // heap 13 at the game's size (HANGSQZ)
    CHECK(Kb(m, kBootHeaps, 2) == Kb(before, kBootHeaps, 2) && Kb(m, kBootHeaps, 3) == (Kb(before, kBootHeaps, 3) + n - 1) / n);  // SQZCRASH
    CHECK(Kb(m, kD70, 43) == Kb(before, kD70, 43) / n);  // the re-cut tables' heap 43 squeezed (it takes their zero rows)
    CHECK(Kb(m, kBootWins, 22) == 6656 && Kb(m, kBootWins, 33) == 6656 && Kb(m, kBootWins, 54) == Kb(before, kBootWins, 54));
    CHECK(Kb(m, kCawWins, 23) == 6656 && Kb(m, kBootWins, 34) == (864 + n - 1) / n);
    CHECK(Kb(m, kBootHeaps, 22) == (1088 + n - 1) / n && Kb(m, kEE0, 34) == 1152 / n);
    CHECK(p.exempt == 3 + 12 + 1 + 3);  // boot heaps 2, 13, 43; boot windows 22..33, 54; Create a Superstar windows 22, 23, 27
    CHECK(LayoutsFit(m, int64_t(p.block_bytes) >> 10, int64_t(p.span_to) >> 10));
  }
  // (c) planted faults: nothing decided, nothing written
  {
    std::vector<Mem> bad;
    Mem a = GameLike();
    a.w[kCfg + mpl::kBlockWord] = 0x0D070000u;  // the S110 plan already applied
    bad.push_back(a);
    Mem b = GameLike();
    b.w.erase(kCfg + mpl::kSpanWord);
    bad.push_back(b);
    Mem c = GameLike();
    c.w[kBootWins + 8 * 30 + 4] += 1;  // a planned row changed (boot windows pair 30 = id 31)
    bad.push_back(c);
    Mem d = GameLike();
    d.w.erase(kCawWins + 8 * (T(kCawWins).pairs - 1) + 4);  // an unreadable word (read only by the squeeze walk)
    for (Mem& m : bad) {
      const Mem before = m;
      CHECK(!mub::Decide(RdOf(m), kCfg, 4).ok);
      CHECK(m.w == before.w);
    }
    CHECK(mub::Decide(RdOf(d), kCfg, 0).ok);   // without the squeeze the unread word does not matter
    CHECK(!mub::Decide(RdOf(d), kCfg, 4).ok);
  }
  // (d) FixSpan: a full grant is left alone; a short one gets the range asked
  {
    Mem g = GameLike();
    const mub::Plan p = mub::Decide(RdOf(g), kCfg, 0);
    Mem m;
    m.w[mpl::kSpanGranted] = 0x1E000000u;
    m.w[mub::kPoolEnd] = 0x1FC00000u;
    const Mem full = m;
    CHECK(!mub::FixSpan(RdOf(m), WrOf(m), p) && m.w == full.w);
    m.w[mpl::kSpanGranted] = 0;
    m.w[mub::kPoolEnd] = 0x01C00000u;
    CHECK(mub::FixSpan(RdOf(m), WrOf(m), p));
    CHECK(m.w.at(mpl::kSpanGranted) == 0x1E000000u && m.w.at(mub::kPoolEnd) == 0x1FC00000u);
  }
  CHECK(mub::SqueezeOf(0) == 0 && mub::SqueezeOf(1) == 0 && mub::SqueezeOf(-5) == 0 && mub::SqueezeOf(4) == 4);
  CHECK(mub::SqueezeOf(int64_t(1) << 40) == mub::kMaxSqueeze);
  CHECK(mub::Squeezed(1, 4, true) == 1 && mub::Squeezed(1, 4, false) == 0 && mub::Squeezed(0, 4, true) == 0 && mub::Squeezed(9, 0, true) == 9);
  // (e) the dispatch: ONE hook of sub_8225F0F0 (src\mem_plan.h) runs the unbound step first and the console path only when it says no;
  //     the step takes the virtual block before it writes, and writes before the original; kernel_overrides.h includes the hook once
  {
    const std::string hk = Slurp(root + "/src/mem_plan.h") + Slurp(root + "/src/mem_plan.hooks.cpp"), ub = Slurp(root + "/src/mem_unbound.h");   // S115 SPLIT-4: header + hooks part
    CHECK(Count(hk, "REX_HOOK_RAW(sub_8225F0F0)") == 1 && Count(ub, "REX_HOOK_RAW(") == 0);
    CHECK(Count(hk, "#include \"mem_unbound.h\"") == 1);
    const size_t boot = hk.find("if (wwe2k14::mem_unbound::Boot(ctx, base)) return;");
    CHECK(boot != std::string::npos && boot < hk.find("__imp__sub_8225F0F0(ctx, base);"));
    CHECK(Count(ub, "__imp__sub_8225F0F0(ctx, base);") == 1);
    const size_t alloc = ub.find("heap->Alloc(plan.block_bytes"), write = ub.find("Write(wr, cfg, plan);"),
                 call = ub.find("__imp__sub_8225F0F0(ctx, base);"), put = ub.find("mp::St32(base, out, block);");
    CHECK(alloc != std::string::npos && write != std::string::npos && put != std::string::npos);
    CHECK(alloc < write && write < call && call < put);
    CHECK(Count(Slurp(root + "/src/kernel_overrides.h"), "#include \"mem_plan.h\"") == 1);
  }
  // (f) the REAL image (argv[2] = out\harness\index\image.bin, the guest image as loaded at 0x82000000; a local build artefact): the
  //     seven tables read from it, the plan decided on them, and the squeezed layouts cut with the game's real sizes
  if (argc > 2) {
    std::ifstream f(argv[2], std::ios::binary);
    const std::string img((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const auto be32 = [&img](uint32_t a, uint32_t* v) {
      if (a < 0x82000000u || uint64_t(a - 0x82000000u) + 4 > img.size()) return false;
      const auto* q = reinterpret_cast<const unsigned char*>(img.data() + (a - 0x82000000u));
      *v = (uint32_t(q[0]) << 24) | (uint32_t(q[1]) << 16) | (uint32_t(q[2]) << 8) | uint32_t(q[3]);
      return true;
    };
    Mem m;
    bool read_all = !img.empty();
    for (const mpl::Table& t : mpl::kTables)
      for (uint32_t k = 0; k < 2 * t.pairs && read_all; ++k) {
        uint32_t v = 0;
        read_all = be32(t.addr + 4 * k, &v);
        m.w[t.addr + 4 * k] = v;
      }
    CHECK(read_all);
    if (read_all) {
      m.w[kCfg + mpl::kBlockWord] = mpl::kGameBlock;  // run-time words (sub_827FE8A8 +12C / +108), the game's constants
      m.w[kCfg + mpl::kSpanWord] = mpl::kGameSpan;
      CHECK(LayoutsFit(m, mpl::kGameBlock >> 10, mpl::kGameSpan >> 10));  // the game's own layouts fit (the check's control)
      CHECK(Kb(m, kBootHeaps, 13) == 11264);                              // the loader's heap (MEMPLAN B1)
      for (const uint32_t n : {2u, 4u, 16u, 1000u}) {
        Mem s = m;
        const mub::Plan p = mub::Decide(RdOf(s), kCfg, n);
        CHECK(p.ok);
        mub::Write(WrOf(s), kCfg, p);
        CheckSqueezed(m, s, n);
        CHECK(LayoutsFit(s, int64_t(p.block_bytes) >> 10, int64_t(p.span_to) >> 10));
        CHECK(Kb(s, kBootHeaps, 13) == 11264 && Kb(s, kBootHeaps, 43) == Kb(m, kBootHeaps, 43));  // heap 13 at the game's size (HANGSQZ)
        CHECK(Kb(s, kBootHeaps, 2) == 11264);  // SQZCRASH: the command-list buffers are sized from heap 2's room (sub_827E2108)
      }
      if (!fails) std::printf("image check: 7 tables read from the image; squeezed by 2 / 4 / 16 / 1000, every layout still fits\n");
    }
  } else {
    std::printf("image check SKIPPED: no image path (tools\\tests\\mem_unbound_test.ps1 passes out\\harness\\index\\image.bin)\n");
  }
  if (fails) {
    std::printf("MEM UNBOUND UNIT FAILED: %d\n", fails);
    return 1;
  }
  std::printf("MEM UNBOUND UNIT PASSED\n");
  return 0;
}
