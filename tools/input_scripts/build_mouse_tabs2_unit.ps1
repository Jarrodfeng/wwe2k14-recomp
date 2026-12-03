# Builds lane TABS2's unit (S114): out\tools\mouse_tabs2_unit.exe = the Universe RANKINGS title tabs and the IN-GAME MANUAL page
# rows (src\mouse_rules\universe_a.inc, titles_b.inc) and the core's wheel on a strip (Rule::wheel_strip, StripBits).
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_mouse_tabs2_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_tabs2_unit.cpp') -o (Join-Path $outDir 'mouse_tabs2_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_tabs2_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_tabs2_unit.exe')"
