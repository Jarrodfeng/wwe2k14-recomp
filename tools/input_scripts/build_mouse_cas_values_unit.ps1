# Builds the cas_values family's unit (S114 CASHELD): out\tools\mouse_cas_values_unit.exe = the CAS ATTRIBUTES / HIT POINT RATIO
# value rows and gauge geometry on planted guest words and drawn boxes. Compile only: no game, no run lock, no SDK, no GPU.
#   pwsh -NoProfile -File tools\input_scripts\build_mouse_cas_values_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_cas_values_unit.cpp') -o (Join-Path $outDir 'mouse_cas_values_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_cas_values_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_cas_values_unit.exe')"
