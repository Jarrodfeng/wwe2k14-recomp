# S113 CPUGROW: builds and runs tools\tests\cpu_heap_overflow_test.cpp (an overflow heap laid on a synthetic word map, the game's
# first-fit allocate and coalescing free modelled on it, the owner walk a re-cut uses, the stamp the game's free / size / loader
# read; static checks of the hooks in src\cpu_heap_overflow.h, src\heap_alloc_log.h and the include in src\kernel_overrides.h).
# 0 game runs.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\cpu_heap_overflow_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'cpu_heap_overflow_test.exe'
& clang++ -std=c++20 "-I$root\src" "$PSScriptRoot\cpu_heap_overflow_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
