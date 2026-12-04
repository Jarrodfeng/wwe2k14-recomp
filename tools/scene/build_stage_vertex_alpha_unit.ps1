# S112 MINIREFL: builds + runs the unit of the stage vertex-alpha rule: out\tools\stage_vertex_alpha_unit.exe (src\renderer_scene\stage_vertex_alpha.h with its planted twin).
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\scene\build_stage_vertex_alpha_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wall -Wextra -Wno-unused-parameter -Wno-unused-command-line-argument -I (Join-Path $repo 'src') (Join-Path $PSScriptRoot 'stage_vertex_alpha_unit.cpp') -o (Join-Path $outDir 'stage_vertex_alpha_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'stage_vertex_alpha_unit compile failed' }
& (Join-Path $outDir 'stage_vertex_alpha_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'stage_vertex_alpha_unit: a case failed' }
