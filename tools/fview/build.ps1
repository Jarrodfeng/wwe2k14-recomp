# Builds fview (the frame viewer, Session 101 lane 2): out\renderer\<dev|release>\fview.exe. No SDK, no game, no run lock. Only changed files are recompiled.
#   pwsh -NoProfile -File tools\fview\build.ps1 [-Release] [-Clean]
# It compiles the renderer's own sources the way tools\renderer\build.ps1 does, MINUS src\renderer\player\ (rplay and its window), plus src\fview\*.cpp and
# Dear ImGui (core + win32 + dx11 backends, from the SDK's copy: the main checkout's when this is a worktree). Its objects live in out\renderer\<kind>\fview_obj
# so tools\renderer\build.ps1's output is never touched. The shader headers (src\renderer\shaders\spv) are used as they are: run tools\renderer\compile_shaders.py
# first when an effect changed.
param([switch]$Release, [switch]$Clean)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$kind = if ($Release) { 'release' } else { 'dev' }
$out = Join-Path $repo "out\renderer\$kind"
$objects = Join-Path $out 'fview_obj'
if ($Clean -and (Test-Path $objects)) { Remove-Item -Recurse -Force -Confirm:$false $objects }
New-Item -ItemType Directory -Force $objects | Out-Null
# S101 lane 239: two builds at once (the wrestler lanes) collided on fview_obj and on the link; one named mutex per exe serialises them (released when this process ends)
. (Join-Path $repo "tools/wrestler/atomic_build.ps1")
$null = Enter-ExeBuild (Join-Path $out 'fview.exe')

$clang = 'C:\Program Files\LLVM\bin\clang++.exe'
# S103 GX: compiles go through the shared sccache (PREPROCESSOR mode, repo-relative paths, tools\cxx_cache.ps1 as in H1): a fresh worktree / the main
# checkout after a merge only recompiles the translation units whose preprocessed text changed. WWE_NO_CCACHE=1 = plain clang++ (as before).
. (Join-Path $repo 'tools\env.ps1') | Out-Null
. (Join-Path $repo 'tools\cxx_cache.ps1')
$repoR = (Resolve-Path $repo).Path.TrimEnd([char]92); $repoLen = $repoR.Length + 1
$ccExe = if ($cxxCacheOn) { $cxx0 } else { $clang }; $ccArgs = @(if ($cxxCacheOn) { $cxxRest })
$sdk = (Get-ChildItem 'C:\VulkanSDK' -Directory | Sort-Object Name | Select-Object -Last 1).FullName
$imgui = Join-Path $repo 'thirdparty\rexglue-sdk-src\thirdparty\imgui'
if (-not (Test-Path (Join-Path $imgui 'imgui.h'))) {
  $imgui = Join-Path (Resolve-Path (Join-Path $repo '..\..\..')).Path 'thirdparty\rexglue-sdk-src\thirdparty\imgui'
}
if (-not (Test-Path (Join-Path $imgui 'imgui.h'))) { throw "Dear ImGui not found ($imgui)" }

$stb = Join-Path (Split-Path $imgui -Parent) 'stb'   # S101 lane 35: stb_image.h (crowd_body.cpp's declarations)
$flags = @('-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers', '-g', "-I$sdk\Include", "-I$imgui", "-I$stb", "-I$(Join-Path (Split-Path $stb -Parent) 'xxHash')", '-D_CRT_SECURE_NO_WARNINGS', '-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING', '-Wno-deprecated-declarations', '-MMD')   # (S101 lane 70: xxhash.h for ring_hash.h)
if ($Release) { $flags += @('-O2', '-DNDEBUG') } else { $flags += @('-O1', '-DRDR_DEV') }
$flags = @("-I$(Join-Path (Split-Path $imgui -Parent) 'vulkan-headers\include')") + $flags   # S115 RIGREUSE: the SDK's Vulkan headers first (the game's and the shared objects' version), the Vulkan SDK's after
$imguiFlags = @('-std=c++20', '-g', '-O1', "-I$imgui", '-D_CRT_SECURE_NO_WARNINGS', '-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-MMD')
# S115 RIGREUSE review: a changed flag set rebuilds this folder's objects (tools\renderer\build.ps1 keeps the same stamp). Without it an existing tree kept its src\fview
# objects compiled against the Vulkan SDK's headers and linked them with shared objects compiled against the SDK's vulkan-headers.
$flagHash = [BitConverter]::ToString([Security.Cryptography.SHA1]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes(((@($flags) + @('|') + @($imguiFlags)) -join ' ')))).Replace('-', '')
$flagStamp = Join-Path $objects 'flags.sha1'
if (-not (Test-Path $flagStamp) -or (Get-Content -Raw $flagStamp).Trim() -ne $flagHash) {
  Get-ChildItem $objects -Filter '*.o' | Remove-Item -Force -Confirm:$false
  Set-Content -Path $flagStamp -Value $flagHash
}

$renderer = @(Get-ChildItem (Join-Path $repo 'src\renderer') -Recurse -Filter '*.cpp' | Where-Object { $_.FullName -notmatch '\\src\\renderer\\player\\' -and $_.Name -notmatch '_test\.cpp$' } | Select-Object -ExpandProperty FullName)
$fview = @(Get-ChildItem (Join-Path $repo 'src\fview') -Filter '*.cpp' | Select-Object -ExpandProperty FullName)
# The sources session.cpp needs beyond src\renderer and src\fview (shader reload, the crowd drawer, the record reader, the arena bodies): one shared list,
# also read by tools\post\build_proof.ps1.
$fview += @(Get-Content (Join-Path $PSScriptRoot 'session_deps.txt') | Where-Object { $_ -and -not $_.StartsWith('#') } | ForEach-Object { Join-Path $repo $_.Trim() })
# S115 RIGREUSE: the dev build's shared sources (src\renderer but player\, and session_deps.txt) are compiled ONCE per tree with the rig's flag set into out\tools\rig_obj
# (tools\scene\rig_objs.ps1 Build-RigObjects), the objects the dev rplay and frame_rig link too; fview's own units (src\fview) and Dear ImGui go through the loop below.
# Release compiles everything below, as before.
$sharedObjects = @()
if (-not $Release) {
  . (Join-Path $repo 'tools\scene\rig_objs.ps1')
  $ownFview = @(Get-ChildItem (Join-Path $repo 'src\fview') -Filter '*.cpp' | Select-Object -ExpandProperty FullName)
  $sharedObjects = @(Build-RigObjects -Repo $repo -Sources ($renderer + @($fview | Where-Object { $ownFview -notcontains $_ })))
  $renderer = @(); $fview = $ownFview
}
$imguiSources = @('imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp', 'backends\imgui_impl_win32.cpp', 'backends\imgui_impl_dx11.cpp') | ForEach-Object { Join-Path $imgui $_ }
$jobs = @()
$jobs += $renderer | ForEach-Object { [pscustomobject]@{ Source = $_; Flags = $flags } }
$jobs += $fview | ForEach-Object { [pscustomobject]@{ Source = $_; Flags = $flags } }
$jobs += $imguiSources | ForEach-Object { [pscustomobject]@{ Source = $_; Flags = $imguiFlags } }

$failed = [System.Collections.Concurrent.ConcurrentBag[string]]::new()
. (Join-Path $PSScriptRoot '..\admit\Admit.ps1'); try { $jobs | ForEach-Object -ThrottleLimit (Request-BuildParallel -Want 12) -Parallel {   # CQW: the compile queue (tools\admit\Admit.ps1)
  $source = $_.Source
  $flagList = $_.Flags
  $oname = if ($source.StartsWith($using:repoR, 'OrdinalIgnoreCase')) { $source.Substring($using:repoLen) } else { $source }   # S103 GX: repo-relative object names (the absolute ones pushed the path past 260 characters in a worktree: sccache could not find the output)
  $object = Join-Path $using:objects (($oname -replace '[\\/:]', '_') + '.o')
  $deps = [IO.Path]::ChangeExtension($object, '.d')
  $stale = -not (Test-Path $object)
  if (-not $stale -and (Test-Path $deps)) {
    $objectTime = (Get-Item $object).LastWriteTimeUtc
    $list = (Get-Content -Raw $deps) -replace '\\\r?\n', ' '
    $list = $list.Substring($list.IndexOf(': ') + 2)
    foreach ($item in ($list -split '(?<!\\)\s+')) {
      $path = $item -replace '\\ ', ' '
      if ($path -and -not [IO.Path]::IsPathRooted($path)) { $path = Join-Path $using:repo $path }   # S103 GX: -MMD of a relative compile lists relative paths
      if ($path -and (Test-Path -LiteralPath $path) -and (Get-Item -LiteralPath $path).LastWriteTimeUtc -gt $objectTime) { $stale = $true; break }
    }
  }
  if ($stale) {
    $rel = $source.Substring($using:repoLen); $relObj = $object.Substring($using:repoLen)   # sources of the repo are named relative to it (cwd = repo root); thirdparty stays absolute
    if (-not $source.StartsWith($using:repoR, 'OrdinalIgnoreCase')) { $rel = $source; $relObj = $object }
    $text = & $using:ccExe @using:ccArgs @flagList -c $rel -o $relObj 2>&1
    if ($LASTEXITCODE -ne 0) { ($using:failed).Add("$source`n$($text -join "`n")") } elseif ($text) { Write-Host ($text -join "`n") }
  }
} } finally { Release-BuildParallel }
if ($failed.Count) { $failed | ForEach-Object { Write-Host $_ }; throw "$($failed.Count) file(s) failed to compile" }

$exe = Join-Path $out 'fview.exe'
# Link only the objects of the sources compiled above (a source that was renamed or removed leaves an old .o behind; it must not be linked).
$objectFiles = $sharedObjects + @($jobs | ForEach-Object { $oname = if ($_.Source.StartsWith($repoR, 'OrdinalIgnoreCase')) { $_.Source.Substring($repoLen) } else { $_.Source }; Join-Path $objects (($oname -replace '[\\/:]', '_') + '.o') })
Set-Content -LiteralPath (Join-Path $out 'fview_objs.txt') -Value $objectFiles   # S115 RIGREUSE: tools\fview\fview_exe.py reads the .d beside each object the exe links (the shared ones are in out\tools\rig_obj)
$missingObjects = @($objectFiles | Where-Object { -not (Test-Path $_) })
if ($missingObjects.Count) { throw "missing objects: $($missingObjects -join ', ')" }
# S101 lane 163: no object is newer than the exe -> nothing to link. Relinking an unchanged tree failed with 'permission denied' whenever another
# process (another build, a viewer) had the exe open.
if ((Test-Path $exe) -and -not @($objectFiles | Where-Object { (Get-Item $_).LastWriteTimeUtc -gt (Get-Item $exe).LastWriteTimeUtc }).Count) { Write-Host "up to date $exe"; exit 0 }
$tmpExe = Join-Path $out ("fview.tmp$PID.exe")   # lane 239: link beside, then rename into place (a running fview.exe cannot be overwritten, only renamed)
& $clang -fuse-ld=lld -g @objectFiles -luser32 -lgdi32 -ld3d11 -ldxgi -ldwmapi -lole32 -luuid -lshell32 -o $tmpExe
if ($LASTEXITCODE -ne 0) { Remove-Item (Join-Path $out "fview.tmp$PID.*") -Force -ErrorAction SilentlyContinue; throw 'link failed' }
Publish-Exe $tmpExe $exe
Show-CxxCache
Remove-Item (Join-Path $out "fview.tmp$PID.*") -Force -ErrorAction SilentlyContinue
Write-Host "built $exe"
