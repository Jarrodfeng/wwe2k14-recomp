# S115 GAMEROOT: builds and runs tools\tests\shared_root_test.cpp (src\shared_root.h: what every save slot shares lives under
# --wwe2k14_shared_root, the save under --user_data_root; static checks of the sites). 0 game runs.
#   pwsh -NoProfile -File tools\tests\shared_root_test.ps1 [-Plant path|site]   (a plant must FAIL)
param([string]$Plant = '')
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$out = Join-Path $root 'out\shared_root_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'shared_root_test.exe'
# (the rex stubs of the menu layout unit stand in for <rex/cvar.h>: src\shared_root.h and src\logo_slots.h declare their cvars)
& clang++ -std=c++20 -O1 -D_CRT_SECURE_NO_WARNINGS "-I$root\src" "-I$root\tools\menus\mouse_layout_unit\stubs" "$PSScriptRoot\shared_root_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
if ($Plant) { & $exe $root --plant $Plant } else { & $exe $root }
exit $LASTEXITCODE
