# Builds the scene-record tools (Session 101, lane 14): out\tools\rsc_dump.exe (print a record's tables) and out\tools\rsc_draw.exe (load a
# record from a file, draw it through the scene front-end into a PNG). Compile only: no game, no run lock, no SDK.
#   pwsh -NoProfile -File tools\scene\build_rsc.ps1 [-Clean]
param([switch]$Clean)
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
. (Join-Path $repo 'tools\cxx_cache.ps1')   # S103 H1: the shared compile cache (WWE_NO_CCACHE=1 = off)
$outDir = Join-Path $repo 'out\tools'
$obj = Join-Path $outDir 'rsc_obj'
if ($Clean -and (Test-Path $obj)) { Remove-Item -Recurse -Force -Confirm:$false $obj }
New-Item -ItemType Directory -Force $obj | Out-Null
$stb = Join-Path $repo 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) { $stb = Join-Path (Resolve-Path (Join-Path $repo '..\..\..')).Path 'thirdparty\rexglue-sdk-src\thirdparty\stb' }
$vkh = Join-Path (Split-Path $stb -Parent) 'vulkan-headers\include'
$sdk = (Get-ChildItem 'C:\VulkanSDK' -Directory -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1)
$inc = @('-I', $stb, '-I', (Split-Path $stb -Parent), '-I', $vkh, '-I', (Join-Path $repo 'src\launcher'))   # S115 V2WRITER review: + the SDK's thirdparty folder (<xxHash/xxhash.h> for rsc_draw's effect_table_build.h in a worktree, as build_viewer.ps1)
if ($sdk) { $inc += @('-I', (Join-Path $sdk.FullName 'Include')) }
$defs = @('-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_CRT_SECURE_NO_WARNINGS', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING', '-DRDR_DEV')
# the viewer's loader seam needs the XEX key for the stance table (optional; without it one stance for everyone: irrelevant to a record's rigid draw)
$v = Join-Path $repo 'src\assets\view'
$srcs = @((Join-Path $PSScriptRoot 'rsc_draw.cpp'), (Join-Path $v 'loader_seam_game.cpp'), (Join-Path $repo 'src\renderer_scene\record_io.cpp'),
          (Join-Path $repo 'src\renderer_scene\front_end.cpp'), (Join-Path $repo 'src\renderer_scene\char_effects.cpp'), (Join-Path $repo 'src\renderer_scene\shader_reload.cpp'), (Join-Path $repo 'src\renderer_scene\post_pass.cpp'),  # S101 lane24: front_end.cpp calls ShaderReload; lane 34: and the post pass
          (Join-Path $repo 'src\renderer_scene\record_frame.cpp'), (Join-Path $repo 'src\renderer_scene\record_frame_classes.cpp'), (Join-Path $repo 'src\renderer_scene\rf_arena.cpp'), (Join-Path $repo 'src\renderer_scene\rf_crowd.cpp'), (Join-Path $repo 'src\renderer_scene\live_crowd.cpp'), (Join-Path $repo 'src\renderer_scene\rf_models.cpp'),  # S103 R: the shared record -> frame library
          (Join-Path $repo 'src\renderer_scene\rf_wrestlers.cpp'), (Join-Path $repo 'src\renderer_scene\rf_c_core.cpp'), (Join-Path $repo 'src\renderer_scene\rf_arena_live.cpp'), (Join-Path $repo 'src\renderer_scene\rf_ring.cpp'), (Join-Path $repo 'src\renderer_scene\rf_props.cpp'), (Join-Path $repo 'src\renderer_scene\rf_screens.cpp'), (Join-Path $repo 'src\renderer_scene\live_flashes.cpp'),  # S103 S: the class table names lane B's and lane C's appliers
          (Join-Path $repo 'src\renderer_scene\draw_lists.cpp'),  # S103 G: the kept draw lists (FrontEnd::SetDrawLists)
          (Join-Path $repo 'src\importer\importer_core.cpp'), (Join-Path $v 'mods_win32.cpp'),
          (Join-Path $repo 'src\assets\crowd_body.cpp'), (Join-Path $repo 'src\assets\crowd_prop_game_space.cpp'), (Join-Path $repo 'src\scene_live\crowd_contrib.cpp'), (Join-Path $PSScriptRoot 'crowd_make.cpp'))  # S101 lane27: the crowd contributor + its offline driver
$srcs += @(Join-Path $repo 'src\assets\asset_load.cpp')   # S115 ASSETONE: the asset loader's bodies (src\assets\asset_load.h is declarations only)
# S115 V2WRITER review: rsc_draw attaches the stage hooks DrawLive attaches (frame_hooks.cpp: the maps, the particles), so it links the GAME's scene units, read from
# CMakeLists.txt as tools\assets\build_viewer.ps1 -Backend rdr reads them (every src/renderer_scene/*.cpp and src/assets/*.cpp of set(WWE2K14_SOURCES ...); a unit that
# includes the SDK, <rex/...>, is left out: no guest here). The hand list above stays for the tools' own units (crowd_make links only those); a unit both name is linked once.
$handSrcs = $srcs
$cmText = [IO.File]::ReadAllText((Join-Path $repo 'CMakeLists.txt'))
if ($cmText -notmatch '(?s)set\(WWE2K14_SOURCES(.*?)\n\)') { throw 'build_rsc: no set(WWE2K14_SOURCES ...) block in CMakeLists.txt (rsc_draw takes its scene units from it)' }
$scene = @([regex]::Matches($Matches[1], '(?m)^\s*(src/(?:renderer_scene|assets)/\w+\.cpp)') | ForEach-Object { Join-Path $repo ($_.Groups[1].Value -replace '/', '\') } |
           Where-Object { [IO.File]::ReadAllText($_) -notmatch '#include\s*[<"]rex/' })
if ($scene.Count -lt 10) { throw "build_rsc: only $($scene.Count) scene units in CMakeLists.txt's WWE2K14_SOURCES (the parse broke?)" }
$srcs = @($srcs + $scene | Select-Object -Unique)
$srcs += @(Join-Path $v 'final_own.cpp')   # S115 V3LIGHTPOST review: the viewer record's frame end (final 2D rows, display curve), the same unit OwnScene runs (not in crowd_make: $handSrcs)
$srcs += @(Get-ChildItem (Join-Path $repo 'src\renderer') -Recurse -Filter '*.cpp' | Where-Object { $_.FullName -notmatch '\\player\\' -and $_.Name -notlike '*_test.cpp' } | Select-Object -ExpandProperty FullName)  # S102: tests carry their own main (surface_lifecycle_test.cpp), as in the fview / rplay builds
$newestHdr = (Get-ChildItem (Join-Path $repo 'src'), (Join-Path $repo 'tools/scene') -Recurse -Include *.h, *.hpp | Measure-Object LastWriteTimeUtc -Maximum).Maximum
$repoLen = $repo.Path.Length + 1
$incRel = ConvertTo-CxxRel $inc   # S103 H1: repo-relative paths (the same text in every worktree)
. (Join-Path $PSScriptRoot '..\admit\Admit.ps1'); try { $fails = $srcs | ForEach-Object -ThrottleLimit (Request-BuildParallel -Want 16) -Parallel {   # CQW: the compile queue (tools\admit\Admit.ps1)
  $name = ($_.Substring($using:repoLen) -replace '[\\/:]', '_') + '.o'
  $o = Join-Path $using:obj $name
  if ((Test-Path $o) -and (Get-Item $o).LastWriteTimeUtc -gt (Get-Item $_).LastWriteTimeUtc -and (Get-Item $o).LastWriteTimeUtc -gt $using:newestHdr) { return }
  $log = & $using:cxx0 @using:cxxRest -O1 -g -std=c++20 -c @using:defs -Wno-unused-command-line-argument @using:incRel ($_.Substring($using:repoLen)) -o ($o.Substring($using:repoLen)) 2>&1
  if ($LASTEXITCODE -ne 0) { "FAILED $_`n" + ($log -join "`n") }
} } finally { Release-BuildParallel }
$bad = @($fails | Where-Object { $_ -match '^FAILED' })
$bad | ForEach-Object { Write-Host $_ }
Show-CxxCache
if ($bad.Count) { throw "clang++ failed on $($bad.Count) file(s)" }

# rsc_dump: the record file code only
$dump = Join-Path $obj 'tools_scene_rsc_dump.cpp.o'
& $cxx0 @cxxRest -O1 -g -std=c++20 -c @defs 'tools\scene\rsc_dump.cpp' -o ($dump.Substring($repoLen))
if ($LASTEXITCODE -ne 0) { throw 'rsc_dump compile failed' }
$rio = Join-Path $obj 'src_renderer_scene_record_io.cpp.o'
& clang++ -fuse-ld=lld -g $dump $rio -o (Join-Path $outDir 'rsc_dump.exe')
if ($LASTEXITCODE -ne 0) { throw 'rsc_dump link failed' }
Write-Host "built $(Join-Path $outDir 'rsc_dump.exe')"

$objs = @($srcs | Where-Object { $_ -notmatch 'crowd_make\.cpp$' } | ForEach-Object { Join-Path $obj (($_.Substring($repoLen) -replace '[\\/:]', '_') + '.o') })
$libs = @('-lole32', '-luser32', '-luuid', '-lshell32', '-lshlwapi', '-lwindowscodecs', '-ladvapi32', '-lgdi32', '-lcomdlg32', '-lpropsys', '-lmfplat', '-lmfreadwrite', '-lmfuuid')
& clang++ -fuse-ld=lld -g @objs -o (Join-Path $outDir 'rsc_draw.exe') @libs
if ($LASTEXITCODE -ne 0) { throw 'rsc_draw link failed' }
Write-Host "built $(Join-Path $outDir 'rsc_draw.exe')"

# S101 lane27: crowd_make (the crowd contributor's offline driver): no renderer, no front end
$cm = @($handSrcs | Where-Object { $_ -notmatch '[\\/](rsc_draw|front_end|char_effects|post_pass|record_frame|record_frame_classes|rf_arena|rf_crowd|live_crowd|rf_models|rf_wrestlers|rf_c_core|rf_arena_live|rf_ring|rf_props|rf_screens|live_flashes|draw_lists|shader_reload)\.cpp$' -and $_ -notmatch '[\\/]src[\\/]renderer[\\/]' } | ForEach-Object { Join-Path $obj (($_.Substring($repoLen) -replace '[\\/:]', '_') + '.o') })   # (the hand list only: the game's scene units need the renderer)
& clang++ -fuse-ld=lld -g @cm -o (Join-Path $outDir 'crowd_make.exe') @libs
if ($LASTEXITCODE -ne 0) { throw 'crowd_make link failed' }
Write-Host "built $(Join-Path $outDir 'crowd_make.exe')"
