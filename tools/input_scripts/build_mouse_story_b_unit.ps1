# Builds lane MS_STORY_B's unit (S114): out\tools\mouse_story_b_unit.exe = src\mouse_rules\story_b.h + story_b.inc on planted guest words.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_mouse_story_b_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -DWWE2K14_MOUSE_RULES_HOST -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_story_b_unit.cpp') -o (Join-Path $outDir 'mouse_story_b_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_story_b_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_story_b_unit.exe')"
