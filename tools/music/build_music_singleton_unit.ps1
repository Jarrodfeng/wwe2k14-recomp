# Builds and runs GBF-6's unit proof (S112 JUKEPLAY review R1): out\tools\music_singleton_test.exe = src\music_singleton_core.h (the
# XMP singleton release after the game's own music-manager stop), with two planted twins.
# Compile + run only: no game, no run lock, no SDK.   pwsh -NoProfile -File tools\music\build_music_singleton_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'music_singleton_test.exe'
& clang++ -O1 -g -std=c++20 -DNOMINMAX -D_CRT_SECURE_NO_WARNINGS "-I$repo" (Join-Path $PSScriptRoot 'music_singleton_test.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { throw 'music_singleton_test compile failed' }
& $exe
if ($LASTEXITCODE -ne 0) { throw 'music_singleton_test failed' }
