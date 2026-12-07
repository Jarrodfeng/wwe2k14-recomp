# Builds out\tools\chcommon_levels_unit.exe (S111 lane CHCOMMONCUBE): chCommon.pac's texture level counts (src\assets\chcommon_levels.h) through the real loader on a
# synthetic game folder. Compile only: no game, no SDK, no run lock.
#   pwsh -NoProfile -File tools\scene\build_chcommon_levels_unit.ps1
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'chcommon_levels_unit.exe'
# The worktree has no thirdparty folder: fall back to the main checkout's (as build_prop_levels_unit.ps1).
$stb = Join-Path $repo 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) {
  $main = (Resolve-Path (Join-Path $repo '..\..\..')).Path
  $stb = Join-Path $main 'thirdparty\rexglue-sdk-src\thirdparty\stb'
}
& py -I (Join-Path $repo 'tools\compile\unit_cc.py') cc -O1 -g -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING "-I$stb" (Join-Path $PSScriptRoot 'chcommon_levels_unit.cpp') (Join-Path $repo 'src\assets\asset_load.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { throw "clang++ failed ($LASTEXITCODE)" }
Write-Host "built $exe"
