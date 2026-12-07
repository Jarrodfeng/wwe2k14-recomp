# Builds the asset viewer: src\assets\view\*.cpp + the test seam -> out\tools\wwe2k14_assets.exe.
# Compile only; no game, no run lock. Windows subsystem with main() (no console window when the launcher starts it). The integration swaps loader_seam_test.cpp for the real seam (pass -Seam <file.cpp>).
# Also copies the exe to out\build\win-amd64-release\ when that folder exists (the launcher's ASSET VIEWER button looks for it beside itself).
# Usage: pwsh -NoProfile -File tools\assets\build_viewer.ps1 [-Seam path\to\seam.cpp] [-Extra "extra clang args"] [-DebugUi]
# -DebugUi (Session 98 phone fixes): Dear ImGui's recoverable errors assert and show their tooltip again (a player build only logs them, ui.cpp Init).
param([string]$Seam = '', [string[]]$Extra = @(), [switch]$DebugUi, [string]$Backend = '')  # S101 lane 6: -Backend rdr adds the "rdr" backend (our renderer + the scene front-end) -> out\tools\wwe2k14_assets_rdr.exe
if ($DebugUi) { $Extra += '-DWWE_VIEWER_DEBUG' }
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir $(if ($Backend -eq 'rdr') { 'wwe2k14_assets_rdr.exe' } else { 'wwe2k14_assets.exe' })  # S101 lane 6
$v = Join-Path $repo 'src\assets\view'
# Session 96: the default is the real seam (the player's game files); -Seam test builds the built-in test model.
if (-not $Seam) { $Seam = Join-Path $v 'loader_seam_game.cpp' } elseif ($Seam -eq 'test') { $Seam = Join-Path $v 'loader_seam_test.cpp' }
$stb = Join-Path $repo 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) {  # a worktree has no thirdparty folder: use the main checkout's
  $stb = Join-Path (Resolve-Path (Join-Path $repo '..\..\..')).Path 'thirdparty\rexglue-sdk-src\thirdparty\stb'
}
# Session 98 (Arena Viewer UI): Dear ImGui core + the win32 / dx11 backends, from the SDK's copy (the main checkout's when in a worktree).
# Session 98 (phone port): + the sdl3 / vulkan backends (--backend vk). SDL3 = built below from the SDK source (also SDL_SavePNG for
# shots); Vulkan = the SDK source's headers (the loader is opened at run time: vk_loader.cpp).
# S115 VIEWERINC: Dear ImGui and the viewer's own sources are edges of the viewer's own ninja tree (below; Dear ImGui at -O2 without the PCH, in the
# tree's imgui\ folder): only what changed is compiled. (The stamp this replaced, out\tools\imgui_obj\stamp.txt, never matched: its text ended in a
# space that the read's Trim() dropped, so the eight objects were recompiled on every run.)
$imgui = Join-Path $repo 'thirdparty\rexglue-sdk-src\thirdparty\imgui'
if (-not (Test-Path (Join-Path $imgui 'imgui.h'))) {
  $imgui = Join-Path (Resolve-Path (Join-Path $repo '..\..\..')).Path 'thirdparty\rexglue-sdk-src\thirdparty\imgui'
}
$vkh = Join-Path (Split-Path $imgui -Parent) 'vulkan-headers\include'
# SDL3: built here once from the SDK source tree, static with the STATIC C runtime (/MT, like the rest of this exe: no VC runtime
# DLLs needed - the SDK install's SDL3-static.lib is /MD and pulled VCRUNTIME140.dll in). out\tools\sdl3_mt\SDL3-static.lib.
$sdlSrc = Join-Path (Split-Path $imgui -Parent) 'sdl3'
$sdlBuild = Join-Path $outDir 'sdl3_mt'
$sdlLib = Join-Path $sdlBuild 'SDL3-static.lib'
# S115 CREALBUILD (docs\research\s115\CREALBUILD.md): a landing / lane worktree has no thirdparty, so $sdlSrc above IS the main checkout's SDK source, and main's
# out\tools\sdl3_mt\SDL3-static.lib is built from that very source with the cmake line below: link it in place (read only) instead of configuring and
# compiling SDL3 again in every fresh worktree (VIEWRDR V1's proof: 42 s of its 173.8 s rdr build). A tree with its own thirdparty builds its own, as before.
$mainRoot = (Resolve-Path (Join-Path $repo '..\..\..')).Path
$mainSdlLib = Join-Path $mainRoot 'out\tools\sdl3_mt\SDL3-static.lib'
if (-not (Test-Path $sdlLib) -and $sdlSrc.StartsWith((Join-Path $mainRoot 'thirdparty\'), [StringComparison]::OrdinalIgnoreCase) -and (Test-Path $mainSdlLib)) { $sdlLib = $mainSdlLib }
if (-not (Test-Path $sdlLib)) {
  & cmake -S $sdlSrc -B $sdlBuild -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_INSTALL=OFF -DSDL_CAMERA=OFF -DSDL_GPU=OFF -DSDL_AUDIO=OFF | Out-Null
  & cmake --build $sdlBuild | Out-Null
  if (-not (Test-Path $sdlLib)) { throw "SDL3 build failed ($sdlBuild)" }
}
$sdlInc = Join-Path $sdlSrc 'include'
$defs = @('-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_CRT_SECURE_NO_WARNINGS', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING', '-DIMGUI_IMPL_VULKAN_NO_PROTOTYPES', '-DWWE_VIEWER_VK')
$imguiSrcs = @(@('imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp', 'backends\imgui_impl_win32.cpp', 'backends\imgui_impl_dx11.cpp', 'backends\imgui_impl_sdl3.cpp', 'backends\imgui_impl_vulkan.cpp') | ForEach-Object { Join-Path $imgui $_ })
$imguiFlags = @('-O2', '-std=c++20') + $defs + @('-Wno-unused-command-line-argument', '-I', $imgui, '-I', $vkh, '-I', $sdlInc) + @($Extra)
$inc = @('-I', $stb, '-I', (Split-Path $stb -Parent), '-I', (Join-Path $repo 'src\launcher'), '-I', $imgui, '-I', $sdlInc, '-I', $vkh)   # S111 OLDCHAIN: + the SDK's thirdparty folder (<xxHash/xxhash.h> for renderer_rdr.cpp's effect_table_build.h in a worktree)
# Session 98 (stance, src\assets\stance_table.h): the retail XEX key, taken from the SDK source at build time (not kept in this repo), so
# the viewer can read the stance table from the player's own default.xex. Missing = the viewer falls back to one stance for everyone.
$xexMod = Join-Path (Split-Path (Split-Path $imgui -Parent) -Parent) 'src\system\xex_module.cpp'
if ((Test-Path $xexMod) -and ((Get-Content $xexMod -Raw) -match 'xe_xex2_retail_key\[16\]\s*=\s*\{([^}]*)\}')) {
  $inc += @("-DWWE_XEX_RETAIL_KEY=$((($Matches[1] -split ',') | ForEach-Object { $_.Trim() } | Where-Object { $_ }) -join ',')")
} else { Write-Host "warning: no XEX key in $xexMod (the stance table is then read from --guest_image only)" }
$names = @('scene_record_out', 'viewer_main', 'renderer', 'render_shared', 'renderer_d3d11', 'renderer_vk', 'vk_loader', 'shot', 'platform_win32', 'platform_sdl', 'ui', 'ui_light',
           'ui_backend_win32_dx11', 'ui_backend_sdl3_vk', 'post', 'shadow', 'pick', 'ui_inspect', 'render_job', 'ui_path', 'ui_timeline', 'ui_mods', 'ui_importer', 'ui_attires', 'ui_tron_editor', 'mods_win32',
           'video_player')
$srcs = @($names | ForEach-Object { Join-Path $v "$_.cpp" }) + @($Seam)
$srcs += @(Join-Path $repo 'src\importer\importer_core.cpp')  # Session 98: the Superstar Importer core (src\importer\importer_core.h)
$srcs += @(Join-Path $repo 'src\assets\asset_load.cpp')   # S115 ASSETONE: the asset loader's bodies (src\assets\asset_load.h is declarations only; loader_seam_game.cpp calls them)
# S101 lane 6: the "rdr" backend: the viewer's own sources get -DWWE_VIEWER_RDR, plus our renderer (src\renderer, not the player) and the scene front-end.
$vdefs = $defs
if ($Backend -eq 'rdr') {
  $vdefs = $defs + '-DWWE_VIEWER_RDR'
  $srcs += @(Join-Path $v 'renderer_rdr.cpp')
  $srcs += @((Join-Path $v 'renderer_own.cpp'), (Join-Path $v 'ui_backend_rdr.cpp'))  # S115 V1WINDOW: --backend own (our renderer in a window) and its UI backend
  $srcs += @('pick_own' | ForEach-Object { Join-Path $v "$_.cpp" })  # S115 V6PICK: click-to-inspect on our renderer (its pass, src\renderer_scene\pick_pass.cpp, is a scene unit of CMakeLists' list below)
  $srcs += @(Get-ChildItem (Join-Path $repo 'src\renderer') -Recurse -Filter '*.cpp' | Where-Object { $_.FullName -notmatch '\\player\\|_test\.cpp$' } | Select-Object -ExpandProperty FullName)
  # S115 V0GATE: the scene units are the GAME's own list, read from CMakeLists.txt (every src/renderer_scene/*.cpp and src/assets/*.cpp line of
  # set(WWE2K14_SOURCES ...)), not a hand list: the hand list of five (S101-S103) went stale while the game's grew to ~40, so a unit the front end
  # comes to need is here the day the game's build takes it. src/assets: the scene units' file readers (crowd_body, ring_game_space, ...). A unit that
  # includes the SDK (<rex/...>: it reads guest memory, node_alias_guest.cpp) is left out: the viewer has no guest.
  $frontEnd = Join-Path $repo 'src\renderer_scene\front_end.cpp'   # (tools\filecensus\make_census_build.py swaps this path for its patched copy)
  $cm = [IO.File]::ReadAllText((Join-Path $repo 'CMakeLists.txt'))
  if ($cm -notmatch '(?s)set\(WWE2K14_SOURCES(.*?)\n\)') { throw 'build_viewer: no set(WWE2K14_SOURCES ...) block in CMakeLists.txt (the rdr build takes its scene units from it)' }
  $scene = @([regex]::Matches($Matches[1], '(?m)^\s*(src/(?:renderer_scene|assets)/\w+\.cpp)') | ForEach-Object { Join-Path $repo ($_.Groups[1].Value -replace '/', '\') } |
             Where-Object { [IO.File]::ReadAllText($_) -notmatch '#include\s*[<"]rex/' })
  if ($scene.Count -lt 10) { throw "build_viewer: only $($scene.Count) scene units in CMakeLists.txt's WWE2K14_SOURCES (the parse broke?)" }
  $srcs += @($scene | ForEach-Object { if ([IO.Path]::GetFileName($_) -eq 'front_end.cpp') { $frontEnd } else { $_ } } | Where-Object { $srcs -notcontains $_ })
  # S115 V2WRITER: the viewer's scene drawn by LiveSceneDraw (scene_draw_own.cpp), its asset source (viewer_assets.cpp) and the hidden rdr_record backend
  $srcs += @('viewer_assets', 'scene_draw_own', 'renderer_record', 'final_own' | ForEach-Object { Join-Path $v "$_.cpp" })   # S115 V3LIGHTPOST: final_own (the final 2D rows, the display curve)
}
# S101 lane 14: the `record` command (scene_record_out.cpp + the record file code of src\renderer_scene); PC only (the phone build does not define it).
$vdefs = $vdefs + '-DWWE_VIEWER_RECORD'
$srcs += @(Join-Path $repo 'src\renderer_scene\record_io.cpp')
$srcs += @('scene_writer', 'writer_models', 'writer_arena', 'writer_lights', 'writer_post' | ForEach-Object { Join-Path $v "$_.cpp" })   # S115 V2WRITER: the one writer of the viewer's record (scene_writer.h); S115 V3LIGHTPOST: + lights, post
# S115 V2ROWS: the game's own arena and crowd writers the viewer's record is written through (writer_arena.cpp), and the crowd's file readers they use
$srcs += @(Join-Path $repo 'src\scene_live\arena_contrib.cpp')
$srcs += @(Join-Path $repo 'src\scene_live\crowd_contrib.cpp')
$srcs += @(Join-Path $repo 'src\assets\crowd_body.cpp')
$srcs += @(Join-Path $repo 'src\assets\crowd_prop_game_space.cpp')
$srcs = @($srcs | Select-Object -Unique)   # S115 V0GATE: a unit two lists name (record_io.cpp: the game's scene list and the record command) is linked once
# (objects of src\renderer and src\renderer_scene get a prefix: the renderer's renderer.cpp shares a name with the viewer's)
function ObjName($p) { $n = [IO.Path]::GetFileNameWithoutExtension($p); if ($p -like '*\src\renderer_scene\*') { "scene_$n" } elseif ($p -like '*\src\renderer\*') { "rdr_$n" } else { $n } }
$vobj = Join-Path $outDir $(if ($Backend -eq 'rdr') { 'viewer_obj_rdr' } else { 'viewer_obj' })
New-Item -ItemType Directory -Force $vobj | Out-Null
# S115 PCHOPT: a proof build (tools\handback\prove.py sets WWE2K14_PROOF_BUILD=1 for its steps) compiles the viewer's own units at -O1; the player's build
# (make_release.ps1, a hand build) at -O2. On x64 with no -ffast-math and no -march / -mfma nothing is fused or reassociated, so float results match at both
# levels (the rig's pixel compares already run at -O1, build_rig.ps1). The Dear ImGui objects above stay -O2 (cached across builds). A proof build never
# replaces the copy in out\build\win-amd64-release (the end of this script).
$proof = $env:WWE2K14_PROOF_BUILD -eq '1'
$opt = if ($proof) { '-O1' } else { '-O2' }
# S115 PCHOPT: the STL (+ Dear ImGui) every unit parses, precompiled once per build with the units' own flags (src\pch_tools.h; clang refuses a PCH whose flags differ).
# S115 VIEWERINC: the PCH, the units and the link are edges of the viewer's own ninja tree ($vobj\build.ninja, tools\assets\viewer_ninja.ps1
# Invoke-ViewerNinja): an unchanged unit is never recompiled, an edge whose flags changed is.
$libs = @('-Wl,/SUBSYSTEM:WINDOWS,/ENTRY:mainCRTStartup', '-ld3d11', '-ldxgi', '-ld3dcompiler', '-lwindowscodecs', '-lole32', '-luser32', '-luuid', '-lshell32', '-ldwmapi', '-lgdi32', '-lcomdlg32', '-lmfplat', '-lmfreadwrite', '-lmfuuid', '-lshlwapi', '-lpropsys',
          $sdlLib, '-lsetupapi', '-lwinmm', '-limm32', '-lversion', '-loleaut32', '-lcfgmgr32', '-ladvapi32', '-lhid')
. (Join-Path $repo 'tools\assets\viewer_ninja.ps1')
# S115 ADMITLEDGER: ninja runs at the thread count; every compile (tools\compile\obj_store.py, the rules' launcher) reserves its own price in the
# machine-wide ledger (tools\admit\admit_ledger.py) as it starts and waits there while memory is short: no -j sized from one memory reading.
$jobs = [Environment]::ProcessorCount
if ("$env:WWE_BUILD_PARALLEL" -match '^\d+$' -and [int]$env:WWE_BUILD_PARALLEL -ge 1) { $jobs = [Math]::Min($jobs, [int]$env:WWE_BUILD_PARALLEL) }   # the manual override
Invoke-ViewerNinja -ObjDir $vobj -Exe $exe -PchHeader (Join-Path $repo 'src\pch_tools.h') -Opt $opt -Flags (@($vdefs) + @('-Wno-unused-command-line-argument') + @($inc) + @($Extra)) `
  -Sources $srcs -ObjNames @($srcs | ForEach-Object { ObjName $_ }) -PlainSources $imguiSrcs -PlainFlags $imguiFlags -LinkInputs @($sdlLib) -Libs $libs -Jobs $jobs
Write-Host "built $exe"
$rel = Join-Path $repo 'out\build\win-amd64-release'
if ((Test-Path $rel) -and $Backend -ne 'rdr' -and -not $proof) { Copy-Item -Force $exe (Join-Path $rel 'wwe2k14_assets.exe'); Write-Host "copied to $rel" }
