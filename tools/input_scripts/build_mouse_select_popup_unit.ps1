# Builds the select screen pop-ups' unit (S114 SELECTPICK): out\tools\mouse_select_popup_unit.exe = the option pop-ups' rows (a click
# inside an option changes it, anywhere else = the pop-up's A) on planted guest words and drawn boxes. Compile only: no game, no run
# lock, no SDK, no GPU.
#   pwsh -NoProfile -File tools\input_scripts\build_mouse_select_popup_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_select_popup_unit.cpp') -o (Join-Path $outDir 'mouse_select_popup_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_select_popup_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_select_popup_unit.exe')"
