# Builds the offline rig's drawing half (Session 103, lane R): out\tools\frame_rig.exe = one scene record drawn from the record alone through the shared record -> frame
# library (src\renderer_scene\record_frame.h) and the scene front-end, with GameFilesSource (live_assets.cpp) as the asset source (the same loaders the live game uses).
# Compile only: no game, no run lock, no SDK. frame_rig.py runs it and makes the sheets.
#   pwsh -NoProfile -File tools\scene\build_rig.ps1 [-Clean]
param([switch]$Clean)
$ErrorActionPreference = 'Stop'
# QTF (S103, WTA fix 6, review C1): a hard timeout for the whole build, run by a watcher (tools\scene\build_watchdog.ps1) that holds a handle on THIS
# process, so a reused pid can never be hit, and on expiry kills only the compile descendants (clang++ / lld / ninja) and this script's own process.
# It only starts when this script runs as its own process (pwsh -File). Run in-process (`& build_rig.ps1` from a shell) the host shell would be the
# target, so the body is re-run in a child `pwsh -File` instead.
$isFile = $false   # run as its OWN process iff the -File argument of this process's command line is THIS script (not just any -File in a host's line)
if ([Environment]::CommandLine -match '(?i)\s-File\s+("([^"]+)"|(\S+))') {
  $fa = if ($Matches[2]) { $Matches[2] } else { $Matches[3] }
  try { $isFile = ((Resolve-Path -LiteralPath $fa -ErrorAction Stop).Path -eq $PSCommandPath) } catch { $isFile = $false }
}
if (-not $isFile) {
  $fwd = @(); if ($Clean) { $fwd += '-Clean' }
  & pwsh -NoProfile -File $PSCommandPath @fwd
  if ($LASTEXITCODE -ne 0) { throw "build_rig.ps1 failed in its child pwsh (exit $LASTEXITCODE)" }
  return
}
$wdMin = if ($env:WWE_BUILD_TIMEOUT_MIN) { [int]$env:WWE_BUILD_TIMEOUT_MIN } else { 40 }
$me = [Diagnostics.Process]::GetCurrentProcess()
$null = Start-Process pwsh -WindowStyle Hidden -ArgumentList '-NoProfile', '-File', (Join-Path $PSScriptRoot 'build_watchdog.ps1'), '-TargetPid', $me.Id, '-StartTicks', $me.StartTime.Ticks, '-Secs', ($wdMin * 60)
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
. (Join-Path $repo 'tools\cxx_cache.ps1')   # S103 H1: the shared compile cache (WWE_NO_CCACHE=1 = off)
$env:WWE_SWEEP_OWNER = '{0}:{1}' -f $me.Id, [DateTimeOffset]::new($me.StartTime).ToUnixTimeSeconds()   # QTF: AFTER the cache setup, so the sccache server never inherits it; opt-in ownership for tools\harness\proc_sweep.py: my compile children are sweepable orphans if I die
$outDir = Join-Path $repo 'out\tools'
$obj = Join-Path $outDir 'rig_obj'
if ($Clean -and (Test-Path $obj)) { Remove-Item -Recurse -Force -Confirm:$false $obj }
New-Item -ItemType Directory -Force $obj | Out-Null
# S115 RIGREUSE: the flag set and the compile are tools\scene\rig_objs.ps1 (Build-RigObjects), shared with the dev rplay (tools\renderer\build.ps1) and the dev fview
# (tools\fview\build.ps1): a source they link too (src\renderer, the scene front end, the asset readers) is compiled ONCE per tree into out\tools\rig_obj. This script names
# the rig's sources and its units' mains, and links the exes.
. (Join-Path $PSScriptRoot 'rig_objs.ps1')
$rs = Join-Path $repo 'src\renderer_scene'
$srcs = @((Join-Path $PSScriptRoot 'frame_rig.cpp'),
          (Join-Path $rs 'record_io.cpp'), (Join-Path $rs 'front_end.cpp'), (Join-Path $rs 'char_effects.cpp'), (Join-Path $rs 'shader_reload.cpp'), (Join-Path $rs 'post_pass.cpp'), (Join-Path $rs 'post_from_record.cpp'),
          (Join-Path $rs 'record_frame.cpp'), (Join-Path $rs 'record_frame_classes.cpp'), (Join-Path $rs 'rf_arena.cpp'), (Join-Path $rs 'rf_crowd.cpp'), (Join-Path $rs 'live_crowd.cpp'), (Join-Path $rs 'rf_models.cpp'),
          (Join-Path $repo 'src\renderer_scene\rf_wrestlers.cpp'), (Join-Path $repo 'src\renderer_scene\rf_c_core.cpp'), (Join-Path $repo 'src\renderer_scene\rf_arena_live.cpp'), (Join-Path $repo 'src\renderer_scene\rf_ring.cpp'), (Join-Path $repo 'src\renderer_scene\rf_props.cpp'), (Join-Path $repo 'src\renderer_scene\rf_screens.cpp'), (Join-Path $repo 'src\renderer_scene\live_flashes.cpp'), (Join-Path $repo 'src\renderer_scene\draw_lists.cpp'),  # S103 S: the class table names lane B's and lane C's appliers
          (Join-Path $rs 'live_particles.cpp'),  # S103 F: the particle probe
          (Join-Path $rs 'live_maps.cpp'), (Join-Path $rs 'live_map_shadow.cpp'), (Join-Path $rs 'live_map_circles.cpp'), (Join-Path $rs 'live_map_props.cpp'), (Join-Path $rs 'live_map_e2_input.cpp'), (Join-Path $rs 'live_map_rim.cpp'), (Join-Path $rs 'live_map_chain.cpp'), (Join-Path $rs 'live_map_plane.cpp'), (Join-Path $rs 'live_map_rope.cpp'), (Join-Path $rs 'live_map_rope_input.cpp'), (Join-Path $repo 'src\assets\ring_game_space.cpp'), (Join-Path $rs 'live_map_prelight.cpp'), (Join-Path $rs 'live_map_sweat.cpp'), (Join-Path $rs 'live_particles.cpp'), (Join-Path $rs 'frame_hooks.cpp'),  # S103 R2: lane E's maps hook and lane F's particle hook, attached as the live frame attaches them
          (Join-Path $rs 'live_assets.cpp'),  # carries its own static stb_image
          (Join-Path $repo 'src\importer\importer_core.cpp'), (Join-Path $repo 'src\assets\view\mods_win32.cpp'), (Join-Path $repo 'src\assets\view\loader_seam_game.cpp'), (Join-Path $repo 'src\assets\crowd_body.cpp'), (Join-Path $repo 'src\assets\crowd_prop_game_space.cpp'),
          (Join-Path $repo 'src\assets\asset_load.cpp'))   # S115 ASSETLOAD / ASSETONE: the loader's bodies, once (asset_load.h is declarations only)
$srcs += @(Get-ChildItem (Join-Path $repo 'src\renderer') -Recurse -Filter '*.cpp' | Where-Object { $_.FullName -notmatch '\\player\\' -and $_.Name -notlike '*_test.cpp' } | Select-Object -ExpandProperty FullName)
# The units: each links its own main after every rig object but frame_rig.cpp's (the order of the old per-unit blocks), beside frame_rig.exe.
$units = [ordered]@{
  'tools\scene\record_frame_test.cpp'    = 'record_frame_test.exe'      # the ModelCache miss-queue unit check
  'tools\scene\nr_unit.cpp'              = 'nr_unit.exe'                # S103 NR: the not-ready rule's unit
  'tools\scene\eyes_frame_unit.cpp'      = 'eyes_frame_unit.exe'        # S103 EYF: the piece-alpha proof through BuildFrame + the front end
  'tools\scene\piece_cut_frame_unit.cpp' = 'piece_cut_frame_unit.exe'   # S108 HAIR: the piece-cut draw state through the REAL FrontEnd::Record
  'tools\scene\pvr_unit.cpp'             = 'pvr_unit.exe'               # S103 PVR: the posed-vertex ring (tools\scene\build_pvr_unit.ps1 runs this script for it)
  'tools\scene\cs1b_unit.cpp'            = 'cs1b_unit.exe'              # S103 CS1B: a guest model casts into the shadow maps
  'tools\scene\piece_cast_unit.cpp'      = 'piece_cast_unit.exe'        # S111 SOCKSHADOW: a piece the owner's mesh does not draw casts nothing
  'tools\scene\crowd_page_unit.cpp'      = 'ups_page_unit.exe'          # S103 UP: the shared stage page (CrowdPages + the REAL FrontEnd)
  'tools\renderer\compute_unit.cpp'      = 'compute_unit.exe'           # S112 RCOMPUTE: the renderer's general compute on a headless renderer
  'tools\renderer\crowd_pose_unit.cpp'   = 'crowd_pose_unit.exe'        # S112 CROWDSKIN: the crowd's GPU pose against the CPU rule it replaced
  'tools\scene\model_slot_unit.cpp'      = 'model_slot_unit.exe'        # S112 RELEASEFULL: a released front-end model frees its CPU side (tools\scene\build_model_slot_unit.ps1)
  'tools\renderer\crowd_cull_unit.cpp'   = 'crowd_cull_unit.exe'        # S112 CROWDCULL-GPU: the crowd cull pass against the CPU list
  'tools\scene\sign_pictures_unit.cpp'   = 'sign_pictures_unit.exe'     # S103 CSF: the crowd signs' file pictures (tools\scene\build_sign_pictures_unit.ps1; S115 CPROOF review: linked here, on current objects)
}
$mains = @($units.Keys | ForEach-Object { Join-Path $repo $_ })
$libs = @('-lole32', '-luser32', '-luuid', '-lshell32', '-lshlwapi', '-lwindowscodecs', '-ladvapi32', '-lgdi32', '-lcomdlg32', '-lpropsys', '-lmfplat', '-lmfreadwrite', '-lmfuuid')
$exeLock = Enter-ExeBuild (Join-Path $outDir 'frame_rig.exe')   # S115 RIGREUSE: two rig builds of one tree (prove.py lines side by side) link one at a time (check_units builds the rig ONCE for its rig units: S115 CPROOF)
try {
  $all = @(Build-RigObjects -Repo $repo -Sources ($srcs + $mains))
  Show-CxxCache
  $objs = @($all[0..($srcs.Count - 1)])
  & clang++ -fuse-ld=lld -g @objs -o (Join-Path $outDir 'frame_rig.exe') @libs
  if ($LASTEXITCODE -ne 0) { throw 'frame_rig link failed' }
  Write-Host "built $(Join-Path $outDir 'frame_rig.exe')"
  # S108 SHOT-B: the rig's build stamp = the commit it was built from (tools\harness\run_verdict.py refuses a rig whose stamp differs from the game exe's). Dirty ignores untracked files, as tools\build_stamp.cmake.
  $rigGit = (& git -C $repo.Path rev-parse --short=12 HEAD).Trim()
  $rigDirty = if (@(& git -C $repo.Path status --porcelain -uno).Count) { 1 } else { 0 }
  Set-Content -LiteralPath (Join-Path $outDir 'frame_rig.stamp') -Value "git $rigGit dirty $rigDirty"
  # The rig's library = every rig object but frame_rig.cpp's main; each unit below links it with its own main. S115 CPROOF review: the out\tools\rig_objs.txt this
  # wrote (S115 RIGREUSE) is gone: its one reader, build_sign_pictures_unit.ps1, linked it WITHOUT rebuilding the objects (a pass on stale code); sign_pictures_unit is a unit here.
  $lib = @($objs | Where-Object { $_ -notmatch 'frame_rig\.cpp\.o$' })
  $k = $srcs.Count
  foreach ($m in $units.Keys) {
    $exe = $units[$m]
    & clang++ -fuse-ld=lld -g @lib $all[$k] -o (Join-Path $outDir $exe) @libs
    if ($LASTEXITCODE -ne 0) { throw "$($exe -replace '\.exe$', '') link failed" }
    Write-Host "built $(Join-Path $outDir $exe)"
    $k++
  }
} finally { Exit-ExeBuild $exeLock }
