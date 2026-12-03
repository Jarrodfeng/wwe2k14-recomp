# S113 ENTPRE: builds and runs tools\tests\entrance_preread_test.cpp (the numbers and decisions of src\entrance_preread_core.h against
# the listings; static checks of the hook in src\entrance_preread.h, its include in src\kernel_overrides.h and its passthrough row in
# tools\equiv\hook_passthrough.py). 0 game runs.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\entrance_preread_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'entrance_preread_test.exe'
& clang++ -std=c++20 "-I$root\src" "$PSScriptRoot\entrance_preread_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
