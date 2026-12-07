# S115 SLOTDIRECT: builds and runs tools\tests\save_slot_start_test.cpp (src\save_slot_start.h: the game picks the launcher's active save
# slot itself when it starts on a folder that holds slots and no --wwe2k14_shared_root). 0 game runs. Synthetic folders under
# out\save_slot_start_test\work; the frozen mirror out\bench\userdata_frozen is only read.
#   pwsh -NoProfile -File tools\tests\save_slot_start_test.ps1 [-Plant 1|2]   (a plant must FAIL)
param([string]$Plant = '')
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$json = Join-Path $main 'thirdparty\rexglue-sdk-src\thirdparty\inja\third_party\include'
$out = Join-Path $root 'out\save_slot_start_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'save_slot_start_test.exe'
# (the rex stubs of the menu layout unit stand in for <rex/cvar.h>; the test defines the two SDK calls Apply makes; user32 for Refuse's box)
& clang++ -std=c++20 -O1 -D_CRT_SECURE_NO_WARNINGS -D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING "-I$root\src" "-I$json" "-I$root\tools\menus\mouse_layout_unit\stubs" "$PSScriptRoot\save_slot_start_test.cpp" -o $exe -luser32
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
$frozen = Join-Path $main 'out\bench\userdata_frozen'
if ($Plant) { & $exe $root (Join-Path $out 'work') $frozen --plant $Plant } else { & $exe $root (Join-Path $out 'work') $frozen }
exit $LASTEXITCODE
