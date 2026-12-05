# Builds out\tools\ui_index_key_unit.exe (S112 MENUSTALL): the picture index's hash-cache key unit (header only). Compile only: no game, no SDK, no run lock.
#   pwsh -NoProfile -File tools\ui\build_ui_index_key_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'ui_index_key_unit.exe'
& clang++ -O1 -g -std=c++20 -fuse-ld=lld -Wall -Wextra -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS (Join-Path $PSScriptRoot 'ui_index_key_unit.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { throw 'ui_index_key_unit build failed' }
Write-Host "built $exe"
