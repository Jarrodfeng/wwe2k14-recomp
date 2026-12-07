# Builds out\tools\retro_look_unit.exe (S115 V3LIGHTPOST, docs\research\s115\V3LIGHTPOST.md): the Arena Viewer's post preset, retro overlay rows, clear colour and display curve rules
# (src\assets\view\retro_look.h, display_curve.h; src\renderer_scene\clear_pick.h). Compile only: no game, no SDK, no run lock.
#   pwsh -NoProfile -File tools\assets\build_retro_look_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'retro_look_unit.exe'
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS (Join-Path $PSScriptRoot 'retro_look_unit.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { throw "clang++ failed ($LASTEXITCODE)" }
Write-Host "built $exe"
