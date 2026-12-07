# S115 TEVIEW review: builds and runs tools\tests\tron_editor_test.cpp (the TRON EDITOR's stage measure, fixed camera and labels,
# src\assets\view\tron_editor.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\tron_editor_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\tron_editor_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'tron_editor_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\tron_editor_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
