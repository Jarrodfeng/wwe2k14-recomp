# The release's two PC exes build side by side (S112 RELEASEPAR; Jarrod 2026-12-05: build the release's two PC exes at the same time).
# Measured on v0.5.2.1 (out\release\make_v0.5.2.1.log, the two .ninja_log): make_release built wwe2k14.exe (out\release\build) and then
# wwe2k14_v3.exe (out\release\build_v3), 194 s; in an incremental build (release.ps1's default once out\release\build holds an exe) each
# build's critical path is src\main.cpp (~84 s) and the rest finishes while it compiles. A CLEAN build is not: ~1500 s of compile work per
# exe (the generated guest code), so it is limited by the compile count and gains nothing from the split (the review, S112).
# Dot-sourcing this file runs nothing and adds no variable: functions only (tools\release\make_release.ps1 dot-sources it).
#
# Memory: ONE compile-queue hold covers both builds (make_release asks Request-ShareJobs once, tools\harness\thread_share.ps1), and
# Get-ParallelBuildSplit divides that grant between them, so the two never each take a share as if alone. The queue prices a cc.game_src
# unit at 3 GB and src\main.cpp (~6.5 GB) rides on the floor (tools\admit\admit.json floor 4 GB); two builds compile two main.cpp at once,
# so ONE granted unit per extra build is kept back unused: 6.5 + 6.5 + 3 per other unit = 3 per granted unit + the WHOLE 4 GB floor (one
# build alone leaves 0.5 GB of it).
# Time: the split runs one compile fewer than the grant, so it only pays when each build still gets -MinEach compiles (default 2: a
# build at -j1 is a serial build; at a grant of 4, 2 + 1 ends after the -j1 one, later than -j4 twice). Below that it returns $null and
# the caller runs the builds one after the other, each with the whole grant (the queue's minimum is ONE compile since S112, so small
# grants happen).
#
#   $split = Get-ParallelBuildSplit -Granted $jobs -Builds 2        # @(jobs of build 1, jobs of build 2), or $null = one at a time
#   $r = Invoke-ParallelBuilds -Builds @(@{ Name = 'a'; Exe = 'cmake'; Argv = @('--build', $dir, '-j', 8); Log = $logA }, ...)
#   if ($r.Failed) { ... $r.Failed.Name, $r.Failed.Log ... }
#
# Invoke-ParallelBuilds starts every build at once (cmd.exe /c "<exe> <args> >> <log> 2>&1": each appends to its OWN log), waits for all,
# and when one exits non-zero it kills the others' whole process trees (cmd, cmake, ninja, clang) at once: no build is left running after
# another failed, and none after this function returns or is stopped (Ctrl+C: its finally kills what still runs). The builds run in their
# own hidden consoles (no window), so a closed console or a hard kill of the caller reaches them only through the kill-on-close job of
# tools\runlock.ps1 Add-RunLockKillOnExit, which every build is tied to when the caller has dot-sourced runlock.ps1 (make_release does).
# Selftest: tools\release\parallel_builds_selftest.ps1.

function Get-ParallelBuildSplit {
    param([Parameter(Mandatory = $true)][int]$Granted, [int]$Builds = 2, [int]$MinEach = 2)
    if ($Builds -lt 1) { throw 'Get-ParallelBuildSplit: -Builds must be 1 or more' }
    if ($Granted -lt 1) { $Granted = 1 }
    if ($Builds -eq 1) { return , @($Granted) }
    $k = $Granted - ($Builds - 1)          # one unit kept back per extra main.cpp (see the header)
    if ($k -lt $Builds) { return $null }   # no room for every build: one at a time
    $each = [int][Math]::Floor($k / $Builds)
    if ($each -lt $MinEach) { return $null }   # too few compiles per build to beat one at a time (see the header)
    $extra = $k - $each * $Builds
    $out = [int[]]::new($Builds)
    for ($i = 0; $i -lt $Builds; $i++) { $out[$i] = $each + $(if ($i -lt $extra) { 1 } else { 0 }) }   # the first build (the most units) gets the rest
    return , $out
}

function Stop-ParallelBuild($run) {
    if ($run.State -ne 'running') { return }
    $run.Seconds = [int]((Get-Date) - $run.T0).TotalSeconds
    if ($run.Proc.HasExited) {   # it ended on its own in the same moment: its own result
        $run.Proc.WaitForExit(); $run.Code = $run.Proc.ExitCode
        $run.State = if ($run.Code -eq 0) { 'passed' } else { 'failed' }
        return
    }
    try { $run.Proc.Kill($true) } catch { }   # the whole tree: cmd, cmake, ninja and every compiler under it
    try { [void]$run.Proc.WaitForExit(30000) } catch { }
    $run.State = 'stopped'
}

function Invoke-ParallelBuilds {
    param([Parameter(Mandatory = $true)][object[]]$Builds, [int]$PollMs = 250)
    $runs = [System.Collections.Generic.List[object]]::new()
    $failed = $null
    # The kill-on-close job's type is compiled BEFORE the first start: compiled lazily on the first tie, it would take a second or two while
    # cmd already starts cmake and ninja, and a process started before its parent is tied stays outside the job.
    $tie = [bool](Get-Command Add-RunLockKillOnExit -ErrorAction SilentlyContinue)
    if ($tie -and -not ('WweRunLockJob' -as [type])) {
        try { Add-Type -TypeDefinition $script:RunLockJobSource -ErrorAction Stop } catch { Write-Host "[parallel_builds] warning: the builds are not tied to this process ($($_.Exception.Message))"; $tie = $false }
    }
    try {
        foreach ($b in $Builds) {
            $line = (@($b.Exe) + @($b.Argv) | ForEach-Object { '"' + [string]$_ + '"' }) -join ' '
            $psi = [System.Diagnostics.ProcessStartInfo]::new('cmd.exe', "/d /s /c `"$line >> `"$($b.Log)`" 2>&1`"")
            $psi.UseShellExecute = $false
            $psi.CreateNoWindow = $true
            $proc = [System.Diagnostics.Process]::Start($psi)
            $runs.Add([pscustomobject]@{ Name = $b.Name; Log = $b.Log; Proc = $proc; T0 = Get-Date; State = 'running'; Code = $null; Seconds = 0 })
            if ($tie) { $null = Add-RunLockKillOnExit $proc }   # Windows kills the build's tree when this process ends, however it ends
        }
        while (@($runs | Where-Object State -eq 'running').Count) {
            foreach ($r in @($runs | Where-Object State -eq 'running')) {
                if (-not $r.Proc.HasExited) { continue }
                $r.Proc.WaitForExit()
                $r.Code = $r.Proc.ExitCode
                $r.Seconds = [int]((Get-Date) - $r.T0).TotalSeconds
                $r.State = if ($r.Code -eq 0) { 'passed' } else { 'failed' }
                if ($r.Code -ne 0 -and -not $failed) { $failed = $r }
            }
            if ($failed) { foreach ($r in $runs) { Stop-ParallelBuild $r }; break }
            if (@($runs | Where-Object State -eq 'running').Count) { Start-Sleep -Milliseconds $PollMs }
        }
    } finally {
        foreach ($r in $runs) { Stop-ParallelBuild $r }   # a stop (Ctrl+C) or an error here never leaves a build running
    }
    return [pscustomobject]@{ Results = $runs.ToArray(); Failed = $failed }
}
