# Incremental build of the game exe (+ codegen when the manifest/config changed), then stage the SDK DLLs.
#   pwsh -File tools\build.ps1 -Run NNN          log: logs\build_NNN.log
# Session 8: holds the run lock (tools\runlock.ps1) for the whole build, since relinking the exe and restaging
# DLLs must not happen while a game run has them loaded. -Preset builds another preset's folder.
#
# Session 8 (task 2), SDK pinning: every rex*.dll the build would stage (the SDK bin folder CMake was configured with
# and $env:REXSDK\bin) and every rex*.dll already staged next to the exe must be listed in tools\sdk_pins.json
# (name + SHA256 -> SDK commit + patch file). Otherwise the build is refused before anything is built or copied
# (exit 3) and the reason is printed: file, hash, what is pinned, how to pin or override. The DLLs staged together
# (and those in each would-stage folder) must also share one pin entry: MIXED pins are refused the same way.
#   -AllowUnpinnedSdk "reason"   build anyway; the reason is mandatory, printed and appended to logs\sdk_pin_overrides.log
#   -CheckOnly                   verify the pins only: no build, no lock, no env.ps1. Exit 0 = pass, 3 = unpinned,
#                                2 = error (no pin list, nothing to check, bad folder). For regress / bisect / rebase.
#   -ExeDir DIR                  check another staged folder instead of out\build\<Preset> (testing)
#   -SdkBin DIR[,DIR]            check another "would stage" folder instead of the SDK bin (testing; , or ; separated)
#   (-CheckOnly with -AllowUnpinnedSdk reports "WOULD BE OVERRIDDEN" and writes nothing to the override log.)
#   -PinFile FILE                use another pin list (testing)
#   -Symbols                     S102 S0-6: also emit out\build\<Preset>\wwe2k14.pdb (CMake option WWE2K14_EXE_SYMBOLS=ON, set in the folder's cache
#                                under the lock, then the normal build). For Surface stacks profiles (tools\surface\push_kit.ps1 -Symbols). The pdb stays on
#                                Jarrod's machines: never committed, never in a release zip (make_release.ps1, tools\release\check_zip_symbols.py).
#                                The option sticks in that folder's cache until -NoSymbols turns it off (a plain build prints a note while it is on).
#                                Code bytes are unchanged (docs\harness\symbols.md). -GuestLines adds line tables for the guest code (bigger, slower).
# Pin a new SDK build: pwsh -File tools\build_sdk.ps1 -Run NAME -Pin "what this build is".
# Session 76 (Jarrod: "maybe set a timeout in builds? 3 minutes for PC ones since they're quite quick"; a build had
# queued 7 min behind a live game nobody would quit): the run lock must be free within -LockWaitMinutes (default 3),
# else nothing is built and the build exits 4 (the waiting line above says who holds it). A build meant to queue
# behind a sweep passes a longer wait.
param([string]$Run = '002', [string]$Preset = 'win-amd64-release', [string]$AllowUnpinnedSdk = '',
      [switch]$CheckOnly, [string]$ExeDir = '', [string[]]$SdkBin = @(), [string]$PinFile = '',
      [double]$LockWaitMinutes = 3, [double]$LockMaxMinutes = 30,
      [switch]$Symbols, [switch]$NoSymbols, [switch]$GuestLines, [string]$Root = '',
      # S106 C4: tools\exe\lane_exe.ps1 builds a lane's / commit's exe in a slot worktree under a BUILD-class hold (it replaces no exe any game runs from), with its own -j.
      [ValidateSet('Exclusive', 'Build')][string]$LockMode = 'Exclusive', [int]$Jobs = 0)   # -Jobs 0: the run lock's thread share (S115 GAMELAUNCH: each compile admitted at its launch; tools\harness\thread_share.ps1 Get-ThreadShareJobs); a tree without the launcher: the share, as far as memory admits (Request-ShareJobs; exit 75 = refused, nothing built)
# S103 WTG: the tree this script builds is the one it lives in (or -Root), never a hardcoded path (a worktree build used to build the MAIN tree silently).
if (-not $Root) { $Root = Join-Path $PSScriptRoot '..' }
if (-not (Test-Path -LiteralPath $Root -PathType Container)) { "build.ps1: -Root $Root is not a folder"; exit 2 }
$repo = (Resolve-Path -LiteralPath $Root).Path.TrimEnd('\')
# S106 C4: -LockMode Build is for slot worktrees only. The main checkout (.git is a folder there, a file in a worktree) builds out\build, whose exe a running game can have loaded.
if ($LockMode -eq 'Build' -and (Test-Path -LiteralPath "$repo\.git" -PathType Container)) {
    "build.ps1: REFUSED, nothing built: -LockMode Build on the main checkout $repo (its out\build exe can be loaded by a running game; use the default exclusive lock, or build in a slot worktree: tools\exe\lane_exe.ps1)"
    exit 6
}
. "$repo\tools\sdk_pins.ps1"
$script:SdkPinRepo = $repo   # the pin helpers read the same tree (their default is the main checkout)
$overrideGiven = $PSBoundParameters.ContainsKey('AllowUnpinnedSdk')
if ($overrideGiven -and -not $AllowUnpinnedSdk.Trim()) {
    'build.ps1: -AllowUnpinnedSdk needs a reason, e.g. -AllowUnpinnedSdk "testing SDK branch s8/foo (not pinned yet)"'
    exit 2
}
# The tree must hold what a build needs. A builder's worktree has none of it (generated\, the configured out\build, the SDK pins): say so and stop, never fall back to another tree.
if (-not $CheckOnly) {
    $lack = @(@('generated\default', "out\build\$Preset\CMakeCache.txt", 'tools\sdk_pins.json') | Where-Object { -not (Test-Path -LiteralPath (Join-Path $repo $_)) })
    if ($lack.Count) {
        "build.ps1: REFUSED, nothing built: $repo lacks $($lack -join ', ') (a builder worktree has no generated code or configured build folder, and its tree has no installed SDK: this is a NEEDS-MAIN step, hand it to the main session; or pass -Root to a tree that has them)"
        exit 6
    }
}
if (-not $ExeDir) { $ExeDir = Join-Path $repo "out\build\$Preset" }
if (-not $PinFile) { $PinFile = Join-Path $repo 'tools\sdk_pins.json' }

# Checks the pins and prints a short report; sets $script:pinOk (build may go ahead) and $script:pinError.
function Invoke-SdkPinCheck([string]$Context) {
    $script:pinOk = $false; $script:pinError = $false
    try { $doc = Get-SdkPinList $PinFile } catch { "sdk pin check: ERROR $($_.Exception.Message)"; $script:pinError = $true; return }
    # -SdkBin via pwsh -File arrives as one string: split on , and ; and drop trailing backslashes (review nits).
    $stageDirs = @(if ($SdkBin.Count) { $SdkBin | ForEach-Object { $_ -split '[,;]' } | Where-Object { $_.Trim() } | ForEach-Object { [System.IO.Path]::GetFullPath($_.Trim()).TrimEnd('\') } } else { Get-SdkStageDirs $Preset })
    if ($stageDirs.Count -eq 0) { "sdk pin check: ERROR no SDK bin folder found (CMakeCache rexglue_DIR / REXSDK)"; $script:pinError = $true; return }
    foreach ($d in $stageDirs) {
        if (-not (Test-Path -LiteralPath $d -PathType Container)) { "sdk pin check: ERROR folder not found: $d"; $script:pinError = $true; return }
    }
    # A preset folder that was never built has nothing staged yet (fine for a build; -CheckOnly can't verify it).
    $exeDirExists = Test-Path -LiteralPath $ExeDir -PathType Container
    if (-not $exeDirExists -and $CheckOnly) { "sdk pin check: ERROR folder not found: $ExeDir"; $script:pinError = $true; return }
    $stage = @(foreach ($d in $stageDirs) { Get-ChildItem -LiteralPath $d -Filter 'rex*.dll' -File | Sort-Object Name | ForEach-Object FullName })
    $staged = @(if ($exeDirExists) { Get-ChildItem -LiteralPath $ExeDir -Filter 'rex*.dll' -File | Sort-Object Name | ForEach-Object FullName })
    if ($stage.Count + $staged.Count -eq 0) { "sdk pin check: ERROR no rex*.dll in $ExeDir or $($stageDirs -join ', ')"; $script:pinError = $true; return }
    $stagedRes = @(Test-SdkPinFiles -Paths $staged -Doc $doc)
    $stageRes = @(Test-SdkPinFiles -Paths $stage -Doc $doc)
    "sdk pin check ($Context): staged in $ExeDir -> $(if ($staged.Count) { Format-SdkPinSummary $stagedRes $doc } else { 'none staged' })"
    foreach ($d in $stageDirs) {
        $sub = @($stageRes | Where-Object { (Split-Path $_.Path -Parent) -ieq $d })
        "sdk pin check ($Context): would stage from $d -> $(if ($sub.Count) { Format-SdkPinSummary $sub $doc } else { 'no rex*.dll' })"
        $tool = Join-Path $d 'rexglue.exe'
        if (Test-Path -LiteralPath $tool) {
            $t = Test-SdkPinFiles -Paths @($tool) -Doc $doc
            "sdk pin check ($Context): codegen tool $tool -> $(if ($t.Pinned) { 'pinned ' + ($t.PinIds -join '/') } else { 'UNPINNED sha256 ' + $t.Sha256.Substring(0, 12) + ' (reported only, not enforced)' })"
        }
    }
    $bad = @(@($stagedRes) + @($stageRes) | Where-Object { -not $_.Pinned })
    # Mixed pins (review finding 2): the DLLs of one set (staged, or one would-stage folder) must share a pin entry.
    $sets = @(, $stagedRes) + @(foreach ($d in $stageDirs) { , @($stageRes | Where-Object { (Split-Path $_.Path -Parent) -ieq $d }) })
    $mixed = @(foreach ($set in $sets) {
        $set = @($set | Where-Object { $_.Pinned })
        if ($set.Count -lt 2) { continue }
        $common = @($set[0].PinIds); foreach ($r in $set) { $common = @($common | Where-Object { @($r.PinIds) -contains $_ }) }
        if ($common.Count -eq 0) { $set }
    })
    if ($bad.Count -eq 0 -and $mixed.Count -eq 0) { "sdk pin check ($Context): PASS"; $script:pinOk = $true; return }
    if ($mixed.Count) { "sdk pin check ($Context): MIXED pins (DLLs from different SDK builds): " + (($mixed | ForEach-Object { '{0} -> {1}' -f $_.Path, ($_.PinIds -join '/') }) -join '; ') }
    if ($overrideGiven -and $CheckOnly) {
        # Review nit: -CheckOnly builds nothing, so it reports the override without writing to the override log.
        "sdk pin check ($Context): WOULD BE OVERRIDDEN by -AllowUnpinnedSdk: $($AllowUnpinnedSdk.Trim()) (check only, not logged)"
        foreach ($b in $bad) { "  unpinned: $($b.Name) sha256 $($b.Sha256) ($($b.Path))" }
        $script:pinOk = $true
        return
    }
    if ($overrideGiven) {
        $who = "$env:USERNAME pid $PID"
        $entry = '{0}  build.ps1 -Run {1} -Preset {2}{3}  by {4}  reason: {5}  unpinned: {6}' -f (Get-Date).ToString('s'), $Run, $Preset,
            $(if ($CheckOnly) { ' -CheckOnly' } else { '' }), $who, $AllowUnpinnedSdk.Trim(),
            ((@($bad | ForEach-Object { '{0} sha256 {1} ({2})' -f $_.Name, $_.Sha256, $_.Path }) + @($mixed | ForEach-Object { 'MIXED {0} -> {1} ({2})' -f $_.Name, ($_.PinIds -join '/'), $_.Path })) -join '; ')
        $logDir = Join-Path $repo 'logs'
        $null = New-Item -ItemType Directory -Force -Path $logDir
        Add-Content -LiteralPath (Join-Path $logDir 'sdk_pin_overrides.log') -Value $entry
        "sdk pin check ($Context): OVERRIDDEN by -AllowUnpinnedSdk: $($AllowUnpinnedSdk.Trim())"
        foreach ($b in $bad) { "  unpinned: $($b.Name) sha256 $($b.Sha256) ($($b.Path))" }
        "  logged to logs\sdk_pin_overrides.log"
        $script:pinOk = $true
        return
    }
    if ($mixed.Count) { "REFUSED: rex*.dll from different pin entries ($Context); stage DLLs from one SDK build, or pass -AllowUnpinnedSdk `"reason`"" }
    Write-SdkPinRefusal -Results $bad -Context $Context -Doc $doc -PinFile $PinFile
}

if ($CheckOnly) {
    Invoke-SdkPinCheck 'check only'
    if ($script:pinError) { exit 2 }
    if ($script:pinOk) { exit 0 } else { exit 3 }
}

. "$repo\tools\env.ps1" *> $null
# S106 C4: env.ps1 looks for the SDK in ITS OWN tree's thirdparty (unset REXSDK stays unset in a worktree: configure fails, the DLL stage reads \bin).
if (-not $env:REXSDK -or -not (Test-Path -LiteralPath "$env:REXSDK\bin")) {
    "build.ps1: REFUSED, nothing built: REXSDK is not set to an installed SDK (set REXSDK to the main checkout's thirdparty\rexglue-sdk-vulkan; env.ps1 looks in -Root's own thirdparty)"
    exit 6
}
. "$repo\tools\runlock.ps1"
. "$PSScriptRoot\harness\thread_share.ps1"   # this script's own tree (a slot -Root may be an older commit without it)
. "$PSScriptRoot\admit\Admit.ps1"
$ErrorActionPreference = 'Continue'
Set-Location $repo
# Session 90 guard: no hard-coded 0xE0000000+ host offset (it is 0x1000 on Windows only; the phone read every TRUE
# NATIVE fence 4 KB off). Use ::rex::memory::detail::PhysicalHostOffset / GuestPtr. tools\analysis\fix_e0_offset.py.
& py -I "$repo\tools\analysis\fix_e0_offset.py" --check src | Select-Object -Last 3
if ($LASTEXITCODE -ne 0) { "build.ps1: NOT BUILT - hard-coded 0xE0000000 offset(s) in src (see above)"; exit 5 }
if ($Symbols -and $NoSymbols) { 'build.ps1: -Symbols and -NoSymbols together make no sense'; exit 2 }
# Session 95 (process report item 5: "build.ps1 s95d3 timed out after 301 s" while the queue was moving): QUEUE-AWARE. The
# -LockWaitMinutes clock restarts whenever the line moves (our position drops or the holder changes) up to -LockMaxMinutes
# (default 30) in all; a live game nobody started (a manual session) still times out at -LockWaitMinutes as before.
try { $lock = Enter-RunLock -Name "build.ps1 $Preset $Run" -Mode $LockMode -TimeoutMinutes $LockWaitMinutes -QueueAware -MaxTotalMinutes $LockMaxMinutes }
catch {
    "build.ps1: NOT BUILT, the run lock was not free within $LockWaitMinutes min ($($_.Exception.Message)). Quit the " +
        "game that holds it (a live game: game_quit), or wait longer with -LockWaitMinutes N (no-progress wait) or -LockMaxMinutes N (total, with -QueueAware)."
    exit 4
}
# S115 GAMELAUNCH (docs\research\s115\GAMELAUNCH.md): a tree whose CMakeLists.txt routes every compile through the reservation ledger (CMAKE_CXX_COMPILER_LAUNCHER
# = tools\admit\admit_ledger.py run) admits each unit at its own launch, so ninja runs at the run lock's thread share with no memory sizing (Get-ThreadShareJobs:
# all the threads under the exclusive hold, an even split between live BUILD holds). A tree without it (a -Root tree of an older commit) bypasses the
# ledger: its -j is still sized once from free memory (Request-ShareJobs). A given -Jobs is used as given (lane_exe passes its own).
$admittedTree = Select-String -LiteralPath (Join-Path $repo 'CMakeLists.txt') -Pattern 'admit_ledger.py' -SimpleMatch -Quiet
if ($Jobs -lt 1 -and $admittedTree) {
    $Jobs = Get-ThreadShareJobs -Lock $lock -Who "build.ps1 $Preset $Run" -Quiet
    if ("$env:WWE_BUILD_PARALLEL" -match '^\d+$' -and [int]$env:WWE_BUILD_PARALLEL -ge 1) { $Jobs = [Math]::Min($Jobs, [int]$env:WWE_BUILD_PARALLEL) }   # the manual override
    Write-Host "[share] build.ps1 $Preset ${Run}: $Jobs jobs (the run lock's thread share; each compile is admitted at its own launch by tools\admit\admit_ledger.py)"
} elseif ($Jobs -lt 1) {   # S112 RELEASEONE: its share of the threads, as far as memory admits (was a fixed 16)
    try { $Jobs = Request-ShareJobs -Lock $lock -Who "build.ps1 $Preset $Run" -Kind cc.game_src }
    catch { Exit-RunLock $lock; "build.ps1: NOT BUILT, nothing compiled: $($_.Exception.Message)"; exit 75 }
}
$buildExit = 0
try {
# Checked inside the lock: no other build / SDK build / restage can change these files until we release it.
Invoke-SdkPinCheck 'before build'
if (-not $script:pinOk) {
    $buildExit = if ($script:pinError) { 2 } else { 3 }
    "build.ps1: REFUSED, nothing built or copied (exit $buildExit)"
} else {
$log = "logs\build_$Run.log"
# S102 S0-6: the symbols option lives in the folder's CMake cache; reconfigure only when it must change (inside the lock).
$cache = Join-Path $repo "out\build\$Preset\CMakeCache.txt"
$symNow = (Test-Path -LiteralPath $cache) -and ((Get-Content -LiteralPath $cache) -contains 'WWE2K14_EXE_SYMBOLS:BOOL=ON')
if ($Symbols) {
    $gl = if ($GuestLines) { 'ON' } else { 'OFF' }
    # S106 (GSMAINF re-review side finding): quoted, or PowerShell passes the literal text `$gl` (both release caches held `BOOL=$gl`: -GuestLines never worked)
    cmake -S . -B "out/build/$Preset" -DWWE2K14_EXE_SYMBOLS=ON "-DWWE2K14_EXE_SYMBOLS_GUEST_LINES=$gl" *>&1 | Select-Object -Last 3
} elseif ($NoSymbols -and $symNow) {
    cmake -S . -B "out/build/$Preset" -DWWE2K14_EXE_SYMBOLS=OFF -DWWE2K14_EXE_SYMBOLS_GUEST_LINES=OFF *>&1 | Select-Object -Last 3
} elseif ($symNow) { "build.ps1: note: wwe2k14.pdb symbols are ON in this build folder (-NoSymbols turns them off)" }
$t0 = Get-Date
# S106 C4 (first real lane_exe build, 11:44): a fresh slot worktree has no logs\ (gitignored): Out-File failed before cmake ran and the
# stale $LASTEXITCODE (0) reported success. Make the folder, and never read success from a build that wrote no log.
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $log) | Out-Null
$global:LASTEXITCODE = 1
# S115 CODEGEN (docs\research\s115\CODEGEN.md): codegen runs as its OWN ninja pass first, as in build_game_android.ps1. Ninja plans a pass once, and
# the codegen step writes files it does not declare as outputs (the generated headers, read through the PCHs, and sources.cmake): in one pass the
# units reading them were planned clean before codegen rewrote them. The second pass is planned from the new files (and re-configures when
# sources.cmake changed). About 1 s when codegen's fingerprint matches.
cmake --build "out/build/$Preset" --target wwe2k14_codegen -j 1 *>&1 | Out-File $log
$buildExit = $LASTEXITCODE
if ($buildExit -eq 0) {
    $global:LASTEXITCODE = 1
    cmake --build "out/build/$Preset" -j $Jobs *>&1 | Out-File $log -Append
    $buildExit = $LASTEXITCODE
} else { "build.ps1: codegen failed (exit $buildExit): the compile pass did not start" }
Release-BuildParallel   # the compile queue's hold ends with the compiles
if (-not (Test-Path -LiteralPath $log)) { "build.ps1: no build log was written ($log): reporting failure"; $buildExit = 1 }
"build exit: $buildExit  elapsed: $([int]((Get-Date) - $t0).TotalSeconds)s"

# The SDK DLLs are only staged when the exe relinks, so an SDK-only rebuild would leave stale copies.
$outDir = "out\build\$Preset"
foreach ($dll in Get-ChildItem "$env:REXSDK\bin\rex*.dll" -ErrorAction SilentlyContinue) {
    $staged = Join-Path $outDir $dll.Name
    if (-not (Test-Path $staged) -or (Get-FileHash $staged).Hash -ne (Get-FileHash $dll.FullName).Hash) {
        Copy-Item $dll.FullName $staged -Force
        "staged updated SDK DLL: $($dll.Name)"
    }
}
Get-Content $log | Select-String 'error|warning:|FAILED|Linking' | Select-Object -First 30 | ForEach-Object { $_.Line.Substring(0, [Math]::Min(260, $_.Line.Length)) }
Get-SdkPinLine -ExeDir (Join-Path $repo $outDir) -PinFile $PinFile
}
} finally { Exit-RunLock $lock }
exit $buildExit
