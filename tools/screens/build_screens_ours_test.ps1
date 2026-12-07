# Builds out\tools\screens_ours_test.exe (Session 101, lane 115): the unit test of our stage screens (screens_ours_core + screen_game_space) on the files and the captures.
# Also compiles src\renderer_scene\screens_ours.cpp (the GPU side of the hook) to an object, as a compile check. Compile only: no game, no run lock, no SDK.
#   pwsh -NoProfile -File tools\screens\build_screens_ours_test.ps1 [-Clean]
param([switch]$Clean)
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
$obj = Join-Path $outDir 'screens_ours_obj'
if ($Clean -and (Test-Path $obj)) { Remove-Item -Recurse -Force -Confirm:$false $obj }
New-Item -ItemType Directory -Force $obj | Out-Null
$stb = Join-Path $repo 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) { $stb = Join-Path (Resolve-Path (Join-Path $repo '..\..\..')).Path 'thirdparty\rexglue-sdk-src\thirdparty\stb' }
$vkh = Join-Path (Split-Path $stb -Parent) 'vulkan-headers\include'
$sdk = (Get-ChildItem 'C:\VulkanSDK' -Directory -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1)
$inc = @('-I', $stb, '-I', (Join-Path (Split-Path $stb -Parent) 'xxHash'),'-I', $vkh, '-I', (Join-Path $repo 'src\launcher'))
if ($sdk) { $inc += @('-I', (Join-Path $sdk.FullName 'Include')) }
$defs = @('-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_CRT_SECURE_NO_WARNINGS', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING', '-DRDR_DEV')
$v = Join-Path $repo 'src\assets\view'
$srcs = @((Join-Path $PSScriptRoot 'screens_ours_test.cpp'), (Join-Path $v 'loader_seam_game.cpp'), (Join-Path $repo 'src\renderer_scene\record_io.cpp'),
          (Join-Path $repo 'src\importer\importer_core.cpp'), (Join-Path $v 'mods_win32.cpp'), (Join-Path $repo 'src\assets\screen_game_space.cpp'),
          (Join-Path $repo 'src\renderer_scene\screens_ours_core.cpp'), (Join-Path $repo 'src\renderer_scene\ring_ours_core.cpp'))   # (RingCore::ArenaOfRecord, RingXxh3's users)
$srcs += @(Join-Path $repo 'src\assets\asset_load.cpp')   # S115 ASSETONE: the asset loader's bodies (src\assets\asset_load.h is declarations only)
# compile-only: the GPU side of the hook (needs the renderer's headers; not linked into the test)
$check = @((Join-Path $repo 'src\renderer_scene\screens_ours.cpp'))
$all = $srcs + $check
$newestHdr = (Get-ChildItem (Join-Path $repo 'src') -Recurse -Include *.h, *.hpp | Measure-Object LastWriteTimeUtc -Maximum).Maximum
$repoLen = $repo.Path.Length + 1
. (Join-Path $PSScriptRoot '..\admit\Admit.ps1'); try { $fails = $all | ForEach-Object -ThrottleLimit (Request-BuildParallel -Want 8) -Parallel {   # CQW: the compile queue (tools\admit\Admit.ps1)
  $name = ($_.Substring($using:repoLen) -replace '[\\/:]', '_') + '.o'
  $o = Join-Path $using:obj $name
  if ((Test-Path $o) -and (Get-Item $o).LastWriteTimeUtc -gt (Get-Item $_).LastWriteTimeUtc -and (Get-Item $o).LastWriteTimeUtc -gt $using:newestHdr) { return }
  $log = & clang++ -O1 -g -std=c++20 -Wall -Wextra -Wno-unused-parameter -c @using:defs -Wno-unused-command-line-argument @using:inc $_ -o $o 2>&1
  if ($LASTEXITCODE -ne 0) { "FAILED $_`n" + ($log -join "`n") }
} } finally { Release-BuildParallel }
$bad = @($fails | Where-Object { $_ -match '^FAILED' })
$bad | ForEach-Object { Write-Host $_ }
if ($bad.Count) { throw "clang++ failed on $($bad.Count) file(s)" }
$objs = @($srcs | ForEach-Object { Join-Path $obj (($_.Substring($repoLen) -replace '[\\/:]', '_') + '.o') })
$libs = @('-lole32', '-luser32', '-luuid', '-lshell32', '-lshlwapi', '-lwindowscodecs', '-ladvapi32', '-lgdi32', '-lcomdlg32', '-lpropsys', '-lmfplat', '-lmfreadwrite', '-lmfuuid')
& clang++ -fuse-ld=lld -g @objs -o (Join-Path $outDir 'screens_ours_test.exe') @libs
if ($LASTEXITCODE -ne 0) { throw 'screens_ours_test link failed' }
Write-Host "built $(Join-Path $outDir 'screens_ours_test.exe')"
