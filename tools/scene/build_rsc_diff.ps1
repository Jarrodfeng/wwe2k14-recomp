# Builds out\tools\rsc_diff.exe (S115 RECDIFF, docs\research\s115\RECDIFF.md): the scene-record diff, a game record against the Arena Viewer's record of
# the same inputs, family by family, row by row (tools\scene\rsc_diff.cpp; tools\scene\recdiff.py drives it over every capture). Compile only: record code
# alone (record_io.cpp), no game, no renderer, no SDK, no run lock.
#   pwsh -NoProfile -File tools\scene\build_rsc_diff.ps1   then   out\tools\rsc_diff.exe --selftest RECORD.rsc   (PASS lines; "selftest: PASS"; exit 0)
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
& py -I (Join-Path $repo 'tools\compile\unit_cc.py') cc -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'rsc_diff.cpp') (Join-Path $repo 'src\renderer_scene\record_io.cpp') -o (Join-Path $outDir 'rsc_diff.exe')
if ($LASTEXITCODE -ne 0) { throw 'rsc_diff compile failed' }
Write-Host "built $(Join-Path $outDir 'rsc_diff.exe')"
