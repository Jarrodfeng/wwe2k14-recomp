# S113 LOGOSLOTS-A: builds and runs tools\tests\logo_slots_file_test.cpp (the Create-a-Logo file's rules at any slot count,
# src\logo_slots_file_core.h, against the launchers' proved sum and check; static checks of the hooks in src\logo_slots_file.h and their
# include in src\wwe2k14_app.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\logo_slots_file_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$stb = Join-Path $root 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path "$stb\stb_image.h")) { $stb = "$main\thirdparty\rexglue-sdk-src\thirdparty\stb" }  # (a worktree has no thirdparty)
$out = Join-Path $root 'out\logo_slots_file_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logo_slots_file_test.exe'
# (the rex stubs of the menu layout unit stand in for <rex/cvar.h>: src\logo_slots.h declares the switch and mem_unbound)
& clang++ -std=c++20 -O2 -D_CRT_SECURE_NO_WARNINGS "-I$root\src" "-I$root\tools\menus\mouse_layout_unit\stubs" "-I$stb" "$PSScriptRoot\logo_slots_file_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
