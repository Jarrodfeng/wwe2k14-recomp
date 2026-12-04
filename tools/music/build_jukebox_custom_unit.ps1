# Builds and runs S112 JUKEBOX's unit proof: out\tools\jukebox_custom_test.exe = src\jukebox_custom_core.h (the CUSTOM MUSIC tab's
# catalogue, rows and saved choice). Compile + run only: no game, no run lock, no SDK.   pwsh -NoProfile -File tools\music\build_jukebox_custom_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'jukebox_custom_test.exe'
& clang++ -O1 -g -std=c++20 -DNOMINMAX -D_CRT_SECURE_NO_WARNINGS "-I$repo" (Join-Path $PSScriptRoot 'jukebox_custom_test.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { throw 'jukebox_custom_test compile failed' }
& $exe
if ($LASTEXITCODE -ne 0) { throw 'jukebox_custom_test failed' }
