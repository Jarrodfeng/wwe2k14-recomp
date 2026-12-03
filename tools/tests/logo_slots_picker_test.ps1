# S113 LOGOSLOTS-C: builds and runs tools\tests\logo_slots_picker_test.cpp (the logo picker's row names for slots 21..N against a model of
# the game's "%s %02d", the picker's size ceiling, and static checks of the hooks in src\logo_slots_picker.h and their include in
# src\wwe2k14_app.h). 0 game runs. The rex stubs of the menu layout unit stand in for <rex/cvar.h> (src\logo_slots.h declares the switch).
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\logo_slots_picker_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logo_slots_picker_test.exe'
& clang++ -std=c++20 "-I$root\src" "-I$root\tools\menus\mouse_layout_unit\stubs" "$PSScriptRoot\logo_slots_picker_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
