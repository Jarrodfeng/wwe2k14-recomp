# Session 73: src\dynamic_res.h's controller on made-up frame times (dynres_test.cpp), built on the PC with clang
# against shims of rex/cvar.h and rex/logging.h. Seconds; no game run.
#   pwsh -File tools\android\cpu_semantics\run_dynres_test.ps1
$ErrorActionPreference = 'Stop'
$R = Split-Path (Split-Path (Split-Path $PSScriptRoot))
. "$R\tools\env.ps1"
$d = Join-Path $R 'out\android\cpu_semantics\dynres'
New-Item -ItemType Directory -Force "$d\shim\rex" | Out-Null
Set-Content -Encoding ascii "$d\shim\rex\cvar.h" @'
#pragma once
// Session 73 test shim: just enough of rex/cvar.h for src/dynamic_res.h and src/frame_word.h.
#include <map>
#include <string>
namespace rex::cvar {
inline std::map<std::string, std::string>& Flags() { static std::map<std::string, std::string> m; return m; }
inline std::string GetFlagByName(const std::string& n) { auto it = Flags().find(n); return it == Flags().end() ? "" : it->second; }
inline void SetFlagByName(const std::string& n, const std::string& v) { Flags()[n] = v; }
}
struct ShimRange { ShimRange range(int, int) const { return *this; } };
#define REXCVAR_DEFINE_BOOL(name, def, cat, desc) inline bool cvar_##name = def
#define REXCVAR_DEFINE_INT32(name, def, cat, desc) inline int cvar_##name = def; inline ShimRange shim_##name = ShimRange{}
#define REXCVAR_DEFINE_DOUBLE(name, def, cat, desc) inline double cvar_##name = def
#define REXCVAR_GET(name) cvar_##name
// S110 CVARSHARD: the header only DECLARES its cvars now (the definitions are in src/cvars/cvars_<n>.cpp); the shim holds each one's default (as the shard defines it)
#define REXCVAR_DECLARE(type, name) inline type cvar_##name = SHIM_DEFAULT_##name
#define SHIM_DEFAULT_wwe2k14_dynamic_res false
#define SHIM_DEFAULT_wwe2k14_dynamic_res_min_percent 60
#define SHIM_DEFAULT_wwe2k14_dynamic_res_owned true
#define SHIM_DEFAULT_wwe2k14_dynamic_res_target_ms 0.0
#define SHIM_DEFAULT_wwe2k14_android_perf_hint_work true
'@
Set-Content -Encoding ascii "$d\shim\rex\logging.h" @'
#pragma once
#include <fmt/format.h>
#include <cstdio>
#define REXLOG_INFO(...) std::printf("  log: %s\n", fmt::format(__VA_ARGS__).c_str())
'@
$fmt = Join-Path $R 'thirdparty\rexglue-sdk-src\thirdparty\fmt\include'
if (-not (Test-Path $fmt)) { $fmt = Join-Path $R '..\..\..\thirdparty\rexglue-sdk-src\thirdparty\fmt\include' }  # (a worktree under out\wt has no thirdparty)
& clang++ -std=c++20 -O1 -DFMT_HEADER_ONLY -I "$d\shim" -I $fmt (Join-Path $PSScriptRoot 'dynres_test.cpp') -o "$d\dynres_test.exe"
if ($LASTEXITCODE) { throw 'build failed' }
& "$d\dynres_test.exe" (Join-Path $PSScriptRoot 'fixtures')
$dynres = $LASTEXITCODE
# Session 95: the performance hint's createSession retry plan against a faked create.
& clang++ -std=c++20 -O1 (Join-Path $PSScriptRoot 'perf_hint_retry_test.cpp') -o "$d\perf_hint_retry_test.exe"
if ($LASTEXITCODE) { throw 'retry test build failed' }
& "$d\perf_hint_retry_test.exe"
$retry = $LASTEXITCODE
# S115 HEATCLOCK: src\perf_hint_work.h's reported work (the frame less its vblank-tick wait, at least the render host's CPU).
& clang++ -std=c++20 -O1 -I "$d\shim" (Join-Path $PSScriptRoot 'perf_hint_work_test.cpp') -o "$d\perf_hint_work_test.exe"
if ($LASTEXITCODE) { throw 'perf_hint_work test build failed' }
& "$d\perf_hint_work_test.exe"
exit ($dynres -bor $retry -bor $LASTEXITCODE)
