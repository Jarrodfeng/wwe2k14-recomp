# S113 TOPEDGE: builds and runs tools\tests\cpu_heap_topedge_test.cpp (heaps forged on a synthetic word map with the empty top cell,
# the game's top-down search modelled on them: the planted twin carves inside the live block below, the hook's steps keep the chain
# whole; static checks of the hook in src\cpu_heap_topedge.h, its include in src\kernel_overrides.h and its equivalence-tester row).
# 0 game runs.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\cpu_heap_topedge_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'cpu_heap_topedge_test.exe'
& clang++ -std=c++20 "-I$root\src" "$PSScriptRoot\cpu_heap_topedge_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
