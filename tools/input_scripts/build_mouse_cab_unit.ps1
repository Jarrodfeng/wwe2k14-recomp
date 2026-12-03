# Builds lane CABHELD's unit (S114): out\tools\mouse_cab_unit.exe = the Create a Championship held-word rows of src\mouse_rules\cab.inc /
# cab.h and the core's Rule::held_press (src\mouse_mixin_page_rules.h) on planted guest words.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_mouse_cab_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_cab_unit.cpp') -o (Join-Path $outDir 'mouse_cab_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_cab_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_cab_unit.exe')"
