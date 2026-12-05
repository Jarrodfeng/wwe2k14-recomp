# S112 MEMPROBE: builds and runs tools\tests\native_mem_probe_test.cpp (src\native_mem_probe_core.h Answer against a page-for-page
# model of the SDK's top-down search driven by the S100 probe's own sequence; static checks of the hook in src\native_mem_probe.h).
# 0 game runs.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\native_mem_probe_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'native_mem_probe_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\native_mem_probe_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
