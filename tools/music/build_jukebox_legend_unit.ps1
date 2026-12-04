# Builds and runs S112 JUKELEGEND's unit proof: out\tools\jukebox_legend_unit.exe = src\jukebox_legend_core.h (the run of six's
# squeeze, where PREVIOUS TAB / NEXT TAB sit, the click on them). Compile + run only: no game, no run lock, no SDK.
#   pwsh -NoProfile -File tools\music\build_jukebox_legend_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'jukebox_legend_unit.exe'
& clang++ -O1 -g -std=c++20 -DNOMINMAX -D_CRT_SECURE_NO_WARNINGS "-I$repo" (Join-Path $PSScriptRoot 'jukebox_legend_unit.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { throw 'jukebox_legend_unit compile failed' }
& $exe
if ($LASTEXITCODE -ne 0) { throw 'jukebox_legend_unit failed' }
