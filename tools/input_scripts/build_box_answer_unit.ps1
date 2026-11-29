# Builds S111 BOOTPROMPT's unit: out\tools\box_answer_unit.exe = src\box_answer_core.h on a planted box.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_box_answer_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'box_answer_unit.cpp') -o (Join-Path $outDir 'box_answer_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'box_answer_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'box_answer_unit.exe')"
