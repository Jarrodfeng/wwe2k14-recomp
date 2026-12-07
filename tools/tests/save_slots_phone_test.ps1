# S115 SLOTPHONE: builds and runs tools\tests\save_slots_phone_test.cpp (src\launcher_mobile\save_slots_phone.h: the phone launcher's save
# slots on src\launcher\save_slots_core.h). 0 game runs; synthetic saves under out\save_slots_phone_test\work only.
#   pwsh -NoProfile -File tools\tests\save_slots_phone_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$json = Join-Path $main 'thirdparty\rexglue-sdk-src\thirdparty\inja\third_party\include'
$out = Join-Path $root 'out\save_slots_phone_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'save_slots_phone_test.exe'
& clang++ -std=c++20 -O2 "-I$root\src" "-I$json" -D_CRT_SECURE_NO_WARNINGS -D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING "$PSScriptRoot\save_slots_phone_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe (Join-Path $out 'work')
exit $LASTEXITCODE
