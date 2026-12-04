# Selftest of tools\harness\thread_share.ps1 (S112 RELEASEONE): the build's share of the threads from the run lock's build count.
#   pwsh -NoProfile -File tools\harness\thread_share_selftest.ps1      -> exit 0 only when every row is PASS
# 0 load: no lock taken, no build; the live-build count is passed in (-LiveBuilds), plus one read of the real run lock's slots.
# Memory (S112 RELEASEONE review, Jarrod's decision A): Request-ShareJobs asks the compile queue (tools\admit\Admit.ps1) for the share; a STUB admit answers
# (tools\admit\wiring_stub_admit.py behind a .cmd under %TEMP%, named in WWE_ADMIT_EXE, as tools\admit\wiring_test.py does): nothing is held on the real queue.
# The build scripts' own sites are read as text: each asks the queue for its share with its kind and ends the hold.
# -Plant: the split ignores the build count (the old fixed share) and the -j ignores the queue's answer (threads only): those rows must FAIL (exit 1).
param([switch]$Plant)
$here = $PSScriptRoot
. (Join-Path $here '..\runlock.ps1')
. (Join-Path $here 'thread_share.ps1')
. (Join-Path $here '..\admit\Admit.ps1')
if ($Plant) {
    $src = (Get-Content -Raw (Join-Path $here 'thread_share.ps1')).Replace('[Math]::Floor($Threads / $n)', '[Math]::Floor($Threads / 1)').
           Replace('Request-BuildParallel -Want $want -Kind $Kind', '$want')
    . ([scriptblock]::Create($src))
}
$fails = 0
function T([string]$name, $got, $want) {
    if ("$got" -eq "$want") { "PASS $name" } else { "FAIL $name (got '$got', want '$want')"; $script:fails++ }
}
$excl = [pscustomobject]@{ Mode = 'Exclusive' }
$build = [pscustomobject]@{ Mode = 'Build' }
T 'exclusive hold: all the threads, whatever the count says' (Get-ThreadShareJobs -Lock $excl -LiveBuilds 3 -Threads 32 -Quiet) 32
T 'build hold, the only build: all the threads' (Get-ThreadShareJobs -Lock $build -LiveBuilds 1 -Threads 32 -Quiet) 32
T 'build hold, 2 builds: half' (Get-ThreadShareJobs -Lock $build -LiveBuilds 2 -Threads 32 -Quiet) 16
T 'build hold, 3 builds: a third, rounded down' (Get-ThreadShareJobs -Lock $build -LiveBuilds 3 -Threads 32 -Quiet) 10
T 'build hold, a count of 0 (its own record not seen yet): all' (Get-ThreadShareJobs -Lock $build -LiveBuilds 0 -Threads 32 -Quiet) 32
T 'no hold, nothing else building: all' (Get-ThreadShareJobs -LiveBuilds 0 -Threads 32 -Quiet) 32
T 'no hold, 1 build running: it counts itself, half' (Get-ThreadShareJobs -LiveBuilds 1 -Threads 32 -Quiet) 16
T 'no hold, 3 builds running: a quarter' (Get-ThreadShareJobs -LiveBuilds 3 -Threads 32 -Quiet) 8
T 'never below 1' (Get-ThreadShareJobs -Lock $build -LiveBuilds 3 -Threads 2 -Quiet) 1
$real = Get-ThreadShareJobs -Lock $excl -Quiet
T 'default threads = this PC''s logical processors' $real ([Environment]::ProcessorCount)
$line = (Get-ThreadShareJobs -Lock $build -LiveBuilds 2 -Threads 32 -Who 'x' 6>&1 | Where-Object { $_ -is [System.Management.Automation.InformationRecord] } | Select-Object -First 1)
T 'the [share] line names the caller and the split' "$line" '[share] x: 16 jobs (32 threads / 2 builds)'
$live = @(Get-RunLockBuildSlots | Where-Object Live).Count
T 'the real run lock is read (no -LiveBuilds)' (Get-ThreadShareJobs -Lock $build -Threads 32 -Quiet) ([int][Math]::Floor(32 / [Math]::Max(1, $live)))
# Memory: the -j is what the compile queue admits for the share (a stub admit), never the share alone.
$stubDir = Join-Path ([IO.Path]::GetTempPath()) "thread_share_selftest_$PID"
[void][IO.Directory]::CreateDirectory($stubDir)
$stub = Join-Path $stubDir 'stub_admit.cmd'
[IO.File]::WriteAllText($stub, "@`"$((Get-Command py -ErrorAction Stop).Source)`" -I `"$([IO.Path]::GetFullPath((Join-Path $here '..\admit\wiring_stub_admit.py')))`" %*`r`n")
$stubLog = Join-Path $stubDir 'calls.log'
$envKeys = 'WWE_ADMIT_EXE', 'STUB_MODE', 'STUB_LOG', 'STUB_SEQ', 'WWE_NO_ADMIT', 'WWE_BUILD_PARALLEL', 'WWE_ADMIT_CONFIG', 'WWE_ADMIT_HELD'
$envSaved = @{}
foreach ($k in $envKeys) { $envSaved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $null) }
function Get-StubCalls { if (Test-Path -LiteralPath $stubLog) { , @(Get-Content -LiteralPath $stubLog | ForEach-Object { ((ConvertFrom-Json $_) -join ' ') -replace ' --pid \d+', '' }) } else { , @() } }   # (the comma: one call stays a list)
try {
    $env:WWE_ADMIT_EXE = $stub; $env:STUB_LOG = $stubLog
    $env:STUB_MODE = 'grant 6 held'
    $n = Request-ShareJobs -Lock $excl -Kind cc.game_src -Threads 32 -Quiet 6>$null
    $calls = Get-StubCalls
    T 'memory: an exclusive game build runs what the queue admits (6), not all 32 threads' $n 6
    T 'memory: it asks for its share capped at cc.game_src''s max_slots (admit.json 16), minimum ONE compile (S112: a quarter of 32 SDK units outgrew free memory)' $calls[0] 'hold --kind cc.game_src --want 16 --min 1 --detach --max-s 900'
    Release-BuildParallel 6>$null
    T 'memory: Release-BuildParallel ends that hold' (Get-StubCalls)[-1] 'release --kind cc.game_src'
    Remove-Item -LiteralPath $stubLog -ErrorAction SilentlyContinue
    $env:STUB_MODE = 'grant 8 held'
    $n = Request-ShareJobs -Lock $build -LiveBuilds 2 -Kind cc.sdk -Threads 32 -Quiet 6>$null
    T 'memory: 2 builds: the SDK build asks for its thread share (16), the queue''s 8 wins' "$n | $((Get-StubCalls)[0])" '8 | hold --kind cc.sdk --want 16 --min 1 --detach --max-s 900'
    Release-BuildParallel 6>$null
    $env:STUB_MODE = 'refused'
    $threw = ''
    try { $null = Request-ShareJobs -Lock $excl -Kind cc.sdk -Threads 32 -Quiet 6>$null } catch { $threw = "$($_.Exception.Message)" }
    T 'memory: a refusal stops the build (it throws), it never falls back to the share' ($threw -match 'REFUSED') $true
} catch { T 'memory: the stub rows ran without an error' "$($_.Exception.Message)" '' }
finally {
    foreach ($k in $envKeys) { [Environment]::SetEnvironmentVariable($k, $envSaved[$k]) }
    Remove-Item -Recurse -Force -LiteralPath $stubDir -ErrorAction SilentlyContinue
}
# The build scripts: each asks the queue for its share (its kind) and ends the hold; none sizes its -j from the threads alone.
$repo = [IO.Path]::GetFullPath((Join-Path $here '..\..'))
$sites = [ordered]@{ 'tools\build.ps1' = 'cc.game_src'; 'tools\build_sdk.ps1' = 'cc.sdk'; 'tools\android\build_game_android.ps1' = 'cc.game_src'
                     'tools\android\build_sdk_android.ps1' = 'cc.sdk'; 'tools\android\build_launcher.ps1' = 'cc.tool'; 'tools\release\make_release.ps1' = 'cc.game_src'
                     'tools\owned\fast_build.ps1' = 'cc.sdk' }
foreach ($s in $sites.Keys) {
    $t = Get-Content -Raw -LiteralPath (Join-Path $repo $s)
    $why = @()
    if ($t -notmatch '(?m)^[^#\n]*\bRequest-ShareJobs\b') { $why += 'no Request-ShareJobs' }
    if (-not $t.Contains($sites[$s])) { $why += "no kind $($sites[$s])" }
    if ($t -notmatch '(?m)^[^#\n]*\bRelease-BuildParallel\b') { $why += 'no Release-BuildParallel' }
    if ($t -notmatch '(?m)^[^#\n]*admit\\Admit\.ps1') { $why += 'Admit.ps1 not dot-sourced' }
    if ($t -match '(?m)^[^#\n]*=\s*Get-ThreadShareJobs\b') { $why += 'a -j from Get-ThreadShareJobs alone' }
    T "memory: $s asks the queue for its share ($($sites[$s])) and ends the hold" ($why -join '; ') ''
}
"thread_share_selftest: $(if ($fails) { "$fails FAIL" } else { 'all PASS' })$(if ($Plant) { ' (planted)' })"
exit $(if ($fails) { 1 } else { 0 })
