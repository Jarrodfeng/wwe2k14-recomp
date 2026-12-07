# Builds the renderer and its player on their own: no SDK, no game build, no run lock. Only changed files are recompiled.
#   pwsh -NoProfile -File tools\renderer\build.ps1 [-Release] [-Surface] [-Clean] [-NoShaders]
# S102 M2: -Surface = a release rplay.exe with the C runtime linked in statically (-fms-runtime-lib=static), into out\renderer\surface\, so it starts on the
# Surface Pro 6 (Windows 11 x64, Intel UHD 620) with only the Vulkan loader (vulkan-1.dll, with the Intel driver) and no VC++ redistributable.
# -NoShaders keeps the shader headers as they are: for a C++ change while someone is mid-edit on an effect.
param([switch]$Release, [switch]$Surface, [switch]$Clean, [switch]$NoShaders)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if ($Surface) { $Release = $true }
$kind = if ($Surface) { 'surface' } elseif ($Release) { 'release' } else { 'dev' }
$out = Join-Path $repo "out\renderer\$kind"
$objects = Join-Path $out 'obj'
if ($Clean -and (Test-Path $objects)) { Remove-Item -Recurse -Force -Confirm:$false $objects }
New-Item -ItemType Directory -Force $objects | Out-Null

if (-not $NoShaders) {
  & py (Join-Path $repo 'tools\renderer\compile_shaders.py')
  if ($LASTEXITCODE -ne 0) { throw 'shader compile failed' }
}

$clang = 'C:\Program Files\LLVM\bin\clang++.exe'
# S103 GX: compiles go through the shared sccache (PREPROCESSOR mode, repo-relative paths; tools\cxx_cache.ps1, as tools\fview\build.ps1). WWE_NO_CCACHE=1 = plain clang++.
. (Join-Path $repo 'tools\env.ps1') | Out-Null
. (Join-Path $repo 'tools\cxx_cache.ps1')
$ccExe = if ($cxxCacheOn) { $cxx0 } else { $clang }; $ccArgs = @(if ($cxxCacheOn) { $cxxRest })
$sdk = (Get-ChildItem 'C:\VulkanSDK' -Directory | Sort-Object Name | Select-Object -Last 1).FullName
$flags = @('-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Werror=switch', '-Wno-missing-field-initializers', '-g', "-I$sdk\Include", '-D_CRT_SECURE_NO_WARNINGS', '-MMD')
if ($Surface) { $flags += @('-fms-runtime-lib=static') }   # S102 M2
if ($Release) { $flags += @('-O2', '-DNDEBUG') } else { $flags += @('-O1', '-DRDR_DEV') }

$sources = @(Get-ChildItem (Join-Path $repo 'src\renderer') -Recurse -Filter '*.cpp' | Where-Object { $_.Name -notlike '*_test.cpp' } | Select-Object -ExpandProperty FullName)
# S101 lane 47: rplay takes the promotion switches (--crowd-ours / --arena-ours / --wrestlers-ours, src\renderer_scene\promotion_rig.h), so it links the sources fview's session.cpp needs
# (the shared list tools\fview\session_deps.txt, also read by tools\fview\build.ps1 and tools\post\build_proof.ps1). They need stb_image.h (crowd_body.cpp) and the Windows defines.
$stb = Join-Path $repo 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) { $stb = Join-Path (Resolve-Path (Join-Path $repo '..\..\..')).Path 'thirdparty\rexglue-sdk-src\thirdparty\stb' }
if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) { throw "stb_image.h not found ($stb)" }
$flags += @("-I$stb", "-I$(Join-Path (Split-Path $stb -Parent) 'xxHash')", '-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING', '-Wno-deprecated-declarations')
$flags = @("-I$(Join-Path (Split-Path $stb -Parent) 'vulkan-headers\include')") + $flags   # S115 RIGREUSE: the SDK's Vulkan headers first (the game's and the shared objects' version), the Vulkan SDK's after
$sources += @(Get-Content (Join-Path $repo 'tools\fview\session_deps.txt') | Where-Object { $_ -and -not $_.StartsWith('#') } | ForEach-Object { Join-Path $repo $_.Trim() })
# S115 RIGREUSE: the dev build's shared sources (src\renderer but player\, and session_deps.txt) are compiled ONCE per tree with the rig's flag set into out\tools\rig_obj
# (tools\scene\rig_objs.ps1 Build-RigObjects), the objects the dev fview and frame_rig link too; only rplay's own units (src\renderer\player) go through the loop below.
# Release / Surface compile everything below, as before.
$sharedObjects = @()
if ($kind -eq 'dev') {
  . (Join-Path $repo 'tools\scene\rig_objs.ps1')
  $sharedObjects = @(Build-RigObjects -Repo $repo -Sources @($sources | Where-Object { $_ -notmatch '\\src\\renderer\\player\\' }))
  $sources = @($sources | Where-Object { $_ -match '\\src\\renderer\\player\\' })
}
# S101 lane 47 (review D4): a changed flag set (a new -I / -D) rebuilds every object: the stamp holds a hash of the flags
$flagHash = [BitConverter]::ToString([Security.Cryptography.SHA1]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes(($flags -join ' ')))).Replace('-', '')
$stamp = Join-Path $objects 'flags.sha1'
if (-not (Test-Path $stamp) -or (Get-Content -Raw $stamp).Trim() -ne $flagHash) {
  Get-ChildItem $objects -Filter '*.o' | Remove-Item -Force -Confirm:$false
  Set-Content -Path $stamp -Value $flagHash
}
$failed = [System.Collections.Concurrent.ConcurrentBag[string]]::new()
. (Join-Path $PSScriptRoot '..\admit\Admit.ps1'); try { $sources | ForEach-Object -ThrottleLimit (Request-BuildParallel -Want 12) -Parallel {   # CQW: the compile queue (tools\admit\Admit.ps1)
  $source = $_
  $object = Join-Path $using:objects (($source.Substring($using:repo.Length + 1) -replace '[\\/:]', '_') + '.o')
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
    $rel = $source.Substring($using:repo.Length + 1); $relObj = $object.Substring($using:repo.Length + 1)   # sources and objects named relative to the repo (cwd = repo root)
    $text = & $using:ccExe @using:ccArgs @using:flags -c $rel -o $relObj 2>&1
    if ($LASTEXITCODE -ne 0) { ($using:failed).Add("$source`n$($text -join "`n")") } elseif ($text) { Write-Host ($text -join "`n") }
  }
} } finally { Release-BuildParallel }
if ($failed.Count) { $failed | ForEach-Object { Write-Host $_ }; throw "$($failed.Count) file(s) failed to compile" }

$exe = Join-Path $out 'rplay.exe'
$objectFiles = $sharedObjects + @($sources | ForEach-Object { Join-Path $objects (($_.Substring($repo.Length + 1) -replace '[\\/:]', '_') + '.o') })   # (only this build's sources: an old object of a removed file is not linked; S115 RIGREUSE: the dev build's shared objects first)
$missingObjects = @($objectFiles | Where-Object { -not (Test-Path $_) })
if ($missingObjects.Count) { throw "missing objects: $($missingObjects -join ', ')" }
# S101 lane 163: no object is newer than the exe -> nothing to link. Relinking an unchanged tree failed with 'permission denied' whenever another
# process (another build, a viewer) had the exe open.
if ((Test-Path $exe) -and -not @($objectFiles | Where-Object { (Get-Item $_).LastWriteTimeUtc -gt (Get-Item $exe).LastWriteTimeUtc }).Count) { Write-Host "up to date $exe"; exit 0 }
Show-CxxCache
& $clang -fuse-ld=lld -g @objectFiles -luser32 -lgdi32 -ld3d11 -ldxgi -ldwmapi -lole32 -luuid -lshell32 -o $exe
if ($LASTEXITCODE -ne 0) { throw 'link failed' }
Write-Host "built $exe"
