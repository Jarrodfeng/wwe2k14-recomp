# Selftest of the release follow (S115 RELEASEFOLLOW): tools\release\follow_lib.ps1's rules and tools\release\follow.ps1 -Plan. No build, no lock, no gh.
#   pwsh -NoProfile -File tools\release\follow_selftest.ps1           -> exit 0 only when every row is PASS
#   -Plant stale: Get-FollowStale is replaced by one that calls every tree current: the planted "one commit behind main" row must FAIL (exit 1).
#   -Plant sdk:   the SDK skip ignores the pin's commit: the "install from another commit" row must FAIL (exit 1).
#   -Plant record: the record rule ignores where the checkout is after the build: the "checkout moved during the build" row must FAIL (exit 1).
#   -Plant lock:  the old lock requests (follow.ps1 and make_release.ps1 -BuildOnly EXCLUSIVE): the "lock:" rows must FAIL (exit 1).
# Planted cases: a state file with the pc tree one commit behind main is reported stale (and follow.ps1 -Plan says so and builds nothing); an install
# whose stamp, checkout and libraries match the pin skips the SDK build, and each single difference does not; a codegen stamp older than an input is stale.
param([ValidateSet('', 'stale', 'sdk', 'record', 'lock')][string]$Plant = '')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
. (Join-Path $PSScriptRoot 'release_android.ps1')
. (Join-Path $PSScriptRoot 'follow_lib.ps1')
. (Join-Path $PSScriptRoot 'follow_lock_case.ps1')   # S115 FOLLOWLOCK: Get-FollowLockRows (section 6)
if ($Plant -eq 'stale') { function Get-FollowStale($State, [string]$Head, [string[]]$Trees) { return } }
if ($Plant -eq 'sdk') {
    $src = (Get-Content -Raw (Join-Path $PSScriptRoot 'follow_lib.ps1')).Replace('if ("$($Stamp[''commit''])" -ne $pc)', 'if ($false)')
    . ([scriptblock]::Create($src))
}
if ($Plant -eq 'record') { function Get-FollowRecordWhy([int]$Code, [string]$Main, [string]$HeadNow, [int]$DirtyNow) { if ($Code -ne 0) { return "FAILED (exit $Code)" }; return '' } }
$fails = 0
function T([string]$name, [bool]$ok, [string]$got = '') { if ($ok) { "PASS $name" } else { "FAIL $name$(if ($got) { ": $got" })"; $script:fails++ } }
$tmp = Join-Path ([IO.Path]::GetTempPath()) "follow_selftest_$PID"
[void][IO.Directory]::CreateDirectory($tmp)
function G { & git -c user.name=selftest -c user.email=selftest@localhost -c core.autocrlf=false @args *> $null }
try {
    # 1. stale trees against main's tip (the planted case: pc one commit behind main)
    $main = "$(& git -C $root rev-parse refs/heads/main)".Trim()
    $prev = "$(& git -C $root rev-parse 'refs/heads/main~1')".Trim()
    $sf = Join-Path $tmp 'follow.json'
    Write-FollowTree $sf 'pc' $prev 'v0.0.0' 'x.log' 1
    Write-FollowTree $sf 'android' $main 'v0.0.0' 'y.log' 2
    $st = Read-FollowState $sf
    T 'state: both trees kept after two writes' (("$($st.pc.commit)" -eq $prev) -and ("$($st.android.commit)" -eq $main)) ($st | ConvertTo-Json -Compress)
    $s = @(Get-FollowStale $st $main @('pc', 'android'))
    T 'stale: the pc tree one commit behind main is stale, android at main is not' (($s.Count -eq 1) -and ($s[0].Tree -eq 'pc') -and ($s[0].Why -match '^built at')) (($s | ForEach-Object { "$($_.Tree): $($_.Why)" }) -join ' | ')
    $s = @(Get-FollowStale $null $main @('pc', 'android'))
    T 'stale: no state file = every tree never followed' (($s.Count -eq 2) -and (@($s | Where-Object Why -eq 'never followed').Count -eq 2))
    $s = @(Get-FollowStale (Read-FollowState (Join-Path $tmp 'missing.json')) $main @('pc'))
    T 'stale: a missing state file reads as never followed' ($s.Count -eq 1)
    # follow.ps1 -Plan on the planted state: says pc is STALE, android at the tip, builds nothing
    $out = @(& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'follow.ps1') -Plan -StateFile $sf 2>&1 | ForEach-Object { "$_" })
    $code = $LASTEXITCODE
    $txt = $out -join "`n"
    T 'follow -Plan: exit 0' ($code -eq 0) "exit $code"
    T 'follow -Plan: pc reported STALE (one commit behind main)' ($txt -match 'pc: STALE \(built at') $txt
    T 'follow -Plan: android at main''s tip' ($txt -match "android: at main's tip") $txt
    T 'follow -Plan: PLAN ONLY, 1 tree would build' ($txt -match 'PLAN ONLY: nothing built, no lock taken \(1 tree') $txt
    T 'follow -Plan: the pc step is make_release -BuildOnly -Incremental' ($txt -match 'make_release\.ps1 -Version \S+ -Incremental -BuildOnly') $txt
    $sf2 = Join-Path $tmp 'follow_tip.json'
    Write-FollowTree $sf2 'pc' $main; Write-FollowTree $sf2 'android' $main
    $out2 = (@(& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'follow.ps1') -Plan -StateFile $sf2 2>&1 | ForEach-Object { "$_" }) -join "`n")
    T 'follow -Plan: both trees at the tip: 0 trees would build' ($out2 -match '\(0 tree\(s\) would build\)') $out2

    # 1b. the record rule (review S115 RELEASEFOLLOW): a tree is recorded at main only when its build passed and the checkout is still main, unedited
    T 'record: passed, checkout still at main and clean: recorded' ((Get-FollowRecordWhy 0 $main $main 0) -eq '')
    T 'record: a failed build: not recorded' ((Get-FollowRecordWhy 1 $main $main 0) -ne '')
    T 'record: the checkout moved during the build: not recorded (a tree at a commit it was not built from)' ((Get-FollowRecordWhy 0 $main $prev 0) -ne '')
    T 'record: a tracked edit appeared during the build: not recorded' ((Get-FollowRecordWhy 0 $main $main 2) -ne '')
    $fo = Get-Content -Raw (Join-Path $PSScriptRoot 'follow.ps1')
    T 'follow.ps1: asks Get-FollowRecordWhy before Write-FollowTree' ($fo -match '(?s)Get-FollowRecordWhy \$j\.Code \$main \$now \$dirtyNow.*Write-FollowTree \$StateFile')

    # 2. the codegen rule (build_game_android.ps1's)
    $stamp = Join-Path $tmp 'codegen.build.stamp'; $in = Join-Path $tmp 'manifest.toml'
    Set-Content $stamp 'x'; Set-Content $in 'y'
    (Get-Item $stamp).LastWriteTime = (Get-Date).AddMinutes(-10); (Get-Item $in).LastWriteTime = (Get-Date)
    T 'codegen: an input newer than the stamp: stale (PC first)' (Test-FollowCodegenStale $tmp $stamp @($in))
    (Get-Item $in).LastWriteTime = (Get-Date).AddMinutes(-20)
    T 'codegen: inputs older than the stamp: fresh (side by side)' (-not (Test-FollowCodegenStale $tmp $stamp @($in)))
    (Get-Item $in).LastWriteTime = (Get-Item $stamp).LastWriteTime.AddSeconds(3)
    T 'codegen: within the 5 s slack: fresh' (-not (Test-FollowCodegenStale $tmp $stamp @($in)))
    T 'codegen: no stamp: stale' (Test-FollowCodegenStale $tmp (Join-Path $tmp 'none.stamp') @($in))
    # S115 CREALBUILD review: ninja plans a build once, at its start; codegen rewrites files its step does not declare (the generated headers, sources.cmake),
    # so build_game_android.ps1 (which now regenerates a stale codegen itself) runs the codegen target as its own pass before the build.
    $ga = Get-Content -Raw (Join-Path $root 'tools\android\build_game_android.ps1')
    $cgAt = $ga.IndexOf('--target wwe2k14_codegen'); $bAt = $ga.IndexOf('--target $Target -j $Jobs')
    T 'codegen: build_game_android.ps1 runs the codegen target as its own ninja pass, before the build' (($cgAt -gt 0) -and ($bAt -gt $cgAt))

    # 3. the SDK skip, pure rule
    $pc = '4a38dcd204a5839abe8eb8f9df3054a27e06ce67'; $other = '1111111111111111111111111111111111111111'
    $pin = [pscustomobject]@{ id = 'pin-test'; sdk_commit = $pc }
    $okStamp = @{ commit = $pc; dirty_tracked_files = '0' }
    T 'sdk: install, checkout and libraries are the pin''s: skip' (Test-AndroidSdkPinnedPure $okStamp $pin $pc @() $true).Ok
    T 'sdk: install from another commit: build' (-not (Test-AndroidSdkPinnedPure @{ commit = $other; dirty_tracked_files = '0' } $pin $pc @() $true).Ok)
    T 'sdk: install built with uncommitted edits: build' (-not (Test-AndroidSdkPinnedPure @{ commit = $pc; dirty_tracked_files = '2' } $pin $pc @() $true).Ok)
    T 'sdk: no stamp: build' (-not (Test-AndroidSdkPinnedPure $null $pin $pc @() $true).Ok)
    T 'sdk: checkout at another commit: build' (-not (Test-AndroidSdkPinnedPure $okStamp $pin $other @() $true).Ok)
    T 'sdk: checkout with a tracked change: build' (-not (Test-AndroidSdkPinnedPure $okStamp $pin $pc @(' M src/a.cpp') $true).Ok)
    T 'sdk: a library missing from the install: build' (-not (Test-AndroidSdkPinnedPure $okStamp $pin $pc @() $false).Ok)
    T 'sdk: libraries written after the stamp (an install outside build_sdk_android.ps1): build' (-not (Test-AndroidSdkPinnedPure $okStamp $pin $pc @() $true $true).Ok)
    T 'sdk: no pin: build' (-not (Test-AndroidSdkPinnedPure $okStamp $null $pc @() $true).Ok)

    # 4. the SDK skip on files: a scratch SDK checkout, install folder and pin list
    $sdk = Join-Path $tmp 'sdk'; $inst = Join-Path $tmp 'inst'
    [void][IO.Directory]::CreateDirectory($sdk); [void][IO.Directory]::CreateDirectory((Join-Path $inst 'lib'))
    G init -q $sdk
    [IO.File]::WriteAllText((Join-Path $sdk 'a.c'), "int a;`n")
    G -C $sdk add a.c
    G -C $sdk commit -q -m one
    $sha = "$(& git -C $sdk rev-parse HEAD)".Trim()
    $pins = Join-Path $tmp 'pins.json'
    [IO.File]::WriteAllText($pins, (@{ pins = @(@{ id = 'pin-old'; sdk_commit = $other }, @{ id = 'pin-scratch'; sdk_commit = $sha }) } | ConvertTo-Json -Depth 4))
    foreach ($so in 'librexruntime.so', 'librexgpu-xenos.so') { Set-Content (Join-Path $inst "lib\$so") 'so' }
    Set-Content (Join-Path $inst 'sdk_commit.txt') @("commit=$sha", 'branch=android', 'dirty_tracked_files=0', 'built=2026-12-06 00:00', 'run=selftest')
    $r = Test-AndroidSdkPinned $inst $sdk $pins
    T 'sdk files: a matching pin (the LAST entry) skips the SDK build' $r.Ok $r.Why
    $so = Join-Path $inst 'lib\librexruntime.so'
    $soTime = (Get-Item $so).LastWriteTime
    (Get-Item $so).LastWriteTime = (Get-Item (Join-Path $inst 'sdk_commit.txt')).LastWriteTime.AddMinutes(1)
    $r = Test-AndroidSdkPinned $inst $sdk $pins
    T 'sdk files: a library written after the stamp (a hand install): build' (-not $r.Ok) $r.Why
    (Get-Item $so).LastWriteTime = $soTime
    [IO.File]::WriteAllText((Join-Path $sdk 'a.c'), "int a; int edited;`n")
    $r = Test-AndroidSdkPinned $inst $sdk $pins
    T 'sdk files: a tracked edit in the checkout: build' (-not $r.Ok) $r.Why
    G -C $sdk checkout -q -- a.c
    Set-Content (Join-Path $inst 'sdk_commit.txt') @("commit=$other", 'dirty_tracked_files=0')
    $r = Test-AndroidSdkPinned $inst $sdk $pins
    T 'sdk files: the install from another commit: build' (-not $r.Ok) $r.Why

    # 5. the scripts that call it
    $ba = Get-Content -Raw (Join-Path $root 'tools\android\build_all.ps1')
    # S115 ANDROIDLEDGER: every build asks (a dev build as a release): the call stands on its own line, not under `if ($Release)`, ahead of the SDK build
    $askAt = ([regex]::Match($ba, '(?m)^\$sdkSkip = Test-AndroidSdkPinned ')).Index
    $sdkAt = $ba.IndexOf('build_sdk_android.ps1"')
    T 'build_all.ps1: every build (dev and -Release) asks Test-AndroidSdkPinned before the SDK build' (($askAt -gt 0) -and ($sdkAt -gt $askAt)) "ask at $askAt, sdk build at $sdkAt"
    $rel = Get-Content -Raw (Join-Path $PSScriptRoot 'release.ps1')
    T 'release.ps1: a stale tree follows first (follow.ps1)' ($rel.Contains("follow.ps1") -and $rel.Contains('Get-FollowStale'))
    T 'release.ps1: its follow waits for the run lock as long as make_release did (240 min, not build.ps1''s 3)' ($rel -match "follow\.ps1'\)[^\r\n]*'-LockWaitMinutes', '240'")
    $mr = Get-Content -Raw (Join-Path $PSScriptRoot 'make_release.ps1')
    T 'make_release.ps1: -BuildOnly ends after the pin check' ($mr -match '(?s)SDK pin check failed.*if \(\$BuildOnly\)[^\r\n]*exit 0.*# ---- 3\. collect')
    $sa = Get-Content -Raw (Join-Path $root 'tools\android\build_sdk_android.ps1')
    T 'build_sdk_android.ps1: the stamp is removed before a build (a failed build leaves none)' ($sa -match '(?s)Remove-Item[^\r\n]*sdk_commit\.txt.*--target install')

    # 6. the run lock (S115 FOLLOWLOCK): the follow takes a BUILD hold and its build-only children re-enter it (a scratch copy of the run lock)
    foreach ($r in (Get-FollowLockRows $root (Join-Path $tmp 'lock') -Plant:($Plant -eq 'lock'))) { T $r.Name $r.Ok $r.Got }
} catch { T 'the rows ran without an error' $false "$($_.Exception.Message)" }
finally { Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue }
"follow_selftest: $(if ($fails) { "$fails FAIL" } else { 'all PASS' })$(if ($Plant) { " (planted: $Plant)" })"
exit $(if ($fails) { 1 } else { 0 })
