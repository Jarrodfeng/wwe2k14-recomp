# S112 BINKSERVE1: builds and runs tools\tests\bink_core_test.cpp (src\bink_core.h, the pure part of the game's-own-Bink decoder: the tron /
# stage-movie picks, the evtmov pac directory, the word swap, the pitched-plane copy, planes -> RGBA through the game's movie matrix). 0 game runs.
#   pwsh -NoProfile -File tools\tests\bink_core_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\bink_core_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'bink_core_test.exe'
& clang++ -std=c++20 -O1 -Wall "-I$root\src" "$PSScriptRoot\bink_core_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
