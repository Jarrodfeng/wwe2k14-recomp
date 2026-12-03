# Builds the S114 MS_MOVESET review's unit: out\tools\mouse_moveset_rules_unit.exe = src\mouse_rules\moveset.h + moveset.inc inside kRules, on planted words.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_mouse_moveset_rules_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_moveset_rules_unit.cpp') -o (Join-Path $outDir 'mouse_moveset_rules_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_moveset_rules_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_moveset_rules_unit.exe')"
