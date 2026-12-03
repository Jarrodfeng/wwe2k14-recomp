# Builds lane TOUCHIME's unit (S114): out\tools\touch_ime_unit.exe = src\touch_ime_core.h on planted drawn boxes.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_touch_ime_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'touch_ime_unit.cpp') -o (Join-Path $outDir 'touch_ime_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'touch_ime_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'touch_ime_unit.exe')"
