# S113 LOGOSLOTS-B: builds and runs tools\tests\logo_slots_paint_test.cpp (the layouts, the page step against a model of sub_833D08A0,
# the side table, and static checks of src\logo_slots_paint.h, config\logo_slots_hooks.toml, the manifest and the app include). 0 game runs.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\logo_slots_paint_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logo_slots_paint_test.exe'
# (the rex stubs of the menu layout unit stand in for <rex/cvar.h>: src\logo_slots.h, which the core takes HolderDirty from, declares its cvars)
& clang++ -std=c++20 "-I$root\src" "-I$root\tools\menus\mouse_layout_unit\stubs" "$PSScriptRoot\logo_slots_paint_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
