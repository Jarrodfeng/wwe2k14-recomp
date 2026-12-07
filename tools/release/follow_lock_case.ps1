# S115 FOLLOWLOCK: the release follow's run-lock case for tools\release\follow_selftest.ps1. No build, no game, never the real run lock.
# tools\release\follow.ps1 takes a BUILD hold (tools\runlock.ps1's rule: builds share the PC with untimed runs, only timed runs are exclusive) and its
# children on the build-only path re-enter it with BUILD requests (an EXCLUSIVE or SHARED request inside a build hold throws).
#
#   . tools\release\follow_lock_case.ps1; $rows = Get-FollowLockRows ROOT SCRATCH [-Plant]      rows: Name, Ok, Got
#
# How: a copy of tools\runlock.ps1 with its own lock folder under SCRATCH (as tools\owned\test_runlock_build.ps1 does). The lock requests are the
# scripts' OWN text, taken from follow.ps1 (Enter-RunLock -Name "release follow ..."), make_release.ps1 (Enter-RunLock -Name "make_release ..."),
# tools\android\build_sdk_android.ps1 and build_game_android.ps1, and run as written: a parent process takes the follow's request; a child process
# (the token inherited, as follow.ps1's children inherit it) runs the children's requests with make_release's -BuildOnly set; after the follow's hold
# ends, make_release's request without -BuildOnly (release.ps1's full path) is taken at the top level.
# -Plant: the old requests (follow.ps1 and make_release.ps1 with no -Mode = EXCLUSIVE): the rows must FAIL.
# This same file is the parent and the child (-Role parent|child -Case JSON); dot-sourced with no -Role it only defines Get-FollowLockRows.
param([ValidateSet('', 'parent', 'child')][string]$Role = '', [string]$Case = '')

function Get-FollowLockRows([string]$Root, [string]$Scratch, [switch]$Plant) {
    $rows = [System.Collections.Generic.List[object]]::new()
    function Row([string]$n, [bool]$ok, [string]$got) { $rows.Add([pscustomobject]@{ Name = $n; Ok = $ok; Got = $got }) }
    [void][IO.Directory]::CreateDirectory($Scratch)
    $lockDir = Join-Path $Scratch 'lock'
    $copy = Join-Path $Scratch 'runlock.ps1'
    $text = (Get-Content -Raw (Join-Path $Root 'tools\runlock.ps1')).Replace("'C:\Users\Jarrod\wwe2k14-recomp\out\harness\runlock'", "'$lockDir'").Replace("@('wwe2k14')", "@('wwe2k14_nonexistent_test')")
    if (-not $text.Contains($lockDir)) { Row 'lock: the run lock copy points at a scratch lock folder' $false 'lock folder not substituted'; return $rows }
    Set-Content -LiteralPath $copy -Value $text -NoNewline
    $src = @{
        follow       = @('tools\release\follow.ps1', '(?m)\$lock = (Enter-RunLock -Name "release follow [^\r\n]*?)\s*\}\s*$')
        make_release = @('tools\release\make_release.ps1', '(?m)^\$lock = (Enter-RunLock -Name "make_release [^\r\n]*?)\s*$')
        sdk          = @('tools\android\build_sdk_android.ps1', '(?m)^\$lock = (Enter-RunLock -Name "build_sdk_android\.ps1 [^\r\n]*?)\s*$')
        game         = @('tools\android\build_game_android.ps1', '(?m)^\$lock = (Enter-RunLock -Name "build_game_android\.ps1 [^\r\n]*?)\s*$')
    }
    $c = [ordered]@{ copy = $copy; trace = (Join-Path $Scratch 'lock_trace.txt') }
    foreach ($k in $src.Keys) {
        $m = [regex]::Match((Get-Content -Raw (Join-Path $Root $src[$k][0])), $src[$k][1])
        if (-not $m.Success) { Row "lock: $($src[$k][0]) has its Enter-RunLock line" $false 'not found'; return $rows }
        $e = $m.Groups[1].Value
        if ($Plant) { $e = $e.Replace(' -Mode Build', '').Replace(' -Mode $(if ($BuildOnly) { ''Build'' } else { ''Exclusive'' })', '') }
        $c[$k] = $e
    }
    $caseFile = Join-Path $Scratch 'lock_case.json'
    [IO.File]::WriteAllText($caseFile, ($c | ConvertTo-Json))
    Remove-Item -LiteralPath $c.trace -ErrorAction SilentlyContinue
    $psi = [System.Diagnostics.ProcessStartInfo]::new('pwsh')
    foreach ($a in @('-NoProfile', '-NonInteractive', '-File', (Join-Path $Root 'tools\release\follow_lock_case.ps1'), '-Role', 'parent', '-Case', $caseFile)) { $psi.ArgumentList.Add($a) }
    $psi.UseShellExecute = $false; $psi.CreateNoWindow = $true
    $p = [System.Diagnostics.Process]::Start($psi)
    if (-not $p.WaitForExit(120000)) { try { $p.Kill($true) } catch { }; Row 'lock: the case ran within 120 s' $false 'killed' }
    $tr = @{}
    foreach ($l in @(Get-Content -LiteralPath $c.trace -ErrorAction SilentlyContinue)) { $i = $l.IndexOf('='); if ($i -gt 0) { $tr[$l.Substring(0, $i)] = $l.Substring($i + 1) } }
    Row 'lock: follow.ps1 asks the run lock for a BUILD hold (not EXCLUSIVE)' ("$($tr['follow'])" -eq 'Build') "$($tr['follow'])"
    Row 'lock: make_release.ps1 -BuildOnly (the follow''s PC child) re-enters the follow''s build hold' ("$($tr['make_release'])" -eq 'reentrant=True mode=Build') "$($tr['make_release'])"
    Row 'lock: build_sdk_android.ps1 (the follow''s Android child) re-enters the follow''s build hold' ("$($tr['sdk'])" -eq 'reentrant=True mode=Build') "$($tr['sdk'])"
    Row 'lock: build_game_android.ps1 (the follow''s Android child) re-enters the follow''s build hold' ("$($tr['game'])" -eq 'reentrant=True mode=Build') "$($tr['game'])"
    Row 'lock: make_release.ps1 without -BuildOnly (release.ps1, after the follow) takes the EXCLUSIVE lock' ("$($tr['release_full'])" -eq 'reentrant=False mode=Exclusive') "$($tr['release_full'])"
    $ba = Get-Content -Raw (Join-Path $Root 'tools\android\build_all.ps1')
    Row 'lock: build_all.ps1 takes no run lock of its own (its children ask BUILD or none)' ($ba -notmatch 'Enter-RunLock') ''
    $bv = Get-Content -Raw (Join-Path $Root 'tools\assets\build_viewer.ps1')
    Row 'lock: build_viewer.ps1 (make_release''s child) takes no run lock' (($bv -notmatch 'Enter-RunLock') -and ($bv -notmatch 'runlock')) ''
    return $rows
}

if ($Role) {
    $c = Get-Content -Raw -LiteralPath $Case | ConvertFrom-Json
    function Out-Row([string]$k, [string]$v) { Add-Content -LiteralPath $c.trace "$k=$v" }
    if ($Role -eq 'parent') {
        $env:WWE2K14_RUNLOCK_TOKEN = $null; $global:WWE2K14RunLockHeld = $null   # never the caller's own hold
        . $c.copy
        $short = 'selftest'; $LockWaitMinutes = 0.5; $LockMaxMinutes = 1
        try { $lock = . ([scriptblock]::Create("$($c.follow) -Quiet")) } catch { Out-Row 'follow' "threw: $($_.Exception.Message)"; exit 1 }
        Out-Row 'follow' "$($lock.Mode)"
        try { & pwsh -NoProfile -NonInteractive -File $PSCommandPath -Role child -Case $Case } finally { Exit-RunLock $lock }
        $Version = 'v0.0.0-selftest'; $BuildOnly = $false
        try { $h = . ([scriptblock]::Create("$($c.make_release) -Quiet -TimeoutMinutes 0.5")); Out-Row 'release_full' "reentrant=$([bool]$h.Reentrant) mode=$($h.Mode)"; Exit-RunLock $h }
        catch { Out-Row 'release_full' "threw: $($_.Exception.Message)" }
        exit 0
    }
    . $c.copy
    $Version = 'v0.0.0-selftest'; $BuildOnly = $true; $Run = 'selftest'
    foreach ($k in 'make_release', 'sdk', 'game') {
        try { $h = . ([scriptblock]::Create("$($c.$k) -Quiet -TimeoutMinutes 0.5")); Out-Row $k "reentrant=$([bool]$h.Reentrant) mode=$($h.Mode)"; Exit-RunLock $h }
        catch { Out-Row $k "threw: $($_.Exception.Message)" }
    }
    exit 0
}
