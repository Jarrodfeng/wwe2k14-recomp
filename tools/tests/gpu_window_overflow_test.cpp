// entry: wwe2k14::gpu_window_overflow::PoolRange
// Unit test for src/gpu_window_overflow_core.h (S113 GPUGROW) + static checks of the hook. Build: clang++ -std=c++20 -I src
// tools/tests/gpu_window_overflow_test.cpp (tools\tests\gpu_window_overflow_test.ps1 does it and passes the repo root as argv[1]).
// 0 game runs. The decodes are the listing's (sub_8225F650, sub_8225EA80, sub_8225F2F8; GPUGROW.md "What I read"); the static checks
// pin the hook's shape: the switch-off path is the original alone, the window is always tried first, the window try is flagged for the
// failure log, one hook of sub_8225F650 in src, kernel_overrides.h includes it once.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include "gpu_window_overflow_core.h"
namespace gwo = wwe2k14::gpu_window_overflow;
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
  // (a) the request id: the attrs' second byte
  CHECK(gwo::IdOf(0x80220000u) == 0x22u && gwo::IdOf(0xFFFFFFFFu) == 0xFFu && gwo::IdOf(0x8000FFFFu) == 0u);
  // (b) the alignment (sub_8225EA80): 1 << f for f = attrs bits 24..27 in 2..15, 4096 for 0 and 1 (f 12 is 4096 both ways)
  CHECK(gwo::AlignOf(0x80000000u) == 4096u && gwo::AlignOf(0x81000000u) == 4096u);
  for (uint32_t f = 2; f < 16; ++f) CHECK(gwo::AlignOf(0x80000000u | (f << 24)) == (1u << f));
  CHECK(gwo::AlignOf(0xF0FFFFFFu) == 4096u);  // only bits 24..27 count
  // (c) the protect word: rotl(attrs, 6) & 12 = attrs bits 28..29 times 4
  CHECK(gwo::ProtectWordOf(0x80000000u) == 0x835DDB3Cu);
  CHECK(gwo::ProtectWordOf(0x90000000u) == 0x835DDB40u);
  CHECK(gwo::ProtectWordOf(0xA0000000u) == 0x835DDB44u);
  CHECK(gwo::ProtectWordOf(0xB0000000u) == 0x835DDB48u);
  CHECK(gwo::ProtectWordOf(0xCFFFFFFFu) == 0x835DDB3Cu);  // bits 30, 31 and 0..27 do not move it
  for (uint32_t a = 0; a < 16; ++a) {  // the rotate form itself, on every top nibble
    const uint32_t attrs = (a << 28) | 0x00ABCDEFu;
    const uint32_t rot = (attrs << 6) | (attrs >> 26);
    CHECK(gwo::ProtectWordOf(attrs) == 0x835DDB3Cu + (rot & 12u));
  }
  // (d) the zeroing: bit 30 off = none; bits 28..29 == 1 = the plain memset, else the vector one (rotl(attrs, 4) & 3)
  CHECK(gwo::ZeroOf(0x80000000u) == gwo::Zero::kNone && gwo::ZeroOf(0xB0000000u) == gwo::Zero::kNone);
  CHECK(gwo::ZeroOf(0xC0000000u) == gwo::Zero::kVector);
  CHECK(gwo::ZeroOf(0xD0000000u) == gwo::Zero::kPlain);
  CHECK(gwo::ZeroOf(0xE0000000u) == gwo::Zero::kVector && gwo::ZeroOf(0xF0000000u) == gwo::Zero::kVector);
  for (uint32_t a = 0; a < 16; ++a) {
    const uint32_t attrs = (a << 28) | 0x00123456u;
    const uint32_t rot = (attrs << 4) | (attrs >> 28);
    const gwo::Zero want = !(attrs & 0x40000000u) ? gwo::Zero::kNone : (rot & 3u) != 1u ? gwo::Zero::kVector : gwo::Zero::kPlain;
    CHECK(gwo::ZeroOf(attrs) == want);
  }
  // (e) the pool range: window 55's convention (max = start + size); the boot span 0x0F800000 + 0x10400000 ends at 0x1FC00000
  {
    const gwo::Range r = gwo::PoolRange(0x0F800000u, 0x10400000u);
    CHECK(r.ok && r.lo == 0x0F800000u && r.hi == 0x1FC00000u);
    const gwo::Range grown = gwo::PoolRange(0x01000000u, 0x1EC00000u);  // a pool grown downward (lane CPUOUT): read, never assumed
    CHECK(grown.ok && grown.lo == 0x01000000u && grown.hi == 0x1FC00000u);
    CHECK(!gwo::PoolRange(0x0F800000u, 0).ok);              // not cut yet
    CHECK(!gwo::PoolRange(0x1FC00000u, 0x00800000u).ok);    // past the 29-bit physical range
    CHECK(gwo::PoolRange(0x1FC00000u, 0x00400000u).ok);     // ends exactly at 512 MB
    CHECK(!gwo::PoolRange(0x20000000u, 0x1000u).ok);
    CHECK(!gwo::PoolRange(0xFFFFF000u, 0x2000u).ok);        // no wrap
  }
  // (f) the address check (+AC): the 29-bit address against the pool's start, whatever view the block is in
  CHECK(gwo::Accept(0xAF800000u, 0x0F800000u) && gwo::Accept(0xBFBF0000u, 0x0F800000u) && gwo::Accept(0x1F000000u, 0x0F800000u));
  CHECK(!gwo::Accept(0xA0100000u, 0x0F800000u) && !gwo::Accept(0, 0x0F800000u) && !gwo::Accept(0, 0));
  // (g) one line per window
  {
    gwo::Seen s;
    CHECK(s.Mark(34) && !s.Mark(34) && s.Mark(35) && s.Mark(0) && !s.Mark(0));
    CHECK(s.Mark(63) && !s.Mark(70) && !s.Mark(0xFFFFFFFFu));  // ids above 63 share the last slot
  }
  // (h) the hook's shape (argv[1] = the repo root)
  if (argc > 1) {
    const std::string root = argv[1];
    const std::string hk = Slurp(root + "/src/gpu_window_overflow.h") + Slurp(root + "/src/gpu_window_overflow.hooks.cpp");   // S115 SPLIT-4: header + hooks part
    CHECK(!hk.empty());
    CHECK(Count(hk, "REX_HOOK_RAW(sub_8225F650)") == 1);
    CHECK(Count(hk, "__imp__sub_8225F650(ctx, base);") == 2);
    CHECK(Count(hk, "REXCVAR_DECLARE(bool, wwe2k14_mem_unbound);") == 1);
    const size_t gate = hk.find("if (!REXCVAR_GET(wwe2k14_mem_unbound)) {");
    const size_t off_call = hk.find("__imp__sub_8225F650(ctx, base);");
    const size_t flag_on = hk.find("gwo::t_window_try = true;");
    const size_t on_call = hk.rfind("__imp__sub_8225F650(ctx, base);");
    const size_t flag_off = hk.find("gwo::t_window_try = false;");
    const size_t held = hk.find("if (ctx.r3.u32) return;");
    const size_t pool = hk.find("sub_822616C0(ctx, base);");
    CHECK(gate != std::string::npos && off_call != std::string::npos && flag_on != std::string::npos && flag_off != std::string::npos &&
          held != std::string::npos && pool != std::string::npos);
    CHECK(gate < off_call && off_call < flag_on && flag_on < on_call && on_call < flag_off && flag_off < held && held < pool);
    CHECK(Count(hk, "REXLOG_") == 1);  // one line, the first overflow of a window
    const std::string ko = Slurp(root + "/src/kernel_overrides.h") + Slurp(root + "/src/kernel_overrides.hooks.cpp") +
                           Slurp(root + "/src/kernel_alloc.cpp");  // S115 LONGPOLE: the override's body is that unit's
    CHECK(Count(ko, "#include \"gpu_window_overflow.h\"") == 1);
    CHECK(Count(ko, "#include \"mem_plan.h\"") == 1);
    CHECK(Count(ko, "!gpu_window_overflow::t_window_try") == 2);  // the REAL-failure line and the failure streak
    CHECK(Count(ko, "if (!gpu_window_overflow::t_window_try) ++g_phys_alloc_failure_streak;") == 1);
    CHECK(ko.find("#include \"gpu_window_overflow.h\"") < ko.find("MmAllocatePhysicalMemoryExOverride("));
    // one hook of sub_8225F650 in our code
    int hooks = 0;
    for (const auto& e : std::filesystem::recursive_directory_iterator(root + "/src")) {
      if (!e.is_regular_file()) continue;
      const std::string ext = e.path().extension().string();
      if (ext != ".h" && ext != ".cpp" && ext != ".inc") continue;
      hooks += Count(Slurp(e.path().string()), "REX_HOOK_RAW(sub_8225F650)");
    }
    CHECK(hooks == 1);
  } else {
    std::printf("hook checks SKIPPED: no repo root (tools\\tests\\gpu_window_overflow_test.ps1 passes it)\n");
  }
  if (fails) {
    std::printf("GPU WINDOW OVERFLOW UNIT FAILED: %d\n", fails);
    return 1;
  }
  std::printf("GPU WINDOW OVERFLOW UNIT PASSED\n");
  return 0;
}
