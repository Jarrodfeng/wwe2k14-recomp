# Session 103, lane P: out\tools\post_rig.exe = post_rig.cpp (frame_rig plus a post row put into the record -> post_from_record -> the post pass). Same sources as build_rig.ps1.
# Compile only: no game, no run lock, no SDK. post_rig.py runs it and makes the sheets.
#   pwsh -NoProfile -File tools\scene\build_post_rig.ps1 [-Clean]
param([switch]$Clean)
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
. (Join-Path $repo 'tools\cxx_cache.ps1')   # S103 H1: the shared compile cache (WWE_NO_CCACHE=1 = off)
$outDir = Join-Path $repo 'out\tools'
$obj = Join-Path $outDir 'rig_obj'
if ($Clean -and (Test-Path $obj)) { Remove-Item -Recurse -Force -Confirm:$false $obj }
New-Item -ItemType Directory -Force $obj | Out-Null
# S115 RIGREUSE review: the flag set and the compile are tools\scene\rig_objs.ps1 (Build-RigObjects), as tools\scene\build_rig.ps1's: this script wrote the same folder with
# its own copy of the flags, its own staleness rule and no lock.
. (Join-Path $PSScriptRoot 'rig_objs.ps1')
$rs = Join-Path $repo 'src\renderer_scene'
$srcs = @((Join-Path $PSScriptRoot 'post_rig.cpp'), (Join-Path $rs 'post_from_record.cpp'),
          (Join-Path $rs 'record_io.cpp'), (Join-Path $rs 'front_end.cpp'), (Join-Path $rs 'char_effects.cpp'), (Join-Path $rs 'shader_reload.cpp'), (Join-Path $rs 'post_pass.cpp'),
          (Join-Path $rs 'record_frame.cpp'), (Join-Path $rs 'record_frame_classes.cpp'), (Join-Path $rs 'rf_arena.cpp'), (Join-Path $rs 'rf_crowd.cpp'), (Join-Path $rs 'live_crowd.cpp'), (Join-Path $rs 'rf_models.cpp'), (Join-Path $rs 'live_particles.cpp'), (Join-Path $rs 'live_maps.cpp'), (Join-Path $rs 'live_map_shadow.cpp'), (Join-Path $rs 'live_map_circles.cpp'), (Join-Path $rs 'live_map_props.cpp'), (Join-Path $rs 'live_map_e2_input.cpp'), (Join-Path $rs 'live_map_rim.cpp'), (Join-Path $rs 'live_map_chain.cpp'), (Join-Path $rs 'live_map_plane.cpp'), (Join-Path $rs 'live_map_rope.cpp'), (Join-Path $rs 'live_map_rope_input.cpp'), (Join-Path $repo 'src\assets\ring_game_space.cpp'), (Join-Path $rs 'live_map_prelight.cpp'), (Join-Path $rs 'live_map_sweat.cpp'), (Join-Path $rs 'frame_hooks.cpp'),  # S103 L2: the session branch's later sources (as build_rig.ps1)
          (Join-Path $repo 'src\renderer_scene\rf_wrestlers.cpp'), (Join-Path $repo 'src\renderer_scene\rf_c_core.cpp'), (Join-Path $repo 'src\renderer_scene\rf_arena_live.cpp'), (Join-Path $repo 'src\renderer_scene\rf_ring.cpp'), (Join-Path $repo 'src\renderer_scene\rf_props.cpp'), (Join-Path $repo 'src\renderer_scene\rf_screens.cpp'), (Join-Path $repo 'src\renderer_scene\live_flashes.cpp'), (Join-Path $repo 'src\renderer_scene\draw_lists.cpp'),  # S103 S: the class table names lane B's and lane C's appliers
          (Join-Path $rs 'live_assets.cpp'),  # carries its own static stb_image
          (Join-Path $repo 'src\importer\importer_core.cpp'), (Join-Path $repo 'src\assets\view\mods_win32.cpp'), (Join-Path $repo 'src\assets\crowd_body.cpp'), (Join-Path $repo 'src\assets\crowd_prop_game_space.cpp'),
          (Join-Path $repo 'src\assets\asset_load.cpp'))   # S115 ASSETLOAD / ASSETONE: the loader's bodies, once (asset_load.h is declarations only)
$srcs += @(Get-ChildItem (Join-Path $repo 'src\renderer') -Recurse -Filter '*.cpp' | Where-Object { $_.FullName -notmatch '\\player\\' -and $_.Name -notlike '*_test.cpp' } | Select-Object -ExpandProperty FullName)
$objs = @(Build-RigObjects -Repo $repo -Sources $srcs)
Show-CxxCache
$libs = @('-lole32', '-luser32', '-luuid', '-lshell32', '-lshlwapi', '-lwindowscodecs', '-ladvapi32', '-lgdi32', '-lcomdlg32', '-lpropsys', '-lmfplat', '-lmfreadwrite', '-lmfuuid')
& clang++ -fuse-ld=lld -g @objs -o (Join-Path $outDir 'post_rig.exe') @libs
if ($LASTEXITCODE -ne 0) { throw 'post_rig link failed' }
Write-Host "built $(Join-Path $outDir 'post_rig.exe')"

