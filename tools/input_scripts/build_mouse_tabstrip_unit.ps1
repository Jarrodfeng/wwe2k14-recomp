# Builds lane TABSTRIP's unit (S114): out\tools\mouse_tabstrip_unit.exe = the core's page tab presses of src\mouse_mixin_page_rules.h
# (Strip: the any-bit indicator and the tab strip, StepStrip) and unit 10095's row of src\mouse_rules\universe_b.inc.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_mouse_tabstrip_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_tabstrip_unit.cpp') -o (Join-Path $outDir 'mouse_tabstrip_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_tabstrip_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_tabstrip_unit.exe')"
