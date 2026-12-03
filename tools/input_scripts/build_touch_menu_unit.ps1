# Builds lane TOUCHMENU's unit (S114): out\tools\touch_menu_unit.exe = src\touch_tap.h + src\touch_menu_core.h (+ the grid's press step).
# -Plant builds the planted twin out\tools\touch_menu_unit_plant.exe (the tap policy off): it must exit 1.
# -PlantSerial (S114 ARMCORES) builds out\tools\touch_menu_unit_plant_serial.exe (the sink changes the state word it finds, not the
# one it read): it must exit 1.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_touch_menu_unit.ps1
param([switch]$Plant, [switch]$PlantSerial)
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$name = if ($Plant) { 'touch_menu_unit_plant.exe' } elseif ($PlantSerial) { 'touch_menu_unit_plant_serial.exe' } else { 'touch_menu_unit.exe' }
$def = if ($Plant) { '-DTOUCH_MENU_PLANT=1' } elseif ($PlantSerial) { '-DTOUCH_MENU_PLANT=2' } else { '-DTOUCH_MENU_PLANT=0' }
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN $def -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'touch_menu_unit.cpp') -o (Join-Path $outDir $name)
if ($LASTEXITCODE -ne 0) { throw 'touch_menu_unit compile failed' }
Write-Host "built $(Join-Path $outDir $name)"
