# S115 SLOTCORE: builds and runs tools\tests\save_slots_test.cpp (src\launcher\save_slots_core.h: the save slots both launchers share).
# 0 game runs. Synthetic saves under out\save_slots_test\work; the frozen mirror out\bench\userdata_frozen is only copied (never Jarrod's save).
#   pwsh -NoProfile -File tools\tests\save_slots_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$json = Join-Path $main 'thirdparty\rexglue-sdk-src\thirdparty\inja\third_party\include'
$out = Join-Path $root 'out\save_slots_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'save_slots_test.exe'
& clang++ -std=c++20 -O2 "-I$root\src" "-I$json" -D_CRT_SECURE_NO_WARNINGS "$PSScriptRoot\save_slots_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
$frozen = Join-Path $main 'out\bench\userdata_frozen'
& $exe (Join-Path $out 'work') $frozen
exit $LASTEXITCODE
