# Builds lane NAVTABLE's unit (S114): out\tools\mouse_navtable_unit.exe = Adapter::nav of src\mouse_mixin_page_rules.h (NavTable,
# NavDir, Next's row axis) on the Universe SETTINGS row of src\mouse_rules\universe_b.inc (its own table 0x820450E0).
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_mouse_navtable_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_navtable_unit.cpp') -o (Join-Path $outDir 'mouse_navtable_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_navtable_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_navtable_unit.exe')"
