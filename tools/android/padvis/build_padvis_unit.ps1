# Builds lane PADVIS's unit (S114): out\tools\padvis_unit.exe = src\touch_padvis_core.h (the virtual pad's visibility) + src\touch_state.h.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\android\padvis\build_padvis_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'padvis_unit.cpp') -o (Join-Path $outDir 'padvis_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'padvis_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'padvis_unit.exe')"
