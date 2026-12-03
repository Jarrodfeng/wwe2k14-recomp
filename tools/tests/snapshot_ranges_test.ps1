# S113 SNAPVIRT: builds and runs tools\tests\snapshot_ranges_test.cpp (src\snapshot_ranges.h: the heap snapshot's ranges from
# forged CYMem descriptor tables, the header's bytes, static checks of src\scenario.h SnapshotTick), then forges a two-range
# heap file with the C++ encoder and reads it back through every snapshot reader (tools\snapshot\snap_mem_test.py). 0 game runs.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\snapshot_ranges_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'snapshot_ranges_test.exe'
& clang++ -std=c++20 "-I$root\src" "$PSScriptRoot\snapshot_ranges_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$forged = Join-Path $out 'forged_H.bin'
& $exe --forge $forged
if ($LASTEXITCODE -ne 0) { 'forge failed'; exit 2 }
& py -I "$root\tools\snapshot\snap_mem_test.py" --forged $forged
exit $LASTEXITCODE
