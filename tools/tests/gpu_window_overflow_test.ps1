# S113 GPUGROW: builds and runs tools\tests\gpu_window_overflow_test.cpp (the decodes of src\gpu_window_overflow_core.h against the
# listing's rules, the pool range, the address check, one line per window; static checks of the hook in src\gpu_window_overflow.h and
# its include and failure-log flag in src\kernel_overrides.h). 0 game runs.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\gpu_window_overflow_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'gpu_window_overflow_test.exe'
& clang++ -std=c++20 "-I$root\src" "$PSScriptRoot\gpu_window_overflow_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
