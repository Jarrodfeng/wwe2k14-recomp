# Selftest of tools\release\parallel_builds.ps1 (S112 RELEASEPAR): the split of one compile-queue grant between the release's two builds, and the
# side-by-side run (each its own log, a failure named, the other build killed at once, nothing left running).
#   pwsh -NoProfile -File tools\release\parallel_builds_selftest.ps1      -> exit 0 only when every row is PASS
# 0 load: no build, no queue; the "builds" are cmd.exe one-liners (exit codes, an echo) and pings that must be KILLED within seconds. The scratch
# folder's name has a space, so the exe, its argument and the log are quoted exactly as make_release's "C:\Program Files\..." would need.
# -Plant: Invoke-ParallelBuilds does not kill the other build after a failure (it waits for it), the split ignores the memory reserve and the
#         minimum per build, and the builds are not tied to this process (a hard kill of make_release leaves them running): those rows must
#         FAIL (exit 1).
# The make_release wiring is read as text: it builds through Invoke-ParallelBuilds with Get-ParallelBuildSplit, and no cmake --build of its own.
param([switch]$Plant)
$here = $PSScriptRoot
. (Join-Path $here '..\runlock.ps1')   # Add-RunLockKillOnExit, as make_release has it
$pbSrc = Get-Content -Raw (Join-Path $here 'parallel_builds.ps1')
if ($Plant) {
    $pbSrc = $pbSrc.Replace('if ($failed) { foreach ($r in $runs) { Stop-ParallelBuild $r }; break }', '').
             Replace('$k = $Granted - ($Builds - 1)', '$k = $Granted').
             Replace('if ($each -lt $MinEach) { return $null }', '').
             Replace('if ($tie) { $null = Add-RunLockKillOnExit $proc }', '')
}
. ([scriptblock]::Create($pbSrc))
$fails = 0
function T([string]$name, $got, $want) {
    if ("$got" -eq "$want") { "PASS $name" } else { "FAIL $name (got '$got', want '$want')"; $script:fails++ }
}
function Split([int]$g, [int]$b) { $s = Get-ParallelBuildSplit -Granted $g -Builds $b; if ($null -eq $s) { 'serial' } else { $s -join '+' } }
T 'split: 16 granted, 2 builds: one unit kept back, 8 + 7' (Split 16 2) '8+7'
T 'split: 5 granted: one kept back, 2 + 2 (the smallest side-by-side grant)' (Split 5 2) '2+2'
T 'split: 4 granted (v0.5.2.1''s grant): a build at -j1 would be slower than both at -j4 in turn: one at a time' (Split 4 2) 'serial'
T 'split: 3 granted: 1 + 1 is slower than -j3 twice: one at a time' (Split 3 2) 'serial'
T 'split: 2 granted: no room for two main.cpp, one at a time' (Split 2 2) 'serial'
T 'split: 1 granted (the queue''s minimum since S112): one at a time' (Split 1 2) 'serial'
T 'split: one build keeps the whole grant' (Split 6 1) '6'
T 'split: never below 1 for one build' (Split 0 1) '1'

$dir = Join-Path ([IO.Path]::GetTempPath()) "parallel builds selftest_$PID"
[void][IO.Directory]::CreateDirectory($dir)
# the "build": a .cmd in the temp folder (its path has a space), quoted and argued exactly as make_release's cmake line is ("exe" "arg" ...):
# it prints `built NAME`, waits 29 s (slow) or 36 s (orphan) when asked (ping), and exits with the code it is given
$step = Join-Path $dir 'step one.cmd'
[IO.File]::WriteAllText($step, "@echo off`r`nif `"%~3`"==`"slow`" ping -n 30 127.0.0.1 >nul`r`nif `"%~3`"==`"orphan`" ping -n 37 127.0.0.1 >nul`r`necho built %~1`r`nexit /b %~2`r`n")
function B([string]$name, [int]$code, [string]$mode = 'fast') { @{ Name = $name; Exe = $step; Argv = @($name, $code, $mode); Log = (Join-Path $dir "$name x.log") } }
function Get-Pings([string]$n) { @(Get-CimInstance Win32_Process -Filter "Name = 'PING.EXE'" | Where-Object { $_.CommandLine -match "-n $n 127\.0\.0\.1" }) }
$child = $null
try {
    # both pass, each output in its own log, appended after what the log held (the configure lines)
    Set-Content -LiteralPath (Join-Path $dir 'a x.log') -Value 'configure a'
    $r = Invoke-ParallelBuilds -Builds @((B 'a' 0), (B 'b' 0))
    T 'run: both pass, no failure named' "$(($r.Results | ForEach-Object { "$($_.Name)=$($_.State)" }) -join ' ') | $($null -eq $r.Failed)" 'a=passed b=passed | True'
    T 'run: a''s log keeps its configure line and gets only a''s output' ((Get-Content -LiteralPath (Join-Path $dir 'a x.log')) -join '/') 'configure a/built a'
    T 'run: b''s log gets only b''s output' ((Get-Content -LiteralPath (Join-Path $dir 'b x.log')) -join '/') 'built b'
    # one fails while the other still runs (a 30 s ping): the failure is named with its log, the other is killed at once
    $t = Get-Date
    $r = Invoke-ParallelBuilds -Builds @((B 'slow' 0 'slow'), (B 'bad' 3))
    $sec = ((Get-Date) - $t).TotalSeconds
    T 'fail: the failing build is named, with its exit code and log' "$($r.Failed.Name) $($r.Failed.Code) $(Split-Path $r.Failed.Log -Leaf)" 'bad 3 bad x.log'
    T 'fail: the other build is stopped, not waited for' (($r.Results | Where-Object Name -eq 'slow').State) 'stopped'
    T 'fail: it returns within 10 s (the ping would run 29 s)' ($sec -lt 10) $true
    T 'fail: nothing of the stopped build still runs' (($r.Results | Where-Object Name -eq 'slow').Proc.HasExited) $true
    $orphans = Get-Pings 30
    T 'fail: no ping (the stopped build''s child) is left running' $orphans.Count 0
    $orphans | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    # make_release itself killed hard (Stop-Process, a closed console: no finally runs) while a build runs: the build dies with it. A child pwsh
    # loads the helper under test and starts one build (a 36 s ping); once the ping runs, the child is killed and the ping must end within 10 s.
    $under = Join-Path $dir 'parallel_builds_under_test.ps1'
    [IO.File]::WriteAllText($under, $pbSrc)
    $childPs = Join-Path $dir 'orphan child.ps1'
    $q = { param($s) "'" + ($s -replace "'", "''") + "'" }
    [IO.File]::WriteAllText($childPs, (". $(& $q (Join-Path $here '..\runlock.ps1'))`r`n. $(& $q $under)`r`n" +
        "`$null = Invoke-ParallelBuilds -Builds @(@{ Name = 'orphan'; Exe = $(& $q $step); Argv = @('orphan', 0, 'orphan'); Log = $(& $q (Join-Path $dir 'orphan x.log')) })`r`n"))
    $psi = [System.Diagnostics.ProcessStartInfo]::new((Get-Process -Id $PID).Path)
    foreach ($a in @('-NoProfile', '-NonInteractive', '-File', $childPs)) { $psi.ArgumentList.Add($a) }
    $psi.UseShellExecute = $false; $psi.CreateNoWindow = $true
    $child = [System.Diagnostics.Process]::Start($psi)
    $until = (Get-Date).AddSeconds(20)
    while (-not (Get-Pings 37).Count -and (Get-Date) -lt $until -and -not $child.HasExited) { Start-Sleep -Milliseconds 200 }
    T 'kill: the child''s build is running (its ping started)' ((Get-Pings 37).Count -gt 0) $true
    $child.Kill(); [void]$child.WaitForExit(10000)
    $until = (Get-Date).AddSeconds(10)
    while ((Get-Pings 37).Count -and (Get-Date) -lt $until) { Start-Sleep -Milliseconds 200 }
    $orphans = Get-Pings 37
    T 'kill: make_release killed hard leaves no build running (the build is tied to it)' $orphans.Count 0
    $orphans | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
} catch { T 'the run rows ran without an error' "$($_.Exception.Message)" '' }
finally {
    if ($child -and -not $child.HasExited) { try { $child.Kill($true) } catch { } }
    Get-Pings 37 | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    Remove-Item -Recurse -Force -LiteralPath $dir -ErrorAction SilentlyContinue
}

# make_release's wiring: both exes through the helper, sized from one grant; no cmake --build line of its own.
$mr = Get-Content -Raw -LiteralPath (Join-Path $here 'make_release.ps1')
$why = @()
if ($mr -notmatch '(?m)^[^#\n]*parallel_builds\.ps1') { $why += 'parallel_builds.ps1 not dot-sourced' }
if ($mr -notmatch '(?m)^[^#\n]*runlock\.ps1') { $why += 'runlock.ps1 not dot-sourced (Add-RunLockKillOnExit: the builds are not tied to make_release)' }
if ($mr -notmatch '(?m)^[^#\n]*\bGet-ParallelBuildSplit\b') { $why += 'no Get-ParallelBuildSplit' }
if ($mr -notmatch '(?m)^[^#\n]*\bInvoke-ParallelBuilds\b') { $why += 'no Invoke-ParallelBuilds' }
if ($mr -match '(?m)^[^#\n]*\bcmake(\.exe)?\s+--build\b') { $why += 'a cmake --build of its own' }
T 'make_release builds both exes through Invoke-ParallelBuilds from one split grant' ($why -join '; ') ''
"parallel_builds_selftest: $(if ($fails) { "$fails FAIL" } else { 'all PASS' })$(if ($Plant) { ' (planted)' })"
exit $(if ($fails) { 1 } else { 0 })
