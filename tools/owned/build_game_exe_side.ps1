# Session 93 (builder s93-window): build the GAME exe from the current working tree into a SIDE folder, without touching the main
# exe folder (out\build\win-amd64-release stays as it is: other builders' staged live_<Name> folders copy it).
#   & .\tools\owned\build_game_exe_side.ps1 -Out C:\Users\Jarrod\wwe2k14-recomp\out\harness\game_exe\s93window
#   then: & .\tools\owned\fast_build.ps1 -Worktree <sdk wt> -Name <n> -ExeSource C:\Users\Jarrod\wwe2k14-recomp\out\harness\game_exe\s93window
#         (fast_build re-copies the exe files from -ExeSource into live_<n>; tools\owned\preflight.ps1 -ExeSource <same> checks them)
#
# Why: our hook code in the exe is the MAIN GROUP (S115 SPLIT: src\main.cpp and the hook parts src\**\<stem>.hooks.cpp, CMakeLists.txt
# set(WWE2K14_MAIN_SOURCES ...), the object library wwe2k14_main; + the headers they include: wwe2k14_app.h ...). The 345
# generated recompiled-game objects and the SDK app sources do not depend on those, so this compiles ONLY the main group's units (with the
# main build's own flags and precompiled header, read only) into <Out> and links them with the main build's other objects (read only) into
# <Out>\wwe2k14.exe (+ .map); the tree's main group must be the build's (else exit 3). The rex*.dll next to it are NOT copied (fast_build
# stages the SDK worktree's DLLs next to the exe). Takes the BUILD class of the run lock like fast_build.
# Not for releases (the main build with its pinned SDK is the only release path).
# S110 CVARSHARD: the cvar DEFINITIONS are in src\cvars\*.cpp (tools\compile\cvar_shard.py), not in main.cpp's headers: they are compiled here too (their
# main-build commands, objects in -Out) and take their objects' places. A main build without them (older than CVARSHARD) is refused (exit 3).
param([Parameter(Mandatory)][string]$Out, [double]$LockWaitMinutes = 30)
$ErrorActionPreference = 'Stop'
$R = 'C:\Users\Jarrod\wwe2k14-recomp'
$B = "$R\out\build\win-amd64-release"
$Out = [System.IO.Path]::GetFullPath($Out).TrimEnd('\')
if ($Out -ieq $B) { 'build_game_exe_side: refusing the main exe folder'; exit 2 }
. "$R\tools\env.ps1" *> $null
. "$R\tools\runlock.ps1"
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$ninja = Get-Content -LiteralPath "$B\build.ninja"
Push-Location $B
$cmds = @(ninja -t commands wwe2k14.exe)
Pop-Location
# S115 SPLIT: every unit of the main group (a build from before the split compiles main.cpp under wwe2k14.dir: a group of one)
$groupCmds = @($cmds | Where-Object { $_ -match ' -o CMakeFiles/wwe2k14_main\.dir/\S+\.obj ' })
if (-not $groupCmds.Count) { $groupCmds = @($cmds | Where-Object { $_ -match '-o CMakeFiles/wwe2k14\.dir/src/main\.cpp\.obj ' }) }
if (-not $groupCmds.Count) { 'build_game_exe_side: no main.cpp compile command in the main build'; exit 3 }
$code = ([System.IO.File]::ReadAllLines("$R\CMakeLists.txt") | ForEach-Object { ($_ -split '#', 2)[0] }) -join "`n"
$mg = [regex]::Match($code, 'set\(\s*WWE2K14_MAIN_SOURCES\b([^)]*)\)')
$treeGroup = @((@('src/main.cpp') + $(if ($mg.Success) { @([regex]::Matches($mg.Groups[1].Value, 'src/[\w/.-]+\.(?:cpp|cc)') | ForEach-Object { $_.Value }) } else { @() })) | Sort-Object -Unique)
if ($treeGroup.Count -ne $groupCmds.Count) { "build_game_exe_side: REFUSED: the tree's main group has $($treeGroup.Count) unit(s), the main build compiles $($groupCmds.Count) (a hook part was added or removed since): rebuild it first (tools\build.ps1)"; exit 3 }
$shardCmds = @($cmds | Where-Object { $_ -match '-c C:/Users/Jarrod/wwe2k14-recomp/src/cvars/[\w.]+\.cpp$' })
$shardSrc = @(Get-ChildItem -LiteralPath "$R\src\cvars" -Filter '*.cpp' -File -ErrorAction SilentlyContinue)
if ($shardSrc.Count -ne $shardCmds.Count) { "build_game_exe_side: REFUSED: src\cvars has $($shardSrc.Count) unit(s), the main build compiles $($shardCmds.Count) (built before S110 CVARSHARD, or a unit was added since): rebuild it first (tools\build.ps1)"; exit 3 }
$shardMap = @{}
$shardCmds = @(foreach ($c in $shardCmds) {
    if ($c -notmatch '-o (CMakeFiles/wwe2k14\.dir/src/cvars/([\w.]+)\.obj)') { "build_game_exe_side: no object in the command: $c"; exit 3 }
    $shardMap[$Matches[1]] = "$Out\$($Matches[2]).obj"
    $c -replace ' -MD -MT \S+ -MF \S+', '' -replace [regex]::Escape("-o $($Matches[1])"), "-o `"$Out\$($Matches[2]).obj`""
})
# the main group's compile commands with their outputs moved: no dep file, object in -Out (named by its source path)
$groupMap = @{}
$groupCmds = @(foreach ($c in $groupCmds) {
    if ($c -notmatch '-o (CMakeFiles/wwe2k14(?:_main)?\.dir/(\S+)\.obj)') { "build_game_exe_side: no object in the command: $c"; exit 3 }
    $flat = $Matches[2] -replace '/', '_'
    $groupMap[$Matches[1]] = "$Out\$flat.obj"
    $c -replace ' -MD -MT \S+ -MF \S+', '' -replace [regex]::Escape("-o $($Matches[1])"), "-o `"$Out\$flat.obj`""
})
# the link: the object list is the build statement's explicit inputs (relative to the main build folder)
$line = $ninja | Where-Object { $_ -like 'build wwe2k14.exe: CXX_EXECUTABLE_LINKER__wwe2k14_Release *' } | Select-Object -First 1
$inputs = ($line -replace '^build wwe2k14\.exe: CXX_EXECUTABLE_LINKER__wwe2k14_Release ', '') -split ' \| ' | Select-Object -First 1
$outFwd = $Out.Replace([string][char]92, '/'); $bFwd = $B.Replace([string][char]92, '/')
$objs = $inputs -split ' ' | Where-Object { $_ } | ForEach-Object { if ($groupMap.ContainsKey($_)) { "`"$($groupMap[$_].Replace([string][char]92, '/'))`"" } elseif ($shardMap.ContainsKey($_)) { "`"$($shardMap[$_].Replace([string][char]92, '/'))`"" } else { "`"$bFwd/$_`"" } }  # (forward slashes: a response file takes a backslash as an escape)
$libsLine = $ninja | Where-Object { $_ -like '  LINK_LIBRARIES = *' } | Select-Object -First 1
$libs = $libsLine -replace '^  LINK_LIBRARIES = ', ''
$rsp = "$Out\wwe2k14.rsp"
Set-Content -LiteralPath $rsp -Value ((@($objs) -join ' ') + ' ' + $libs)
$link = "C:\PROGRA~1\LLVM\bin\CLANG_~1.EXE -nostartfiles -nostdlib -O3 -DNDEBUG -D_DLL -D_MT -Xclang --dependent-lib=msvcrt -Xlinker /subsystem:windows -Xlinker /MAP:`"$Out\wwe2k14.map`" -fuse-ld=lld-link @`"$rsp`" -o `"$Out\wwe2k14.exe`" -Xlinker /MANIFEST:EMBED -Xlinker /implib:`"$Out\wwe2k14.lib`" -Xlinker /pdb:`"$Out\wwe2k14.pdb`" -Xlinker /version:0.0"
$lock = Enter-RunLock -Name "build_game_exe_side $Out" -TimeoutMinutes $LockWaitMinutes -Mode Build
try {
  $t0 = Get-Date
  Push-Location $B
  try {
    foreach ($c in $groupCmds) {
      cmd /c "$c 2>&1"
      if ($LASTEXITCODE -ne 0) { "build_game_exe_side: a main-group unit failed ($LASTEXITCODE)"; exit 5 }
    }
    "the main group ($($groupCmds.Count) unit(s)) compiled in $([int]((Get-Date) - $t0).TotalSeconds) s"
    foreach ($c in $shardCmds) {
      cmd /c "$c 2>&1"
      if ($LASTEXITCODE -ne 0) { "build_game_exe_side: a src\cvars unit failed ($LASTEXITCODE)"; exit 5 }
    }
    cmd /c "$link 2>&1"
    if ($LASTEXITCODE -ne 0) { "build_game_exe_side: link failed ($LASTEXITCODE)"; exit 6 }
  } finally { Pop-Location }
} finally { Exit-RunLock $lock }
"built $Out\wwe2k14.exe in $([int]((Get-Date) - $t0).TotalSeconds) s"
Get-Item "$Out\wwe2k14.exe" | ForEach-Object { "{0} bytes {1}" -f $_.Length, $_.LastWriteTime }
