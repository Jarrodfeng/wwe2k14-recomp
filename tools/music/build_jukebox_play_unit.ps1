# Builds and runs S112 JUKEPLAY's unit proof: out\tools\jukebox_play_test.exe = src\jukebox_play_core.h (the menu music's custom-track
# marker, block and weight, with two planted twins of the weight) + src\user_playlist_core.h (PlayFile, the jukebox stop rule).
# Compile + run only: no game, no run lock, no SDK.   pwsh -NoProfile -File tools\music\build_jukebox_play_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'jukebox_play_test.exe'
& clang++ -O1 -g -std=c++20 -DNOMINMAX -D_CRT_SECURE_NO_WARNINGS "-I$repo" (Join-Path $PSScriptRoot 'jukebox_play_test.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { throw 'jukebox_play_test compile failed' }
& $exe
if ($LASTEXITCODE -ne 0) { throw 'jukebox_play_test failed' }
