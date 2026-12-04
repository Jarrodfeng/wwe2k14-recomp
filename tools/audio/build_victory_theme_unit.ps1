# Builds lane VICTORYMGR's unit (S112): out\tools\victory_theme_unit.exe = src\victory_theme_core.h (a custom theme the game's
# music manager plays answers the manager where the sound engine would). Compile only: no game, no SDK.
#   pwsh -NoProfile -File tools\audio\build_victory_theme_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -D_CRT_SECURE_NO_WARNINGS (Join-Path $PSScriptRoot 'victory_theme_unit.cpp') -o (Join-Path $outDir 'victory_theme_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'victory_theme_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'victory_theme_unit.exe')"
