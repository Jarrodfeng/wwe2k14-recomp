# Builds lane VICTORYTHEME2's unit (S112): out\tools\entrance_theme_unit.exe = src\entrance_theme_core.h (a custom theme
# answers the game's own theme post and ends at its stop, with the stop's fade) + the sequence rule. Compile only: no game, no SDK.
#   pwsh -NoProfile -File tools\audio\build_entrance_theme_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -D_CRT_SECURE_NO_WARNINGS (Join-Path $PSScriptRoot 'entrance_theme_unit.cpp') -o (Join-Path $outDir 'entrance_theme_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'entrance_theme_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'entrance_theme_unit.exe')"
