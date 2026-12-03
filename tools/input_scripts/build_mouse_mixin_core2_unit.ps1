# Builds lane MOUSECORE2's unit (S114): out\tools\mouse_mixin_core2_unit.exe = the core additions of src\mouse_mixin_page_rules.h
# (held word, id remap, group / record cells, tab element word, page arrows, wheel pages, arena tabs) on planted guest words.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_mouse_mixin_core2_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_mixin_core2_unit.cpp') -o (Join-Path $outDir 'mouse_mixin_core2_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_mixin_core2_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_mixin_core2_unit.exe')"
