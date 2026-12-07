# Builds out\tools\asset_memo_unit.exe (S112 SMALLREPEATS 8c): BuildFrame's asset-info memo (src\renderer_scene\asset_info_memo.h) against a fresh parse. Compile only: no game, no SDK, no run lock.
#   pwsh -NoProfile -File tools\scene\build_asset_memo_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$srcs = @((Join-Path $PSScriptRoot 'asset_memo_unit.cpp'), (Join-Path $repo 'src\renderer_scene\record_io.cpp'))
$exe = Join-Path $outDir 'asset_memo_unit.exe'
& py -I (Join-Path $repo 'tools\compile\unit_cc.py') cc -O1 -g -std=c++20 -fuse-ld=lld -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS @srcs -o $exe
if ($LASTEXITCODE -ne 0) { throw 'asset_memo_unit build failed' }
Write-Host "built $exe"
