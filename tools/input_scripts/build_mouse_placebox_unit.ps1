# Builds lane PLACEBOX's unit (S114): out\tools\mouse_placebox_unit.exe = src\mouse_layout.h PlaceBelow / PlacedBox, the core seams
# Cells::placed_record / Adapter::value_element / StepValue's released fill (src\mouse_mixin_page_rules.h) and the ABILITIES grid /
# SLIDER overlay rows (src\mouse_rules\cas_values.inc), over tools\menus\mouse_layout_unit\stubs (fake guest memory). Runs its plants itself.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_mouse_placebox_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument "-I$repo\tools\menus\mouse_layout_unit\stubs" "-I$repo\src" (Join-Path $repo 'tools\menus\mouse_placebox_unit\mouse_placebox_unit.cpp') -o (Join-Path $outDir 'mouse_placebox_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_placebox_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_placebox_unit.exe')"
