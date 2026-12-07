# Builds out\tools\weapon_draw_unit.exe (S103 lane PW-3): the weapon drawer's loader and pure part on the player's own m2.pac and a capture's steps draws.
# Also syntax-checks the GPU side (src\renderer_scene\rf_props.cpp, live_assets.cpp) against the same headers as a compile check (objects, not linked). Compile only: no game, no run lock, no SDK.
#   pwsh -NoProfile -File tools\scene\build_weapon_draw_unit.ps1
# S115 UNITOBJS: every source is an object of tools\compile\unit_cc.py's cache (compiled again only when it or a file it read changed; a source under src\ is
# ONE object for every unit sharing its flag set: loader_seam_game / importer_core / mods_win32 with shadow_casters_unit, record_io with the RDR_DEV units).
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
$stb = Join-Path $repo 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) { $stb = Join-Path (Resolve-Path (Join-Path $repo '..\..\..')).Path 'thirdparty\rexglue-sdk-src\thirdparty\stb' }
$vkh = Join-Path (Split-Path $stb -Parent) 'vulkan-headers\include'
$sdk = (Get-ChildItem 'C:\VulkanSDK' -Directory -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1)
$inc = @('-I', $stb, '-I', (Split-Path $stb -Parent), '-I', (Join-Path (Split-Path $stb -Parent) 'xxHash'), '-I', $vkh, '-I', (Join-Path $repo 'src\launcher'))
if ($sdk) { $inc += @('-I', (Join-Path $sdk.FullName 'Include')) }
$defs = @('-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_CRT_SECURE_NO_WARNINGS', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING', '-DRDR_DEV')
$v = Join-Path $repo 'src\assets\view'
$srcs = @((Join-Path $PSScriptRoot 'weapon_draw_unit.cpp'), (Join-Path $v 'loader_seam_game.cpp'), (Join-Path $repo 'src\importer\importer_core.cpp'), (Join-Path $v 'mods_win32.cpp'))
$srcs += @(Join-Path $repo 'src\assets\asset_load.cpp')   # S115 ASSETONE: the asset loader's bodies (src\assets\asset_load.h is declarations only)
# compile-only: the applier (rf_props.cpp) and the loader dispatch (live_assets.cpp)
$check = @((Join-Path $repo 'src\renderer_scene\rf_props.cpp'), (Join-Path $repo 'src\renderer_scene\live_assets.cpp'))
$uc = Join-Path $repo 'tools\compile\unit_cc.py'
$flags = @('-O1', '-g', '-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers') + $defs + @('-Wno-unused-command-line-argument') + $inc
& py -I $uc cc -c @flags @check
if ($LASTEXITCODE -ne 0) { throw 'the compile-only check of rf_props.cpp / live_assets.cpp failed' }
$libs = @('-lole32', '-luser32', '-luuid', '-lshell32', '-lshlwapi', '-lwindowscodecs', '-ladvapi32', '-lgdi32', '-lcomdlg32', '-lpropsys', '-lmfplat', '-lmfreadwrite', '-lmfuuid')
& py -I $uc cc @flags @srcs -fuse-ld=lld -o (Join-Path $outDir 'weapon_draw_unit.exe') @libs
if ($LASTEXITCODE -ne 0) { throw 'weapon_draw_unit build failed' }
Write-Host "built $(Join-Path $outDir 'weapon_draw_unit.exe')"
