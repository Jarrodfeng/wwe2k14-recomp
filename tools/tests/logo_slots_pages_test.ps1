# S112 SLOTS100: builds and runs tools\tests\logo_slots_pages_test.cpp (the Universe logo pickers' records, cells and rows and the
# Threads crowd-sign logo pages' turns, window and label against models of the game's code, and static checks of the hooks in
# src\logo_slots_pages.h, the hook moved out of src\logo_slots_cas.h and the include in src\wwe2k14_app.h). 0 game runs. The core header
# needs no rex headers.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\logo_slots_pages_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logo_slots_pages_test.exe'
& clang++ -std=c++20 "-I$root\src" "$PSScriptRoot\logo_slots_pages_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
