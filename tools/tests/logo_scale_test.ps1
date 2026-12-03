# S113 LOGOSCALE: builds and runs tools\tests\logo_scale_test.cpp (the size rule against a model of the game's clamp, the unit kept, and
# static checks of the hooks in src\logo_scale.h and their include in src\wwe2k14_app.h). 0 game runs.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\logo_scale_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logo_scale_test.exe'
& clang++ -std=c++20 "-I$root\src" "$PSScriptRoot\logo_scale_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
