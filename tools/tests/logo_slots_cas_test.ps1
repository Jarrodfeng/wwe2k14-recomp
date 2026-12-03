# S113 LOGOSLOTS family D: builds and runs tools\tests\logo_slots_cas_test.cpp (src\logo_slots_cas_core.h: Create a Superstar's logo
# loader entries past 20, the file buffer's slot init). 0 game runs.
#   pwsh -NoProfile -File tools\tests\logo_slots_cas_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$out = Join-Path $root 'out\logo_slots_cas_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logo_slots_cas_test.exe'
& clang++ -std=c++20 -O2 "-I$root\src" "$PSScriptRoot\logo_slots_cas_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
