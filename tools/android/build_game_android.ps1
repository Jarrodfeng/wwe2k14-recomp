# Build the game library for Android arm64 (out\android\game-arm64-off\libmain.so, env.ps1 $AndroidDirs.Game) against the Android SDK install
# (ANDROID_PLAN.md step 3.2). Holds the run lock. Log: logs\android\game_<Run>.log.
#   pwsh -File tools\android\build_game_android.ps1 -Run g01               incremental build
#   pwsh -File tools\android\build_game_android.ps1 -Run g01 -Reconfigure  re-run CMake first
#   -KeepGoing: ninja -k 0 (every failure in one pass while porting)
#   -Target wwe2k14_recomp: only the generated code (the long part; needs none of our headers)
#   -Jobs N: default = the run lock's thread share (tools\harness\thread_share.ps1 Get-ThreadShareJobs; WWE_BUILD_PARALLEL=N caps it). S115 ANDROIDLEDGER:
#            no memory sizing here: every compile is admitted at its own launch by CMakeLists.txt's compiler launcher (tools\admit\admit_ledger.py run,
#            kinds cc.android_game_src / cc.android_generated), which waits while free memory is below that unit's price.
#   -Cache: Session 95 (process report item 6) compiles through sccache (run by the admission launcher after it admits the unit: the cache entry
#           WWE2K14_LAUNCH_CHAIN, S115 ANDROIDLEDGER). OFF by
#           default until one measured build proves it (the PCH may block hits). A build folder configured without the cache is
#           reconfigured once when -Cache is given. Stats are printed after the build. -BuildDir: another build folder (a trial).
# The generated code is main's generated\default (the PC build makes it first: no codegen.build.stamp = refused). S115 CREALBUILD: a stamp older than
# its inputs (the manifest, a config\*.toml, the PC codegen tool) is no longer refused: this build's own codegen step re-runs the PC tool, which decides
# by content. The first build compiles all the
# generated files (tens of minutes). The unstripped libmain.so is copied to out\android\symbols-off (ndk-stack; env.ps1 $AndroidDirs.Symbols).
param([string]$Run = '', [switch]$Reconfigure, [int]$Jobs = 0, [switch]$KeepGoing,
      [string]$Target = 'wwe2k14', [switch]$Cache, [string]$BuildDir = '', [switch]$Release)
. "$PSScriptRoot\..\harness\required_param_guard.ps1"   # S112 RELEASEONE: never a prompt
Assert-RequiredParams $PSBoundParameters @('Run') 'pwsh -NoProfile -File tools\android\build_game_android.ps1 -Run NAME [-Reconfigure] [-Release]'
# S115 STREAMDEL: one game build (the stream-free one, S103 ANS's -StreamFree folder out\android\game-arm64-off); -StreamFree and the stream build's
# folder out\android\game-arm64 are gone.
. "$PSScriptRoot\env.ps1"
$ErrorActionPreference = 'Continue'
. "$ProjectRoot\tools\runlock.ps1"
. "$ProjectRoot\tools\harness\folderlock.ps1"
. "$PSScriptRoot\..\harness\thread_share.ps1"

$build = if ($BuildDir) { $BuildDir } else { $AndroidDirs.Game }
# S105 ADEV: -Release = the player build, WWE2K14_RELEASE=ON (no "+dev" in the version line, IsDevBuild() false). Release and dev share
# the one folder, so the cache is checked in BOTH directions and a mismatch forces a reconfigure.
$relVal = if ($Release) { 'ON' } else { 'OFF' }
$ccRel = "$build\CMakeCache.txt"
if ((Test-Path $ccRel) -and -not (Select-String -LiteralPath $ccRel -Pattern "^WWE2K14_RELEASE:BOOL=$relVal" -Quiet)) { $Reconfigure = [switch]$true }
$sccache = ''; $launcherOpts = @()
if ($Cache) {
    $c = Get-Command sccache -ErrorAction SilentlyContinue
    $sccache = if ($c) { $c.Source } elseif (Test-Path "$env:LOCALAPPDATA\Microsoft\WinGet\Links\sccache.exe") { "$env:LOCALAPPDATA\Microsoft\WinGet\Links\sccache.exe" } else { '' }
    if ($sccache) {
        $env:SCCACHE_BASEDIRS = $ProjectRoot
        $env:SCCACHE_SERVER_PORT = '4950'   # outside fast_build's 4300-4899 range
        $env:SCCACHE_DIRECT = 'false'       # Session 95: fast_build.ps1 says why (a direct hit took another branch's object)
        & $sccache --stop-server *> $null
        # S115 ANDROIDLEDGER: sccache runs AFTER the admission ledger (CMakeLists.txt chains WWE2K14_LAUNCH_CHAIN behind tools\admit\admit_ledger.py run --no-record)
        $launcherOpts = @("-DWWE2K14_LAUNCH_CHAIN=$($sccache.Replace('\', '/'))")
        if (-not $env:SCCACHE_CACHE_SIZE) { $env:SCCACHE_CACHE_SIZE = '40G' }
        if ((Test-Path "$build\CMakeCache.txt") -and -not (Select-String -LiteralPath "$build\CMakeCache.txt" -Pattern '^WWE2K14_LAUNCH_CHAIN:[^=]*=.*sccache' -Quiet)) { $Reconfigure = $true }
    } else { "build_game_android.ps1: -Cache given but sccache is not installed; compiling without it" }
} elseif ((Test-Path "$build\CMakeCache.txt") -and (Select-String -LiteralPath "$build\CMakeCache.txt" -Pattern '^WWE2K14_LAUNCH_CHAIN:[^=]*=.*sccache' -Quiet)) {
    # Session 95 review: a folder configured with -Cache keeps the chain in CMakeCache; without -Cache clear it.
    $Reconfigure = $true; $launcherOpts = @('-DWWE2K14_LAUNCH_CHAIN=')
}
# Session 95 review: sccache's key holds the preprocessed text, not the precompiled header contents, so a changed SDK
# header would return stale objects. With -Cache the PCH is off (compiles the same headers, just slower per file).
if ($sccache) { $launcherOpts += '-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON' }
[void][System.IO.Directory]::CreateDirectory("$ProjectRoot\logs\android")
$log = "$ProjectRoot\logs\android\game_$Run.log"

$stamp = Get-Item "$ProjectRoot\generated\default\codegen.build.stamp" -ErrorAction SilentlyContinue
if (-not $stamp) { "build_game_android.ps1: no generated code (run the PC build first: tools\build.ps1)"; exit 2 }
$inputs = @(Get-Item "$ProjectRoot\wwe2k14_manifest.toml") + @(Get-ChildItem "$ProjectRoot\config\*.toml")
# Session 77 (review): the codegen tool too - a changed instruction builder must regenerate before this build (the
# fctid / fctidz fix was first compiled with the old generated statements).
$inputs += @(Get-Item "$ProjectRoot\thirdparty\rexglue-sdk-vulkan\bin\rexglue.exe", "$ProjectRoot\thirdparty\rexglue-sdk-vulkan\bin\rexruntime.dll" -ErrorAction SilentlyContinue)
# 5 s slack: a release build writes the manifest and the stamp in the same second (16:01:04, v0.2.5: 10 ms apart).
$newer = @($inputs | Where-Object { $_.LastWriteTime -gt $stamp.LastWriteTime.AddSeconds(5) })
if (-not (Test-Path "$($AndroidDirs.SdkInstall)\lib\cmake\rexglue\rexglueConfig.cmake")) {
    "build_game_android.ps1: no Android SDK install (run tools\android\build_sdk_android.ps1 first)"; exit 2
}
# The PC SDK's codegen tool (the same one tools\env.ps1 picks), so a codegen step here runs on the PC.
$pcRexglue = @("$ProjectRoot\thirdparty\rexglue-sdk-vulkan\bin\rexglue.exe", "$ProjectRoot\thirdparty\rexglue-sdk\bin\rexglue.exe") |
    Where-Object { Test-Path $_ } | Select-Object -First 1
# S115 CREALBUILD (docs\research\s115\CREALBUILD.md): a newer input is no longer refused ("run the PC build first"). This build's codegen step
# (generated\rexglue.cmake, the custom command on codegen.build.stamp: the PC tool above, depfile generated\default\codegen.d) re-runs it, and the tool
# skips or regenerates by CONTENT (its fingerprint of the manifest, config\*.toml, the xex and its own binaries, generated\default\codegen.stamp) and
# writes only the files whose text changed. The refusal sent an SDK pin whose Windows DLLs differed only in a cvar description through a whole
# EXCLUSIVE PC build first. This build then writes generated\default: its folder lock is taken below. No PC tool = the step cannot run here: refused.
if ($newer) {
    if (-not $pcRexglue) { "build_game_android.ps1: codegen is stale ($($newer.Name -join ', ') newer than the stamp) and there is no PC codegen tool: run the PC build first"; exit 2 }
    "build_game_android.ps1: codegen inputs newer than the stamp ($($newer.Name -join ', ')): this build's codegen step re-runs the PC tool (it rewrites only what changed)"
}
$genLock = @(if ($newer) { "$ProjectRoot\generated\default" })

# Session 92: BUILD class (like fast_build): this writes only under out\android (+ codegen, which PC builds - exclusive
# holders - never overlap), so it shares the PC with untimed runs instead of waiting for every game to close.
# S110 BUILDLOCK (docs\research\s110\BUILDLOCK.md): the BUILD hold stays (this compiles the main checkout's generated\default, which a PC build or a release
# rewrites under EXCLUSIVE). The folders are guarded by folder locks (tools\harness\folderlock.ps1), since build_apk.ps1 and build_launcher.ps1 android hold no
# run lock: this build's folder written, the SDK install read (build_sdk_android.ps1 writes it). Two game builds into different folders still overlap.
$lock = Enter-RunLock -Name "build_game_android.ps1 $Run" -Mode Build
try { $dirLock = Enter-FolderLocks -Read @($AndroidDirs.SdkInstall) -Write (@($build) + $genLock) -Name "build_game_android.ps1 $Run" }
catch { Exit-RunLock $lock; "build_game_android.ps1: REFUSED, nothing built: $($_.Exception.Message)"; exit 6 }
if ($Jobs -lt 1) {   # S115 ANDROIDLEDGER: the run lock's thread share; memory is admitted per compile at its launch (CMakeLists.txt's launcher, tools\admit\admit_ledger.py)
    $Jobs = Get-ThreadShareJobs -Lock $lock -Who "build_game_android.ps1 $Run" -Quiet
    if ("$env:WWE_BUILD_PARALLEL" -match '^\d+$' -and [int]$env:WWE_BUILD_PARALLEL -ge 1) { $Jobs = [Math]::Min($Jobs, [int]$env:WWE_BUILD_PARALLEL) }   # the manual override
    Write-Host "[share] build_game_android.ps1 ${Run}: $Jobs jobs (the run lock's thread share; each compile is admitted at its own launch by tools\admit\admit_ledger.py)"
}
try {
$t0 = Get-Date
"== game android build $Run, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), $(git -C $ProjectRoot log --oneline -1)" | Out-File $log
if ($Reconfigure -or -not (Test-Path "$build\CMakeCache.txt")) {
    $flags = "-march=armv8.2-a"
    & $CMake -S $ProjectRoot -B $build -G Ninja "-DCMAKE_MAKE_PROGRAM=$Ninja" `
        "-DCMAKE_TOOLCHAIN_FILE=$NdkToolchainFile" -DANDROID_ABI=arm64-v8a "-DANDROID_PLATFORM=android-$MinApi" `
        -DANDROID_STL=c++_shared -DCMAKE_BUILD_TYPE=Release "-DCMAKE_C_FLAGS=$flags" "-DCMAKE_CXX_FLAGS=$flags" `
        "-DCMAKE_PREFIX_PATH=$($AndroidDirs.SdkInstall)" "-DCMAKE_FIND_ROOT_PATH=$($AndroidDirs.SdkInstall)" `
        -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF "-DWWE2K14_PC_REXGLUE=$pcRexglue" "-DWWE2K14_RELEASE=$relVal" @launcherOpts *>&1 | Out-File $log -Append
    $code = $LASTEXITCODE
    if ($code -ne 0) {
        "configure failed (exit $code), log: $log"
        Get-Content $log | Select-String 'CMake Error|error' -Context 0, 3 | Select-Object -First 15 | ForEach-Object { $_.ToString() }
        exit $code
    }
}
$ninjaArgs = if ($KeepGoing) { @('--', '-k', '0') } else { @() }
# S115 CREALBUILD review: codegen runs as its OWN ninja pass before the build. Ninja plans a build once, at its start, and the codegen step writes files it
# does not declare as outputs: the generated headers (wwe2k14_init.h, read through src\pch_main.h's PCH; wwe2k14_pch.h; wwe2k14_funcs.*.h) and
# sources.cmake, the list build.ninja was generated from. In one pass the PCHs and the units reading those headers were planned clean before codegen
# rewrote them (a stale object, or clang's "modified since the precompiled header" stop) and a changed source list was not seen. This build now
# regenerates a stale codegen itself, so it needs the second pass, planned from the new files (and CMake re-run when sources.cmake changed). Lane
# CODEGENOVERLAP (the headers as declared outputs) is the wider fix; the source list still needs this pass. About 1 s when the tool's fingerprint matches.
& $CMake --build $build --target wwe2k14_codegen *>&1 | Out-File $log -Append
$code = $LASTEXITCODE
if ($code -eq 0) {
    & $CMake --build $build --target $Target -j $Jobs @ninjaArgs *>&1 | Out-File $log -Append
    $code = $LASTEXITCODE
} else { "codegen failed (exit $code): the build did not start" }
if ($sccache) { $st = @(& $sccache --show-stats 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -match '^(Compile requests executed|Cache hits\s|Cache hits rate|Cache misses\s|Non-cacheable|Max cache size)' }); "sccache: " + (($st | ForEach-Object { ($_ -replace '\s{2,}', ' = ').Trim() }) -join '; ') }
"game android build exit: $code  elapsed: $([int]((Get-Date) - $t0).TotalSeconds)s  log: $log"
Get-Content $log | Select-String ': error|FAILED|error:|undefined symbol' | Select-Object -First $(if ($KeepGoing) { 80 } else { 30 }) |
    ForEach-Object { $_.Line.Substring(0, [Math]::Min(300, $_.Line.Length)) }
if ($code -ne 0) { exit $code }

$so = Get-ChildItem $build -Recurse -Filter 'libmain.so' | Sort-Object LastWriteTime | Select-Object -Last 1
if ($so) {
    if ($BuildDir) { "libmain.so: {0:N1} MB  {1} (trial folder: out\android\symbols left alone)" -f ($so.Length / 1MB), $so.FullName }
    else {
        $symDir = $AndroidDirs.Symbols
        New-Item -ItemType Directory -Force $symDir | Out-Null
        # R2 (review_ADEV): a release keeps its symbols apart (the next dev build overwrites libmain.so here; ndk-stack of a player crash needs the release one)
        $symDest = if ($Release) { "$symDir-release" } else { $symDir }
        New-Item -ItemType Directory -Force $symDest | Out-Null
        Copy-Item $so.FullName "$symDest\libmain.so" -Force
        "libmain.so: {0:N1} MB  {1} (copy in {2})" -f ($so.Length / 1MB), $so.FullName, $symDest
    }
} else { "libmain.so: not found under $build" }
} finally { Exit-FolderLocks $dirLock; Exit-RunLock $lock }
