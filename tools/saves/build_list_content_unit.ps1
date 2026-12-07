# S111 LISTUNIT: builds out\tools\list_content_unit.exe (the SDK's ContentManager::ListContent + XStaticEnumerator::WriteItems, the SDK's built
# rexruntime.dll, imported through rexruntime.lib) and runs it on a save mirror.
# Compile + read only: no game, no run lock, no GPU, no window.
#   pwsh -NoProfile -File tools\saves\build_list_content_unit.ps1 [-Mirror <userdata folder>] [-NoRun]
# The mirror defaults to out\bench\userdata_tester_roh (of this checkout, else of the main checkout). Never copied into the repo.
# -ExtraSource <cpp>: compiled into the unit, so its definitions win over the DLL's (a patched copy of content_manager.cpp, to see a fix).
param([string]$Mirror = '', [switch]$NoRun, [string]$ExtraSource = '')
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$main = $repo.Path
if (-not (Test-Path (Join-Path $main 'thirdparty\rexglue-sdk-src'))) { $main = (Resolve-Path (Join-Path $repo '..\..\..')).Path }
$sdk = Join-Path $main 'thirdparty\rexglue-sdk-src'
$lib = Join-Path $sdk 'out\win-amd64\Release'
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'list_content_unit.exe'
$inc = @("-I$sdk\include", "-I$sdk\thirdparty\fmt\include", "-I$sdk\thirdparty\spdlog\include", "-I$sdk\thirdparty\utfcpp\source",
         "-I$sdk\thirdparty\tomlplusplus\include", "-I$sdk\thirdparty\xxHash", "-I$sdk\thirdparty\tracy\public", "-I$sdk\thirdparty\simde", "-I$sdk\src")
$extra = @(); if ($ExtraSource) { $extra = @((Resolve-Path $ExtraSource).Path) }
& clang++ -O1 -g -std=gnu++23 '-msse4.1'-D_DLL -D_MT -Xclang --dependent-lib=msvcrt -DNOMINMAX -DWIN32_LEAN_AND_MEAN `
  -DSPDLOG_COMPILED_LIB -DSPDLOG_FMT_EXTERNAL '-DREX_HAS_VULKAN=1' -w @inc (Join-Path $PSScriptRoot 'list_content_unit.cpp') @extra `
  "$lib\rexruntime.lib" "$lib\spdlog.lib" "$lib\fmt.lib" "$lib\xxhash.lib" -o $exe
if ($LASTEXITCODE -ne 0) { throw 'list_content_unit compile failed' }
# the SDK's DLLs beside the exe, so it also loads when started bare (tools\handback\check_units.py runs the exe without this script's PATH)
foreach ($d in 'rexruntime.dll', 'rexgpu-xenos.dll', 'TracyClient.dll') { if (Test-Path "$lib\$d") { Copy-Item -Force "$lib\$d" $outDir } }
Write-Host "built $exe"
if ($NoRun) { exit 0 }
if (-not $Mirror) {
  $Mirror = Join-Path $repo 'out\bench\userdata_tester_roh'
  if (-not (Test-Path $Mirror)) { $Mirror = Join-Path $main 'out\bench\userdata_tester_roh' }
}
# S115 TIPGREEN3: no mirror = built, NOT run (said here; the units row's check-needs lists the unit "not run: needs ..."), never a failed build
if (-not (Test-Path $Mirror)) { Write-Host "NOT RUN: no save mirror at $Mirror (built only)"; exit 0 }
$env:PATH = "$lib;$env:PATH"   # rexruntime.dll + TracyClient.dll, where the SDK build left them (not copied)
& $exe $Mirror
exit $LASTEXITCODE
