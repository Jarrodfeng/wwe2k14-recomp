# Builds out\tools\lmpage_delta_unit.exe (S112 LMPAGE): the kept entrance page (stage_page_delta.h) against the whole-page compose. Compile only: no game, no SDK, no run lock.
#   pwsh -NoProfile -File tools\scene\build_lmpage_delta_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$srcs = @((Join-Path $PSScriptRoot 'lmpage_delta_unit.cpp'))
$exe = Join-Path $outDir 'lmpage_delta_unit.exe'
& clang++ -O1 -g -std=c++20 -fuse-ld=lld -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS @srcs -o $exe
if ($LASTEXITCODE -ne 0) { throw 'lmpage_delta_unit build failed' }
Write-Host "built $exe"
