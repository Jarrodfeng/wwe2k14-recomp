# Builds lane TASSELS' unit proof (S112): out\tools\cloth_rows_unit.exe = the latch's cloth read, record sections 74 / 75, the frame carry and the front end's pose rule (headers + record_io).
# Compile only: no game, no run lock, no SDK.   pwsh -NoProfile -File tools\scene\build_cloth_rows_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$stb = Join-Path $repo 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) {
  $main = (Resolve-Path (Join-Path $repo '..\..\..')).Path
  $stb = Join-Path $main 'thirdparty\rexglue-sdk-src\thirdparty\stb'
}
& py -I (Join-Path $repo 'tools\compile\unit_cc.py') cc -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS "-I$stb" -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'cloth_rows_unit.cpp') (Join-Path $repo 'src\renderer_scene\record_io.cpp') -o (Join-Path $outDir 'cloth_rows_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'cloth_rows_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'cloth_rows_unit.exe')"
