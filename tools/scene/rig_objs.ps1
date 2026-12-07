# S115 RIGREUSE (docs\research\s115\RIGREUSE.md): ONE compile of the dev renderer for the offline tools. tools\scene\build_rig.ps1 (frame_rig.exe and its units),
# tools\renderer\build.ps1 (rplay.exe, dev) and tools\fview\build.ps1 (fview.exe, dev) compile the sources they share (src\renderer, the scene front end, the asset readers,
# tools\fview\session_deps.txt) through Build-RigObjects: ONE flag set (Get-RigFlags: -O1 -g -std=c++20, RDR_DEV, rplay's warnings with -Werror=switch, the SDK's Vulkan
# headers first = the game's version) into ONE
# folder per tree (out\tools\rig_obj). A source two of them link is compiled once per tree; each tool still links exactly the sources it names (its own units, such as
# src\renderer\player or src\fview, keep its own flags and folder). A fresh tree (a landing's worktree, its reviewer's) gets every unchanged unit from the shared sccache
# (tools\cxx_cache.ps1: preprocessor mode, repo-relative paths): the arguments are the same text in every tree, and the same text the rig used before this file.
# Not the game build's objects: the game compiles these units -O3 -DNDEBUG -std=gnu++23 against the DLL C runtime, with src\pch_units.h forced in and without RDR_DEV
# (the rigs' plants, a Problem that stops a dev build), and no landing or review builds them (their compile is tools\compile\game_syntax.py, -fsyntax-only).
# Use, after tools\env.ps1 and tools\cxx_cache.ps1 are dot-sourced (cxx_cache.ps1 sets $cxx0 / $cxxRest and makes the repo root the current directory):
#   . (Join-Path $repo 'tools\scene\rig_objs.ps1')
#   $objs = @(Build-RigObjects -Repo $repo -Sources $absolutePaths)    -> the object of each source, in order (a source named twice is compiled once)
# An object is rebuilt when it is missing, has no .d file (-MMD: tools\cxx_cache.ps1 adds it to every compile), or its source or a file its .d lists is newer (an edited
# renderer_parts\*.inc counts: the rig's old rule looked at *.h / *.hpp only) or GONE (ninja's rule: a deleted header can flip a __has_include branch, as in
# src\renderer_scene\ring_hash.h, with no file newer than the object). clang 23 lists an #embed input in the .d too, and sccache's preprocessor key holds its bytes.
# A file whose content changed while its mtime went BACK is not seen (an mtime rule; git checkout / merge always write the time of the checkout).
# out\tools\rig_obj\flags.sha1 holds the hash of the flag set (the same array the compile line uses): a change, or a folder without the file, rebuilds every object.
# One named mutex per folder: two builds of one tree (prove.py runs three commands side by side, check_units two) never write one object at once.
. (Join-Path $PSScriptRoot '..\admit\Admit.ps1')
. (Join-Path $PSScriptRoot '..\wrestler\atomic_build.ps1')

function Get-RigFlags([string]$Repo) {
  # -> Args: the rig's compile flags, everything before the source and -o (paths inside the repo made repo-relative by ConvertTo-CxxRel; thirdparty stays absolute, the
  # main checkout's in a worktree). ONE array: Build-RigObjects compiles with it AND hashes it into flags.sha1, so the stamp cannot miss a flag; tools\memory\rig_unit_line.ps1
  # measures with it.
  $stb = Join-Path $Repo 'thirdparty\rexglue-sdk-src\thirdparty\stb'
  if (-not (Test-Path (Join-Path $stb 'stb_image.h'))) { $stb = Join-Path (Resolve-Path (Join-Path $Repo '..\..\..')).Path 'thirdparty\rexglue-sdk-src\thirdparty\stb' }
  $vkh = Join-Path (Split-Path $stb -Parent) 'vulkan-headers\include'
  $sdk = (Get-ChildItem 'C:\VulkanSDK' -Directory -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1)
  $inc = @('-I', $stb, '-I', $vkh, '-I', (Join-Path $Repo 'src\launcher'), '-I', (Split-Path $stb -Parent))   # S103 D1: + the SDK's thirdparty folder (<xxHash/xxhash.h>)
  if ($sdk) { $inc += @('-I', (Join-Path $sdk.FullName 'Include')) }
  # S115 ASSETLOAD / ASSETONE: src\assets\asset_load.h is declarations only (every build): the loader units compiled here (live_assets, crowd_body,
  # ring_game_space, loader_seam_game, session_deps.txt's *_game_space ...) see the declarations, and src\assets\asset_load.cpp holds the bodies ONCE. So every program
  # linking these objects lists asset_load.cpp: build_rig.ps1 / build_post_rig.ps1 in their sources, the dev fview / rplay through tools\fview\session_deps.txt.
  $defs = @('-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_CRT_SECURE_NO_WARNINGS', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING', '-DRDR_DEV')
  # S115 RIGREUSE review: the dev rplay's warnings stay on the units it compiled with them before (src\renderer, session_deps.txt) and reach the rig's own; -Werror=switch:
  # a missing enum case stops the build
  $warn = @('-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers', '-Wno-deprecated-declarations', '-Werror=switch')
  return [pscustomobject]@{ Args = @(@('-O1', '-g', '-std=c++20', '-c') + $defs + $warn + @('-Wno-unused-command-line-argument') + @(ConvertTo-CxxRel $inc)) }
}

function Build-RigObjects([string]$Repo, [string[]]$Sources) {
  $root = (Resolve-Path -LiteralPath $Repo).Path.TrimEnd('\')
  $rootLen = $root.Length + 1
  foreach ($s in $Sources) { if (-not $s.StartsWith($root + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "Build-RigObjects: $s is not under $root" } }
  $obj = Join-Path $root 'out\tools\rig_obj'
  New-Item -ItemType Directory -Force $obj | Out-Null
  $cflags = @((Get-RigFlags $root).Args)
  $cc = $cxx0; $ccRest = @($cxxRest)
  $objects = @($Sources | ForEach-Object { Join-Path $obj (($_.Substring($rootLen) -replace '[\\/:]', '_') + '.o') })
  $todo = @($Sources | Select-Object -Unique)
  $hash = [BitConverter]::ToString([Security.Cryptography.SHA1]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes(($cflags -join ' ')))).Replace('-', '')
  $lock = Enter-ExeBuild $obj
  try {
    $stamp = Join-Path $obj 'flags.sha1'
    if (-not (Test-Path -LiteralPath $stamp) -or "$(Get-Content -Raw -LiteralPath $stamp)".Trim() -ne $hash) {
      $old = @(Get-ChildItem -LiteralPath $obj -File | Where-Object { $_.Extension -in '.o', '.d' })
      if ($old.Count) { Write-Host "rig_objs: the flag set changed (or $obj had no flags.sha1): its $($old.Count) object / depfile(s) are rebuilt" }
      $old | Remove-Item -Force -Confirm:$false
    }
    Set-Content -LiteralPath $stamp -Value $hash
    try { $res = $todo | ForEach-Object -ThrottleLimit (Request-BuildParallel -Want 16) -Parallel {
      $o = Join-Path $using:obj (($_.Substring($using:rootLen) -replace '[\\/:]', '_') + '.o')
      $d = [IO.Path]::ChangeExtension($o, '.d')
      $stale = (-not (Test-Path -LiteralPath $o)) -or (-not (Test-Path -LiteralPath $d))
      if (-not $stale) {
        $ot = (Get-Item -LiteralPath $o).LastWriteTimeUtc
        $list = (Get-Content -Raw -LiteralPath $d) -replace '\\\r?\n', ' '
        $list = $list.Substring($list.IndexOf(': ') + 2)
        foreach ($item in (@($_) + ($list -split '(?<!\\)\s+'))) {
          $p = $item -replace '\\ ', ' '
          if (-not $p) { continue }
          if (-not [IO.Path]::IsPathRooted($p)) { $p = Join-Path $using:root $p }   # -MMD of a repo-relative compile lists repo-relative paths
          if (-not (Test-Path -LiteralPath $p) -or (Get-Item -LiteralPath $p).LastWriteTimeUtc -gt $ot) { $stale = $true; break }   # gone (S115 review) or newer
        }
      }
      if (-not $stale) { return }
      $log = & $using:cc @using:ccRest @using:cflags ($_.Substring($using:rootLen)) -o ($o.Substring($using:rootLen)) 2>&1
      if ($LASTEXITCODE -ne 0) { "FAILED $_`n" + ($log -join "`n") } else { if ($log) { Write-Host ($log -join "`n") }; "BUILT $($_.Substring($using:rootLen))" }   # (warnings printed, as rplay's loop did)
    } } finally { Release-BuildParallel }
  } finally { Exit-ExeBuild $lock }
  $bad = @($res | Where-Object { "$_" -match '^FAILED' })
  $built = @($res | Where-Object { "$_" -match '^BUILT ' } | ForEach-Object { "$_".Substring(6) })
  $tail = if ($built.Count) { ': ' + ($built -join ' ') } else { '' }
  Write-Host ("rig_objs: {0} of {1} unit(s) compiled into {2}, {3} up to date{4}" -f $built.Count, $todo.Count, $obj.Substring($rootLen), ($todo.Count - $built.Count - $bad.Count), $tail)
  $bad | ForEach-Object { Write-Host $_ }
  if ($bad.Count) { throw "clang++ failed on $($bad.Count) file(s) (tools\scene\rig_objs.ps1)" }
  return $objects
}
