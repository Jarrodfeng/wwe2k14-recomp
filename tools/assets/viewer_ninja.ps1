# S115 VIEWERINC (docs\research\s115\VIEWERINC.md): the asset viewer's own ninja tree. tools\assets\build_viewer.ps1 computes the flag set and the
# source list exactly as before, then Invoke-ViewerNinja writes <ObjDir>\build.ninja from them and runs ninja there, so an unchanged unit is never
# recompiled:
#   * every unit is an edge with clang's depfile (-MD, deps = gcc: ninja keeps it in <ObjDir>\.ninja_deps); a source or a header it reads that changed
#     (or is gone) rebuilds that unit only;
#   * an edge whose command line changed is rebuilt (ninja hashes each command into <ObjDir>\.ninja_log): -O1 (a proof build, WWE2K14_PROOF_BUILD=1)
#     against -O2 (the player's build), -Extra, -DebugUi, the XEX key define, another clang;
#   * the precompiled header (S115 PCHOPT, src\pch_tools.h, compiled with the units' own flags) is an edge of its own with its depfile, and every unit
#     depends on it: a header inside it that changed rebuilds the PCH and then every unit (clang refuses a stale PCH anyway);
#   * the link is an edge: no object changed = no link.
#   * S115 TREEOBJS: every compile (the units, the PCH, Dear ImGui) runs through tools\compile\obj_store.py from the tree root with the tree's paths
#     relative, and a unit's object is first looked up in the object store shared by the main checkout and every worktree (key: the unit's preprocessed
#     text + its arguments + clang). A fresh worktree's build takes main's object for every unit whose text is the same ("K of them served ...").
# Why its own tree and not the play build's CMake tree: the viewer is a standalone tool (Session 96: "compile only; no game, no run lock") with its own
# flags (static C runtime, -std=c++20, no forced src\pch_units.h); why not tools\scene\rig_objs.ps1 (ONE rig flag set by
# design) or tools\compile\unit_cache.py (no PCH edge; this build is a PowerShell script tools\filecensus\make_census_build.py copies by text).
# One named mutex per object folder (tools\wrestler\atomic_build.ps1 Enter-ExeBuild): two builds of one tree never run ninja at once.
# The build prints "viewer: N of M unit(s) compiled ..." from ninja's own status lines (NINJA_STATUS), and the time the ninja step took.
# build.ninja holds the command lines, so the XEX key define sits in it as it sat on the command line before (out\ is never committed).
. (Join-Path $PSScriptRoot '..\wrestler\atomic_build.ps1')

function ConvertTo-NinjaPath([string]$p) {
  # a path in a build line: $, space and : are escaped ($$, '$ ', $:)
  return ($p -replace '\$', '$$$$' -replace ' ', '$$ ' -replace ':', '$$:')
}

function ConvertTo-NinjaArgs([string[]]$a) {
  # command-line words for a variable: quoted for CreateProcess when they hold a space or a quote, $ escaped for ninja
  return (@($a | Where-Object { $_ -ne $null -and $_ -ne '' } | ForEach-Object {
    $w = "$_"
    if ($w -match '[\s"]') { $w = '"' + ($w -replace '"', '\"') + '"' }
    $w -replace '\$', '$$$$'
  }) -join ' ')
}

function Invoke-ViewerNinja {
  param(
    [Parameter(Mandatory = $true)][string]$ObjDir,     # the tree: build.ninja, .ninja_log, .ninja_deps, the objects and the PCH
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$PchHeader,  # src\pch_tools.h
    [Parameter(Mandatory = $true)][string]$Opt,        # -O1 / -O2 (the units and the PCH)
    [string[]]$Flags = @(),                            # everything between -std=c++20 and the source: the defines, -Wno-..., the includes, -Extra
    [Parameter(Mandatory = $true)][string[]]$Sources,  # absolute paths, in link order
    [Parameter(Mandatory = $true)][string[]]$ObjNames, # the object of each source (no folder, no .o)
    [string[]]$PlainSources = @(),                     # Dear ImGui: compiled with -PlainFlags (no PCH) into <ObjDir>\imgui\<leaf>.o, linked after the units
    [string[]]$PlainFlags = @(),                       # everything before the source for those (their own -O2)
    [string[]]$LinkInputs = @(),                       # files the link reads through $Libs (SDL3-static.lib): a newer one relinks
    [string[]]$Libs = @(),
    [int]$Jobs = [Environment]::ProcessorCount         # S115 ADMITLEDGER: each compile is admitted per launch by the machine-wide ledger (obj_store.py)
  )
  $ninja = (Get-Command ninja -ErrorAction SilentlyContinue).Source
  if (-not $ninja) { throw 'ninja not found (tools\env.ps1 loads the Visual Studio developer environment that carries it)' }
  $cxx = (Get-Command clang++ -ErrorAction Stop).Source
  $treeRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path   # S115 TREEOBJS: the tree this script is in (make_census_build's copy dot-sources it from there too)
  $store = @((Get-Command py -ErrorAction Stop).Source, '-I', (Join-Path $treeRoot 'tools\compile\obj_store.py'), 'cc', '--root', $treeRoot)
  New-Item -ItemType Directory -Force $ObjDir | Out-Null
  $pchName = 'pch_tools.pch'
  $L = New-Object System.Collections.Generic.List[string]
  $L.Add('# written by tools\assets\viewer_ninja.ps1 (Invoke-ViewerNinja) on every build; edits here are lost')
  $L.Add('ninja_required_version = 1.10')
  $L.Add('cxx = ' + (ConvertTo-NinjaArgs @($cxx)))
  $L.Add('opt = ' + (ConvertTo-NinjaArgs @($Opt)))
  $L.Add('flags = ' + (ConvertTo-NinjaArgs $Flags))
  $L.Add('libs = ' + (ConvertTo-NinjaArgs $Libs))
  $L.Add('plainflags = ' + (ConvertTo-NinjaArgs $PlainFlags))
  $L.Add('store = ' + (ConvertTo-NinjaArgs $store))
  $L.Add('pchmap = ' + (ConvertTo-NinjaArgs @('--pch', "$pchName=$PchHeader")))   # (the store keys a unit by the header's text, not the .pch)
  $L.Add('rule plain')
  $L.Add('  command = $store -- $cxx -c $plainflags -MD -MF $out.d $in -o $out')
  $L.Add('  depfile = $out.d')
  $L.Add('  deps = gcc')
  $L.Add('  description = CXX $out')
  $L.Add('rule pch')
  $L.Add('  command = $store -- $cxx $opt -std=c++20 -x c++-header $flags -MD -MF $out.d $in -o $out')
  $L.Add('  depfile = $out.d')
  $L.Add('  deps = gcc')
  $L.Add('  description = PCH $out')
  $L.Add('rule cxx')
  $L.Add("  command = `$store `$pchmap -- `$cxx `$opt -std=c++20 -c -include-pch $pchName `$flags -MD -MF `$out.d `$in -o `$out")
  $L.Add('  depfile = $out.d')
  $L.Add('  deps = gcc')
  $L.Add('  description = CXX $out')
  $L.Add('rule link')
  $L.Add('  command = $cxx -O2 -Wno-unused-command-line-argument $in -o $out $libs')
  $L.Add('  description = LINK $out')
  $L.Add("build ${pchName}: pch $(ConvertTo-NinjaPath $PchHeader)")
  $objs = New-Object System.Collections.Generic.List[string]
  $seen = @{}
  for ($i = 0; $i -lt $Sources.Count; $i++) {
    $o = $ObjNames[$i] + '.o'
    $objs.Add($o)
    if ($seen.ContainsKey($o)) { continue }
    $seen[$o] = $true
    $L.Add("build $(ConvertTo-NinjaPath $o): cxx $(ConvertTo-NinjaPath $Sources[$i]) | $pchName")
  }
  foreach ($s in $PlainSources) {
    $o = 'imgui\' + [IO.Path]::GetFileName($s) + '.o'
    $objs.Add($o)
    $seen[$o] = $true
    $L.Add("build $(ConvertTo-NinjaPath $o): plain $(ConvertTo-NinjaPath $s)")
  }
  $ins = @($objs | ForEach-Object { ConvertTo-NinjaPath $_ })
  $imp = if ($LinkInputs.Count) { ' | ' + (@($LinkInputs | ForEach-Object { ConvertTo-NinjaPath $_ }) -join ' ') } else { '' }
  $L.Add("build $(ConvertTo-NinjaPath $Exe): link $($ins -join ' ')$imp")
  $L.Add("default $(ConvertTo-NinjaPath $Exe)")
  $lock = Enter-ExeBuild $ObjDir
  try {
    [IO.File]::WriteAllText((Join-Path $ObjDir 'build.ninja'), (($L -join "`n") + "`n"))
    $oldStatus = $env:NINJA_STATUS
    $env:NINJA_STATUS = '[%f/%t] '
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $built = 0; $served = 0; $pch = $false; $linked = $false
    try {
      & $ninja -C $ObjDir -j $Jobs 2>&1 | ForEach-Object {
        $line = "$_"
        if ($line -match '^\[\d+/\d+\] (CXX|PCH|LINK) ') {
          switch ($Matches[1]) { 'CXX' { $built++ } 'PCH' { $pch = $true } 'LINK' { $linked = $true } }
        } elseif ($line -match '^\[objstore\] served ') {
          $served++   # (S115 TREEOBJS: this unit's object came from the shared store, tools\compile\obj_store.py)
        } elseif ($line.Trim() -and $line -ne 'ninja: no work to do.' -and $line -notmatch "^ninja: (Entering|Leaving) directory") {
          Write-Host $line   # warnings, errors, FAILED: lines
        }
      }
      $rc = $LASTEXITCODE
    } finally { $env:NINJA_STATUS = $oldStatus }
    $units = $seen.Count
    Write-Host ("viewer: {0} of {1} unit(s) compiled{2}, {3} up to date, {4} in {5:N1} s ({6}); {7} of them served from the object store" -f $built, $units,
      $(if ($pch) { ' + the PCH' } else { '' }), ($units - $built), $(if ($linked) { 'linked' } else { 'no link' }), $sw.Elapsed.TotalSeconds, $ObjDir, $served)
    if ($rc -ne 0) { throw "the viewer build failed (ninja exit $rc; the FAILED: lines above)" }
  } finally { Exit-ExeBuild $lock }
}
