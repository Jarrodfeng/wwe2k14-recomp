# Builds out\tools\shadow_casters_unit.exe (Session 101, lane 99): the GPU-free unit test of the shipped ShadowCore (arena swap, review F1). Compile only: no game, no run lock, no SDK.
#   pwsh -NoProfile -File tools\shadow\build_shadow_casters_unit.ps1
# S115 UNITOBJS: every source is an object of tools\compile\unit_cc.py's cache (compiled again only when it or a file it read changed; a source under src\ is
# ONE object for every unit sharing its flag set: loader_seam_game / importer_core / mods_win32 with weapon_draw_unit).
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
$stb = Join-Path $repo 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) { $stb = Join-Path (Resolve-Path (Join-Path $repo '..\..\..')).Path 'thirdparty\rexglue-sdk-src\thirdparty\stb' }
if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) { $stb = 'C:\Users\Jarrod\wwe2k14-recomp\thirdparty\rexglue-sdk-src\thirdparty\stb' }
$vkh = Join-Path (Split-Path $stb -Parent) 'vulkan-headers\include'
$sdk = (Get-ChildItem 'C:\VulkanSDK' -Directory -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1)
$inc = @('-I', $stb, '-I', (Join-Path (Split-Path $stb -Parent) 'xxHash'), '-I', $vkh, '-I', (Join-Path $repo 'src\launcher'))
if ($sdk) { $inc += @('-I', (Join-Path $sdk.FullName 'Include')) }
$defs = @('-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_CRT_SECURE_NO_WARNINGS', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING', '-DRDR_DEV')
$v = Join-Path $repo 'src\assets\view'
$srcs = @((Join-Path $PSScriptRoot 'shadow_casters_unit.cpp'), (Join-Path $v 'loader_seam_game.cpp'), (Join-Path $repo 'src\importer\importer_core.cpp'), (Join-Path $v 'mods_win32.cpp'),
          (Join-Path $repo 'src\assets\ring_game_space.cpp'), (Join-Path $repo 'src\assets\chcommon_proxy.cpp'), (Join-Path $repo 'src\renderer_scene\shadow_casters_core.cpp'))
$srcs += @(Join-Path $repo 'src\assets\asset_load.cpp')   # S115 ASSETONE: the asset loader's bodies (src\assets\asset_load.h is declarations only)
$libs = @('-lole32', '-luser32', '-luuid', '-lshell32', '-lshlwapi', '-lwindowscodecs', '-ladvapi32', '-lgdi32', '-lcomdlg32', '-lpropsys', '-lmfplat', '-lmfreadwrite', '-lmfuuid')
& py -I (Join-Path $repo 'tools\compile\unit_cc.py') cc -O1 -g -std=c++20 -Wall -Wextra -Wno-unused-parameter @defs -Wno-unused-command-line-argument @inc @srcs -fuse-ld=lld -o (Join-Path $outDir 'shadow_casters_unit.exe') @libs
if ($LASTEXITCODE -ne 0) { throw 'shadow_casters_unit build failed' }
Write-Host "built $(Join-Path $outDir 'shadow_casters_unit.exe')"
