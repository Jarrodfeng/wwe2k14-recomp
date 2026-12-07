# S115 RELEASEFOLLOW: bring the kept release build trees (out\release\build, the Android trees) to main's tip, building only what changed.
# docs\DECISIONS.md 2026-12-05 19:1x (Jarrod): "releasing the merge build and just dropping the dev things would probably still be faster than a full
# build Everytime right?"; "That simple shape sounds lean and structurally sound!". release.ps1 runs it when a tree is not at HEAD.
# NOT a standing step (DECISIONS 2026-12-06 21:2x, Jarrod: "Honestly it doesn't need to be kept warm maybe??"): nothing runs it after merges or at
# session end; keeping the trees warm only moved the compile earlier and its builds took memory from the lanes.
#
#   pwsh -NoProfile -File tools\release\follow.ps1 [-NoAndroid] [-NoPc]     follow every stale tree (exit 0 = every asked tree is at main's tip)
#   pwsh -NoProfile -File tools\release\follow.ps1 -Plan                     print which trees are stale and the steps it would take; builds nothing, takes no lock
#   -Force: build even the trees already at main's tip (an incremental build: seconds when nothing changed).
#   -StateFile F: another state file (the selftest's planted case).
#
# The trees (the release folders, never the play build out\build):
#   pc       out\release\build + out\release\build_v3 (both exes, the viewer, the staged SDK DLLs), by make_release.ps1 -BuildOnly -Incremental: its own
#            configure, flags check and pin check; no collect, no scan, no zip (the release does those).
#   android  the release game library, launcher and APK, by tools\android\build_all.ps1 -Release (its SDK step is skipped when the install is the pin's:
#            follow_lib.ps1 Test-AndroidSdkPinned).
# Side by side under ONE BUILD hold of the run lock (S115 FOLLOWLOCK; tools\runlock.ps1's rule: builds share the PC with untimed runs, only timed runs are
# exclusive; the play build tools\build.ps1 keeps its own lock), its children re-enter it with BUILD requests (make_release.ps1 -BuildOnly,
# build_sdk_android.ps1, build_game_android.ps1; build_launcher.ps1 -Target android and build_apk.ps1 take no run lock). The Android build starts once the PC
# build has read its compile share (its [admit] line): the memory rule then sees the PC's compilers (tools\admit\Admit.ps1 Get-AdmitLiveUnreached), so two
# builds are never sized as if each were alone. When the generated code is stale the PC build runs first (it re-runs the codegen the Android build compiles).
# A tree is recorded in out\release\follow.json only when its build passed AND the checkout is still at the commit it started from.
# Logs: logs\release_follow_<sha7>_pc.log, logs\release_follow_<sha7>_android.log; this script's own lines to the console.
param([switch]$Plan, [switch]$NoAndroid, [switch]$NoPc, [switch]$Force, [string]$StateFile = '',
      [double]$LockWaitMinutes = 3, [double]$LockMaxMinutes = 30, [int]$AdmitWaitSeconds = 180)
$ErrorActionPreference = 'Stop'
$R = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
. (Join-Path $PSScriptRoot 'follow_lib.ps1')
. (Join-Path $PSScriptRoot 'release_android.ps1')   # Get-ReleaseSdkDirty (Test-AndroidSdkPinned)
if (-not $StateFile) { $StateFile = Join-Path $R 'out\release\follow.json' }
$t0 = Get-Date
function Say([string]$m) { Write-Host ("follow [{0,4:N0} s] {1}" -f ((Get-Date) - $t0).TotalSeconds, $m) }

$main = "$(& git -C $R rev-parse refs/heads/main 2>$null)".Trim()
$head = "$(& git -C $R rev-parse HEAD 2>$null)".Trim()
if (-not $main) { Say 'REFUSED: no main branch in this checkout'; exit 2 }
$short = $main.Substring(0, 9)
$trees = @(); if (-not $NoPc) { $trees += 'pc' }; if (-not $NoAndroid) { $trees += 'android' }
$state = Read-FollowState $StateFile
$stale = @(Get-FollowStale $state $main $trees)
$todo = if ($Force) { @($trees) } else { @($stale | ForEach-Object Tree) }
foreach ($t in $trees) {
    $s = @($stale | Where-Object Tree -eq $t)
    Say "$t`: $(if ($s.Count) { "STALE ($($s[0].Why))" } else { "at main's tip $short" })$(if ($Force -and -not $s.Count) { ' (-Force: built again)' })"
}
$version = "$(Get-Content -LiteralPath (Join-Path $R 'VERSION') -TotalCount 1)".Trim()
$codegenStale = Test-FollowCodegenStale $R
$sdkDir = Join-Path $R 'thirdparty\rexglue-sdk-src'
$sdkBranch = "$(& git -C $sdkDir branch --show-current 2>$null)".Trim()
$pcArgs = @('-NoProfile', '-NonInteractive', '-File', (Join-Path $PSScriptRoot 'make_release.ps1'), '-Version', $version, '-Incremental', '-BuildOnly')
if ($version -match 'playtest') { $pcArgs += '-Playtest' }
$androidArgs = @('-NoProfile', '-NonInteractive', '-File', (Join-Path $R 'tools\android\build_all.ps1'), '-Run', "follow_$($main.Substring(0, 7))", '-Release')   # S115 ANDROIDLEDGER: no -AllowBranch
if ($todo -contains 'pc') { Say "pc: pwsh $($pcArgs -join ' ')" }
if ($todo -contains 'android') {
    $pinned = Test-AndroidSdkPinned (Join-Path $R 'out\android\sdk-install-arm64') $sdkDir (Join-Path $R 'tools\sdk_pins.json')
    Say "android: pwsh $($androidArgs -join ' ') (SDK build $(if ($pinned.Ok) { "skipped: $($pinned.Why)" } else { "runs: $($pinned.Why)" }))"
}
$sideBySide = ($todo -contains 'pc') -and ($todo -contains 'android') -and -not $codegenStale
if (($todo -contains 'pc') -and ($todo -contains 'android')) {
    Say $(if ($sideBySide) { 'order: side by side (the Android build starts once the PC build has read its compile share)' } else { 'order: PC first (the generated code is stale: the PC build re-runs the codegen the Android build compiles)' })
}
if ($Plan) { Say "PLAN ONLY: nothing built, no lock taken ($($todo.Count) tree(s) would build)"; exit 0 }
if (-not $todo.Count) { Say "every tree is at main's tip $short`: nothing to build"; exit 0 }
if ($head -ne $main) { Say "REFUSED, nothing built: the checkout is at $($head.Substring(0, 9)), main is $short (the trees build the checkout's files: switch it to main first)"; exit 2 }
$dirty = @(& git -C $R status --porcelain --untracked-files=no)
if ($dirty.Count) { Say "REFUSED, nothing built: $($dirty.Count) uncommitted tracked change(s) in the checkout (a tree must be main's tip exactly)"; exit 2 }

. (Join-Path $R 'tools\runlock.ps1')
try { $lock = Enter-RunLock -Name "release follow $short" -Mode Build -TimeoutMinutes $LockWaitMinutes -QueueAware -MaxTotalMinutes $LockMaxMinutes }
catch { Say "NOT BUILT, the run lock was not free within $LockWaitMinutes min ($($_.Exception.Message))"; exit 4 }
$logDir = Join-Path $R 'logs'
[void][IO.Directory]::CreateDirectory($logDir)
$jobs = [System.Collections.Generic.List[object]]::new()
function Start-FollowTree([string]$Tree, [string[]]$Argv) {
    $log = Join-Path $logDir "release_follow_$($main.Substring(0, 7))_$Tree.log"
    Set-Content -LiteralPath $log -Value "== release follow $Tree at $short, $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"
    $line = (@('pwsh') + $Argv | ForEach-Object { '"' + [string]$_ + '"' }) -join ' '
    $psi = [System.Diagnostics.ProcessStartInfo]::new('cmd.exe', "/d /s /c `"$line >> `"$log`" 2>&1`"")
    $psi.UseShellExecute = $false; $psi.CreateNoWindow = $true   # the child inherits WWE2K14_RUNLOCK_TOKEN: it re-enters this lock
    $p = [System.Diagnostics.Process]::Start($psi)
    if (Get-Command Add-RunLockKillOnExit -ErrorAction SilentlyContinue) { $null = Add-RunLockKillOnExit $p }   # Windows ends the build if this script dies
    Say "$Tree`: started (log $log)"
    $j = [pscustomobject]@{ Tree = $Tree; Proc = $p; Log = $log; T0 = Get-Date; Code = $null; Seconds = 0 }
    $jobs.Add($j)
    return $j
}
function Wait-FollowTree($j) {
    $j.Proc.WaitForExit(); $j.Code = $j.Proc.ExitCode; $j.Seconds = [int]((Get-Date) - $j.T0).TotalSeconds
    Say "$($j.Tree): exit $($j.Code) in $($j.Seconds) s"
}
$failed = 0
try {
    $pcJob = $null
    if ($todo -contains 'pc') { $pcJob = Start-FollowTree 'pc' $pcArgs }
    if ($todo -contains 'android') {
        if ($pcJob -and -not $sideBySide) { Wait-FollowTree $pcJob }
        elseif ($pcJob) {
            $until = (Get-Date).AddSeconds($AdmitWaitSeconds)
            while (-not $pcJob.Proc.HasExited -and (Get-Date) -lt $until -and -not (Select-String -LiteralPath $pcJob.Log -Pattern '^\[admit\]' -Quiet)) { Start-Sleep -Milliseconds 500 }
            Start-Sleep -Seconds 3   # the PC build's first compilers are running: the Android build's memory share counts them
        }
        $null = Start-FollowTree 'android' $androidArgs
    }
    foreach ($j in $jobs) { if ($null -eq $j.Code) { Wait-FollowTree $j } }
    $now = "$(& git -C $R rev-parse HEAD 2>$null)".Trim()
    $dirtyNow = @(& git -C $R status --porcelain --untracked-files=no).Count
    foreach ($j in $jobs) {
        $why = Get-FollowRecordWhy $j.Code $main $now $dirtyNow   # follow_lib.ps1: recorded only when it built main's commit (selftest -Plant record)
        if ($j.Code -ne 0) { $failed++; Say "$($j.Tree): $why; not recorded. Last lines of $($j.Log):"; Get-Content -LiteralPath $j.Log -Tail 8 | ForEach-Object { "    $_" }; continue }
        if ($why) { $failed++; Say "$($j.Tree): built, NOT recorded: $why (follow again)"; continue }
        Write-FollowTree $StateFile $j.Tree $main $version $j.Log $j.Seconds
        Say "$($j.Tree): at $short (recorded in $StateFile)"
    }
} finally {
    foreach ($j in $jobs) { if (-not $j.Proc.HasExited) { try { $j.Proc.Kill($true) } catch { } } }   # never leave a build running past this script
    Exit-RunLock $lock
}
Say "$(if ($failed) { "FAIL: $failed tree(s) not at main's tip" } else { "PASS: $($todo -join ' + ') at main's tip $short" })"
exit $(if ($failed) { 1 } else { 0 })
