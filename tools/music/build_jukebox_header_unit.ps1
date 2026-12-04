# Builds and runs S112 JUKEHEAD's unit proof: out\tools\jukebox_header_test.exe = src\jukebox_header_core.h (the jukebox header's
# titles, arrows, slanted marks, tick and the arrows' hit boxes, at 16:9 / 21:9 / 32:9 / 4:3 / a phone's 20:9). Compile + run only:
# no game, no run lock, no SDK.   pwsh -NoProfile -File tools\music\build_jukebox_header_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'jukebox_header_test.exe'
& clang++ -O1 -g -std=c++20 -DNOMINMAX -D_CRT_SECURE_NO_WARNINGS "-I$repo" "-I$(Join-Path $repo 'src')" (Join-Path $PSScriptRoot 'jukebox_header_test.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { throw 'jukebox_header_test compile failed' }
& $exe
if ($LASTEXITCODE -ne 0) { throw 'jukebox_header_test failed' }
