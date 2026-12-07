# Selftest of tools\harness\thread_share.ps1 (S112 RELEASEONE): the build's share of the threads from the run lock's build count.
#   pwsh -NoProfile -File tools\harness\thread_share_selftest.ps1      -> exit 0 only when every row is PASS
# 0 load: no lock taken, no build; the live-build count is passed in (-LiveBuilds), plus one read of the real run lock's slots.
# Memory (S112 RELEASEONE review, Jarrod's decision A; S112 ADMITSTALL): Request-ShareJobs sizes the -j from free memory (tools\admit\Admit.ps1
# Request-BuildParallel, the build share: no queue); the memory is a fake one (WWE_ADMIT_FAKE_MEM), the real PC's is not read.
# The build scripts' own sites are read as text: each asks for its share with its kind (and keeps its Release-BuildParallel, which releases nothing).
# S115 GAMELAUNCH (review): the PC game build's compiles are admitted per launch (CMakeLists.txt's compiler launcher, tools\admit\admit_ledger.py), so
# tools\build.ps1 and make_release size their -j from the run lock's thread share alone (Get-ThreadShareJobs -Lock), never the bare thread count:
# a release follow's PC build (make_release -BuildOnly) beside the Android build keeps half the threads each.
# S115 ANDROIDLEDGER: the Android game, SDK and phone-launcher builds too: each compile through the admission launcher (kinds cc.android_*), -j = the share.
# -Plant: the split ignores the build count (the old fixed share) and the -j ignores free memory (threads only): those rows must FAIL (exit 1).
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
# Memory (S112 ADMITSTALL): the -j is the build share of free memory (fake memory through WWE_ADMIT_FAKE_MEM), never the share of threads alone,
# and it is answered at once: no queue, no hold, never a wait or a refusal.
$envKeys = 'WWE_ADMIT_FAKE_MEM', 'WWE_NO_ADMIT', 'WWE_BUILD_PARALLEL', 'WWE_ADMIT_CONFIG', 'WWE_ALONE_FILE'
$envSaved = @{}
foreach ($k in $envKeys) { $envSaved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $null) }
try {
    $env:WWE_ALONE_FILE = Join-Path ([IO.Path]::GetTempPath()) "thread_share_selftest_$PID.none"   # never created: the real alone pause is not read
    $env:WWE_ADMIT_FAKE_MEM = '22 22'
    $n = Request-ShareJobs -Lock $excl -Kind cc.game_src -Threads 32 -Quiet 6>$null
    T 'memory: an exclusive game build runs what free memory allows (22 GB free, 2.4 GB each above a 4 GB floor: 7), not all 32 threads' $n 7
    $env:WWE_ADMIT_FAKE_MEM = '100 100'
    $n = Request-ShareJobs -Lock $excl -Kind cc.game_src -Threads 32 -Quiet 6>$null
    T 'memory: with memory to spare the share is capped at cc.game_src''s max_slots (admit.json 16)' $n 16
    $env:WWE_ADMIT_FAKE_MEM = '20 20'
    $n = Request-ShareJobs -Lock $build -LiveBuilds 2 -Kind cc.sdk -Threads 32 -Quiet 6>$null
    T 'memory: 2 builds: the SDK build''s thread share is 16, free memory allows 8 (20 GB, 2 GB each above 4)' $n 8
    $env:WWE_ADMIT_FAKE_MEM = '5 5'
    $n = Request-ShareJobs -Lock $excl -Kind cc.sdk -Threads 32 -Quiet 6>$null
    T 'memory: no room above the floor: 1 compile at once, never a wait (S112 ADMITSTALL)' $n 1
    Release-BuildParallel 6>$null
} catch { T 'memory: the rows ran without an error' "$($_.Exception.Message)" '' }
finally {
    foreach ($k in $envKeys) { [Environment]::SetEnvironmentVariable($k, $envSaved[$k]) }
}
# The build scripts: each asks the queue for its share (its kind) and ends the hold; none sizes its -j from the threads alone.
$repo = [IO.Path]::GetFullPath((Join-Path $here '..\..'))
$sites = [ordered]@{ 'tools\build_sdk.ps1' = 'cc.sdk'; 'tools\owned\fast_build.ps1' = 'cc.sdk' }   # (S115 ANDROIDLEDGER: the Android builds' rows are below)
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
# S115 GAMELAUNCH: the PC game builds. Memory is admitted per compile by the launcher the tree's CMakeLists.txt sets; the -j is the thread share.
$cm = Get-Content -Raw -LiteralPath (Join-Path $repo 'CMakeLists.txt')
T 'launch: CMakeLists.txt routes the PC game compiles through tools\admit\admit_ledger.py run (C and C++ launchers)' `
    ([bool]($cm -match '(?m)^\s*set\(CMAKE_CXX_COMPILER_LAUNCHER\b' -and $cm -match '(?m)^\s*set\(CMAKE_C_COMPILER_LAUNCHER\b' -and $cm -match '(?m)^[^#\n]*admit_ledger\.py"? run')) $true
foreach ($s in @('tools\build.ps1', 'tools\release\make_release.ps1')) {
    $t = Get-Content -Raw -LiteralPath (Join-Path $repo $s)
    $why = @()
    if ($t -notmatch '(?m)^[^#\n]*=\s*Get-ThreadShareJobs\s+-Lock\s+\$lock\b') { $why += 'no -j from Get-ThreadShareJobs -Lock $lock' }
    if ($t -match '(?m)^[^#\n]*\$jobs\s*=\s*\[Environment\]::ProcessorCount') { $why += 'a -j from the bare thread count (no share of the threads)' }
    if ($s -eq 'tools\build.ps1' -and $t -notmatch '(?m)^[^#\n]*\bRequest-ShareJobs\b') { $why += 'no Request-ShareJobs for a -Root tree without the launcher' }
    T "launch: $s sizes its -j from the run lock's thread share (its compiles are admitted per launch)" ($why -join '; ') ''
}
# S115 ANDROIDLEDGER: the Android builds. The game build's compiles go through CMakeLists.txt's launcher under the kinds cc.android_game_src /
# cc.android_generated; the SDK's and the phone launcher's through the launcher their configure passes (cc.android_sdk, cc.android_tool). Each -j is
# the thread share; build_launcher.ps1 -Target pc keeps the build share (Request-ShareJobs, kind cc.tool).
T 'launch: CMakeLists.txt routes the Android game build through the launcher too, under its own kinds (cc.android_game_src, cc.android_generated)' `
    ([bool]($cm -match '(?m)^[^#\n]*\bcc\.android_game_src\b' -and $cm -match '(?m)^[^#\n]*\bcc\.android_generated\b' -and $cm -notmatch '(?m)^\s*if\(CMAKE_HOST_WIN32 AND NOT ANDROID\)')) $true
$androidSites = [ordered]@{ 'tools\android\build_game_android.ps1' = ''; 'tools\android\build_sdk_android.ps1' = 'cc.android_sdk'; 'tools\android\build_launcher.ps1' = 'cc.android_tool' }
foreach ($s in @($androidSites.Keys)) {
    $t = Get-Content -Raw -LiteralPath (Join-Path $repo $s)
    $kind = $androidSites[$s]
    $why = @()
    if ($t -notmatch '(?m)^[^#\n]*=\s*Get-ThreadShareJobs\b') { $why += 'no -j from Get-ThreadShareJobs' }
    if ($kind -and $t -notmatch ('(?m)^[^#\n]*admit_ledger\.py[^\n]*--kind;' + [regex]::Escape($kind) + ';--')) { $why += "no admission launcher of kind $kind" }
    $share = @([regex]::Matches($t, '(?m)^[^#\n]*\bRequest-ShareJobs\b[^\n]*') | ForEach-Object { $_.Value })
    if ($s -eq 'tools\android\build_launcher.ps1') { if (-not @($share | Where-Object { $_ -match 'cc\.tool' }).Count) { $why += 'the pc target lost its build share (Request-ShareJobs cc.tool)' } }
    elseif ($share.Count) { $why += 'still sizes its -j once from free memory (Request-ShareJobs)' }
    T "launch: $s runs its compiles through the admission launcher at the thread share" ($why -join '; ') ''
}
"thread_share_selftest: $(if ($fails) { "$fails FAIL" } else { 'all PASS' })$(if ($Plant) { ' (planted)' })"
exit $(if ($fails) { 1 } else { 0 })
