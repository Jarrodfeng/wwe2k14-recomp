# Builds lane CASREST's unit (S114): out\tools\mouse_cas_values_rest_unit.exe = the cas_values rows CASREST adds (ABILITIES, SLIDER
# overlay, EDIT LAYERS, part edit page, option lists) through src\mouse_mixin_page_rules.h on planted guest words.
# Compile only: no game, no run lock, no SDK, no GPU.   pwsh -NoProfile -File tools\input_scripts\build_mouse_cas_values_rest_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& clang++ -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'mouse_cas_values_rest_unit.cpp') -o (Join-Path $outDir 'mouse_cas_values_rest_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'mouse_cas_values_rest_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'mouse_cas_values_rest_unit.exe')"
