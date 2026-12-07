# Builds lane 130's two test exes: out\scene\arena_world_test.exe (the writer's unit test) and out\scene\arena_world_oracle.exe (the capture-side oracle).
# Compile only: no SDK, no game, no run lock.   pwsh -NoProfile -File tools\scene\build_arena_world.ps1
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$main = if ($env:RDR_MAIN_CHECKOUT) { $env:RDR_MAIN_CHECKOUT } else { 'C:\Users\Jarrod\wwe2k14-recomp' }
$out = Join-Path $repo 'out\scene'
New-Item -ItemType Directory -Force $out | Out-Null
$clang = 'C:\Program Files\LLVM\bin\clang++.exe'
$flags = @('-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers', '-g', '-O1', '-D_CRT_SECURE_NO_WARNINGS')
$srcs = @('tools\scene\arena_world_test.cpp', 'src\renderer_scene\record_io.cpp', 'src\renderer_scene\live_scene.cpp') | ForEach-Object { Join-Path $repo $_ }
& $clang @flags -fuse-ld=lld @srcs -o (Join-Path $out 'arena_world_test.exe')
if ($LASTEXITCODE -ne 0) { throw 'arena_world_test build failed' }
Write-Host "built $(Join-Path $out 'arena_world_test.exe')"
# the oracle reads the arena pac through the loader seam (like arena_rec); its objects are cached next to arena_rec's
$stb = Join-Path $main 'thirdparty\rexglue-sdk-src\thirdparty\stb'
$v = Join-Path $repo 'src\assets\view'
$inc = @('-I', $stb, '-I', (Join-Path $repo 'src\launcher'))
$defs = @('-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_CRT_SECURE_NO_WARNINGS', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING')
$osrcs = @((Join-Path $repo 'tools\scene\arena_world_oracle.cpp'), (Join-Path $v 'loader_seam_game.cpp'), (Join-Path $repo 'src\importer\importer_core.cpp'), (Join-Path $v 'mods_win32.cpp'))
$osrcs += @(Join-Path $repo 'src\assets\asset_load.cpp')   # S115 ASSETONE: the asset loader's bodies (src\assets\asset_load.h is declarations only)
$obj = Join-Path $out 'arena_world_obj'
New-Item -ItemType Directory -Force $obj | Out-Null
$repoLen = $repo.Length + 1
$objs = @()
# S115 ASSETONE review: an object is reused only when it has its depfile (-MMD) and neither its source nor any file the depfile names is newer or gone (tools\scene\rig_objs.ps1
# Build-RigObjects' rule). The old rule compared the source alone: asset_load.cpp's bodies live in src\assets\asset_load_impl.h, so a loader edit never rebuilt its object, and an
# object from before ASSETONE (no depfile; loader_seam_game's held the loader bodies inline) would have been linked beside asset_load.o.
function Test-ObjCurrent([string]$o, [string]$d, [string]$s) {
  if (-not (Test-Path -LiteralPath $o) -or -not (Test-Path -LiteralPath $d)) { return $false }
  $ot = (Get-Item -LiteralPath $o).LastWriteTimeUtc
  $list = (Get-Content -Raw -LiteralPath $d) -replace '\\\r?\n', ' '
  $list = $list.Substring($list.IndexOf(': ') + 2)
  foreach ($item in (@($s) + ($list -split '(?<!\\)\s+'))) {
    $p = $item -replace '\\ ', ' '
    if (-not $p) { continue }
    if (-not (Test-Path -LiteralPath $p) -or (Get-Item -LiteralPath $p).LastWriteTimeUtc -gt $ot) { return $false }
  }
  return $true
}
$built = @()
foreach ($s in $osrcs) {
  $o = Join-Path $obj ((($s.Substring($repoLen)) -replace '[\\/:]', '_') + '.o')
  $d = [IO.Path]::ChangeExtension($o, '.d')
  $objs += $o
  if (Test-ObjCurrent $o $d $s) { continue }
  & $clang -O1 -g -std=c++20 -c @defs -Wno-unused-command-line-argument @inc $s -o $o -MMD -MF $d
  if ($LASTEXITCODE -ne 0) { throw "compile failed: $s" }
  $built += $s.Substring($repoLen)
}
Write-Host ("arena_world_oracle: {0} of {1} object(s) compiled{2}" -f $built.Count, $osrcs.Count, $(if ($built.Count) { ': ' + ($built -join ' ') } else { '' }))
$libs = @('-lole32', '-luser32', '-luuid', '-lshell32', '-lshlwapi', '-lwindowscodecs', '-ladvapi32', '-lgdi32', '-lcomdlg32', '-lpropsys', '-lmfplat', '-lmfreadwrite', '-lmfuuid')
& $clang -fuse-ld=lld -g @objs -o (Join-Path $out 'arena_world_oracle.exe') @libs
if ($LASTEXITCODE -ne 0) { throw 'arena_world_oracle link failed' }
Write-Host "built $(Join-Path $out 'arena_world_oracle.exe')"
