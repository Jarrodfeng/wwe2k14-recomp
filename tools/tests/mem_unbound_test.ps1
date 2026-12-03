# S113 CPUOUT: builds and runs tools\tests\mem_unbound_test.cpp (the unbound boot plan on a twin of the game's seven pair tables and on the
# real image: the config words, the squeeze with its exempt rows, every layout still fitting; planted faults left untouched; static checks
# of the dispatch in src\mem_plan.h and the boot step in src\mem_unbound.h). 0 game runs.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\mem_unbound_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'mem_unbound_test.exe'
& clang++ -std=c++20 "-I$root\src" "$PSScriptRoot\mem_unbound_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
# The guest image (a local build artefact, never committed): this checkout's, else the main checkout's (a worktree has none).
$img = Join-Path $root 'out\harness\index\image.bin'
if (-not (Test-Path $img)) { $img = 'C:\Users\Jarrod\wwe2k14-recomp\out\harness\index\image.bin' }
if (Test-Path $img) { & $exe $root $img } else { & $exe $root }
exit $LASTEXITCODE
