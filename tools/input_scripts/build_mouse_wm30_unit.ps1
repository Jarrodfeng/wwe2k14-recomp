# Builds the 30 Years rows' unit (S114 MS_WM30 review): out\tools\mouse_wm30_unit.exe = the wm30_streak family rows of
# src\mouse_mixin_page_rules.h on planted guest words. Compile only: no game, no SDK.   pwsh -NoProfile -File tools\input_scripts\build_mouse_wm30_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_wm30_unit.cpp') -o (Join-Path $outDir 'mouse_wm30_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_wm30_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_wm30_unit.exe')"
