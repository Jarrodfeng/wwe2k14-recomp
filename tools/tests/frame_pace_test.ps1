# S114 VIEWEROPT: builds and runs tools\tests\frame_pace_test.cpp (the windowed viewer's draw / sleep rule, src\assets\view\frame_pace.h).
# 0 game runs.
#   pwsh -NoProfile -File tools\tests\frame_pace_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\frame_pace_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'frame_pace_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\frame_pace_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
