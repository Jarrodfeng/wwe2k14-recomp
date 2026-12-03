# Builds the S114 MODES2 rows' unit: out\tools\mouse_modes2_unit.exe = the 30 Years / Streak rows of docs\research\s114\MODES2.md
# on planted guest words. Compile only: no game, no SDK.   pwsh -NoProfile -File tools\input_scripts\build_mouse_modes2_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_modes2_unit.cpp') -o (Join-Path $outDir 'mouse_modes2_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_modes2_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_modes2_unit.exe')"
