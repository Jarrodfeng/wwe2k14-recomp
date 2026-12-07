# Builds take their share of the threads (S112 RELEASEONE; docs\DECISIONS.md 2026-12-04 22:2x, Jarrod: "Is there a structural optimizaifon to
# building the APK in general? ... not using all our cores"). A build's compile count (ninja -j, or the Want it asks the compile queue for) is
# sized from the run lock: the number of BUILD slots held right now (tools\runlock.ps1 Get-RunLockBuildSlots). All the PC's threads when alone,
# an even split otherwise. One mechanism: the run lock already counts the builds; this only divides by that count.
# Memory, not only threads (the review, Jarrod's decision A): the share is only what a build ASKS for. Request-ShareJobs asks the build share
# (tools\admit\Admit.ps1 Request-BuildParallel: as many compiles as fit in the memory free now at each kind's measured per-unit peak, tools\admit\admit.json;
# S112 ADMITSTALL: no queue, answered at once) and the -j is min(the share, what free memory allows). S115 GAMELAUNCH: the PC game build no longer sizes
# its -j here (CMakeLists.txt's compiler launcher admits each unit at its launch; tools\build.ps1 and make_release take Get-ThreadShareJobs alone): Request-ShareJobs is for the
# builds that bypass that launcher (build.ps1 on an older -Root tree, the PC SDK build, the PC phone-launcher build, make_release's narrow v3 build). S115
# ANDROIDLEDGER: the Android game, SDK and phone-launcher builds have the launcher too (kinds cc.android_*) and take Get-ThreadShareJobs alone.
#
#   . "$ProjectRoot\tools\runlock.ps1"; . "$ProjectRoot\tools\harness\thread_share.ps1"; . "$ProjectRoot\tools\admit\Admit.ps1"
#   $lock = Enter-RunLock -Name X -Mode Build
#   if ($Jobs -lt 1) { $Jobs = Request-ShareJobs -Lock $lock -Who 'X' -Kind cc.game_src }      # -Jobs N given by hand still wins
#   cmake --build ... -j $Jobs; Release-BuildParallel
#
# The share, by the caller's hold:
#   EXCLUSIVE (a release's make_release / its Android chain, tools\build.ps1 in the main checkout, build_sdk.ps1): no other build can hold a slot
#             (a build hold keeps every exclusive taker out, and the reverse), so all the threads.
#   BUILD     threads / (live build slots, this one included), at least 1.
#   none      (a caller that holds no run lock yet: build_launcher.ps1 -Target android, tip_exe.ps1 before lane_exe takes its slot)
#             threads / (live build slots + 1): it counts itself.
# Known limit: the share is read once, when the build starts (ninja cannot change -j mid-build); a build that starts later gets the smaller share
# and the earlier one keeps its count until it ends.
# Dot-sourcing this file runs nothing and adds no variable: functions only. -LiveBuilds / -Threads are the selftest's
# (tools\harness\thread_share_selftest.ps1).

function Get-ThreadShareJobs {
    param($Lock = $null, [string]$Who = '', [int]$LiveBuilds = -1, [int]$Threads = 0, [switch]$Quiet)
    if ($Threads -lt 1) { $Threads = [Environment]::ProcessorCount }
    $mode = if ($Lock) { "$($Lock.Mode)" } else { '' }
    if ($mode -eq 'Exclusive') {
        $jobs = $Threads
        $why = "an exclusive hold: all $Threads threads"
    } else {
        if ($LiveBuilds -lt 0) { $LiveBuilds = @(Get-RunLockBuildSlots | Where-Object Live).Count }
        $n = if ($mode -eq 'Build') { [Math]::Max(1, $LiveBuilds) } else { $LiveBuilds + 1 }
        $jobs = [int][Math]::Max(1, [Math]::Floor($Threads / $n))
        $why = if ($n -eq 1) { "the only build: all $Threads threads" } else { "$Threads threads / $n builds$(if ($mode -ne 'Build') { ' (this one counted, it holds no slot)' })" }
    }
    if (-not $Quiet) { Write-Host "[share] $(if ($Who) { "${Who}: " })$jobs jobs ($why)" }
    return $jobs
}

# A game / SDK build's -j (S112 RELEASEONE review, Jarrod's decision A: "min(thread share, what free RAM allows at the measured per-unit peak)"): the build
# share (S112 ADMITSTALL: no queue) is asked for this build's thread share, capped at the kind's max_slots; its answer is the -j, given at once.
# Kinds (admit.json): cc.game_src (our game sources and the generated code of a whole game build: 2.4 GB, S115 ADMITPEAK: the largest split part measured), cc.generated
# (generated code only), cc.sdk (the SDK), cc.tool (the launcher). The caller dot-sources tools\admit\Admit.ps1; its Release-BuildParallel after the
# cmake --build releases nothing (kept as the callers' shape). WWE_NO_ADMIT=1 = the share; WWE_BUILD_PARALLEL=N = min(share, N).
# Known limit: the memory is read once, when the build starts; two builds that start in the same second are each sized as if alone.
function Request-ShareJobs {
    param($Lock = $null, [string]$Who = '', [string]$Kind = '', [int]$LiveBuilds = -1, [int]$Threads = 0, [switch]$Quiet)
    if (-not $Kind) { throw 'Request-ShareJobs: -Kind is required (an admit.json kind: cc.game_src, cc.generated, cc.sdk, cc.tool)' }
    $share = Get-ThreadShareJobs -Lock $Lock -Who $Who -LiveBuilds $LiveBuilds -Threads $Threads -Quiet:$Quiet
    $slots = Get-AdmitKindSlots $Kind
    $want = if ($slots -gt 0) { [Math]::Min($share, $slots) } else { $share }
    # S112 (main session, v0.5.2.1 release): a build always makes progress with ONE compile, so its minimum is 1, not the queue's quarter of the want:
    # cc.sdk asked want 32 / min 8 = 8 x 2 GB + the 4 GB floor = 20 GB with 19.3 GB free, and the release's APK build waited for memory that never came.
    return (Request-BuildParallel -Want $want -Kind $Kind -Min 1)
}
