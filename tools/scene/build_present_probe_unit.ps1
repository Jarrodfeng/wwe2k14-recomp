# Builds out\tools\present_probe_unit.exe (S114 MALIDIAG): the boot picture check's classification / switch rule / schedule unit. Compile only: no game, no SDK, no GPU.
#   pwsh -NoProfile -File tools\scene\build_present_probe_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'present_probe_unit.exe'
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS (Join-Path $PSScriptRoot 'present_probe_unit.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { throw "clang++ failed ($LASTEXITCODE)" }
Write-Host "built $exe"
