# Builds out\tools\unit_cache\pacing_unit.exe (Session 103, lane G; S115: was out\tools\pacing_unit.exe): the offline proof of the latest-record mailbox and the kept draw lists. Compile only: no game, no SDK.
#   pwsh -NoProfile -File tools\scene\build_pacing_unit.ps1
# S115 FASTTESTS-B: the sources and flags live ONCE, in tools\scene\pacing_unit_selftest.py (SRCS / FLAGS, build()); this builds through it, into
# out\tools\unit_cache\pacing_unit.exe (tools\compile\unit_cache.py: compiled only when a source, a header, the flags or clang changed).
# S115 TIPGREEN3: $outDir is the folder the exe lands in (tools\handback\check_units.py reads it from this line: the units row's exe).
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
$outDir = Join-Path $repo 'out\tools\unit_cache'
& py -I (Join-Path $PSScriptRoot 'pacing_unit_selftest.py') --build
if ($LASTEXITCODE -ne 0) { throw 'pacing_unit build failed' }
if (-not (Test-Path (Join-Path $outDir 'pacing_unit.exe'))) { throw "pacing_unit build wrote no $outDir\pacing_unit.exe" }
