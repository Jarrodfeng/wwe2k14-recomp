# Session 25 item 3: build the release zip, and fail if anything forbidden is inside.
#
#   pwsh -NoProfile -File tools\release\make_release.ps1 -Version v0.1.0-playtest [-Playtest] [-Incremental]
#
# 1. Refuses uncommitted changes to tracked files, a -Version different from the VERSION file (commit VERSION first),
#    and an SDK patch export (patches\rexglue-sdk\full) that doesn't rebuild the SDK branch exactly.
#    -Playtest: the version must say "playtest" (the launcher then turns the performance report on by default).
# 2. Builds from the committed state in its own folder, out\release\build (deleted first unless -Incremental), with
#    -DWWE2K14_RELEASE=ON (no "+dev" in the version), under the run lock. The SDK DLLs come from the same SDK as
#    tools\build.ps1 and must pass its pin check.
# 3. Collects exactly these files (nothing is picked up by wildcard):
#      wwe2k14.exe, wwe2k14_launcher.exe, rexruntime.dll, rexgpu-xenos.dll (build outputs)
#      data\ids\characters.json, data\ids\arenas.json (our id tables, db\ids)
#      README.md, LICENSE, THIRD_PARTY_NOTICES.md, CHANGELOG.md (docs\release)
#    The list of runtime files was found from the imports of each binary (llvm-objdump -p) and a run from an empty
#    folder (Session 25 Item 3 check).
#    Third-party redistributables (Jarrod, 2026-10-17), copied unmodified and checked byte for byte against their
#    source:
#      msvcp140.dll, msvcp140_atomic_wait.dll, vcruntime140.dll, vcruntime140_1.dll: the Microsoft Visual C++
#        runtime, app-local next to the exe (Visual Studio 2022's Distributable Code list: "any of the files within
#        [VisualStudioFolder]\VC\redist", unmodified);
#      nvidia\sl.interposer.dll, sl.common.dll, sl.dlss.dll (NVIDIA Streamline, MIT), nvidia\nvngx_dlss.dll (NVIDIA RTX
#        SDK licence: distributable in an application, with NVIDIA's terms passed on and NVIDIA DLSS credited) and
#        NVIDIA's licence files. The game asks Streamline for kFeatureDLSS only; DLSS ran from a folder holding just
#        these four (run 1758).
# 4. The forbidden-content scan (any hit fails the release, nothing is zipped):
#      extensions .pac .bik .bik2 .xex .iso .cac (and .pdb / .map: symbols are not shipped);
#      a source path under game_data\, generated\, or out\ other than out\release\build's four binaries;
#      NVIDIA files (nvngx_*, sl.*) other than the redistributables above, which must equal their source byte for byte;
#      a SHA-256 match with any file under game_data\ (only same-size files are hashed: exact and fast).
#    The finished zip's entry list is scanned again.
# 5. Writes out\release\wwe2k14-recomp-<Version>.zip, its .sha256 and a copy of the docs.
#
#   -V3Exe      (Session 95; Session 102: OPT-IN. Off until one wide build has compiled, the W1 determinism pair has passed and Jarrod has OK'd
#               the player default; -NoV3Exe is accepted and does nothing, -V3Exe with -NoV3Exe is refused; -V3Narrow = the old guest-code-only way)
#               also build and ship wwe2k14_v3.exe: the same game code compiled for x86-64-v3 (AVX2, BMI, FMA, MOVBE;
#               -ffp-contract=off keeps the results bit-identical); the launcher starts it when the CPU has every feature (src\launcher\cpu_features.h)
#               and its version matches wwe2k14.exe's. The wide build is a second configure (our sources AND the guest code at v3) in out\release\build_v3.
#   -GuestProfdata F  (Session 102 W2) profile-guided guest code AND our sources (-GuestProfileNarrow: guest code only), both exes; forces a clean build
#               (a profile is never mixed with objects of another one); the build log's out-of-date profile warnings are counted and the release stops above
#               -MaxStaleProfileTUs (default 200, unconfirmed: set from the first real training build).
#   -PlanOnly   print the cmake configure lines of both exes and exit (before the lock, the git checks and any build).
#   -BuildOnly  (S115 RELEASEFOLLOW, tools\release\follow.ps1) the build only: the state checks, configure, flags check, both exes, the viewer, the DLLs and
#               the SDK pin check, then exit 0; no collect, no scan, no zip (the release does those, on the folder this keeps at main's tip).
#   -SelfTest   test the scan itself (no build, no zip): a scratch stage with three planted forbidden files (a game
#               file's bytes under a harmless name, an nvngx_*.dll, a .bik2) must give three hits; exit 0 = the scan
#               caught all three.
#
#   -LocalTest NAME   (Session 39) a local test build for Jarrod's own PCs, never published: the version is VERSION +
#               "-NAME-playtest" (no -Version needed), the SDK patch export check is skipped (a branch SDK such as
#               native is not in the series), the zip goes to out\release\localtest\ (apart from the releases,
#               which release.ps1 publishes from out\release\), and the performance test ships with it: the route
#               s41_perf_breakdown.txt as perf_test.txt (Session 41; the launcher then offers its PERFORMANCE TEST) and
#               tools\native\PERFORMANCE_TEST.txt (the steps). Same build, same forbidden scan.
param([string]$Version = '', [switch]$Playtest, [switch]$Incremental, [switch]$SelfTest, [string]$LocalTest = '', [switch]$V3Exe, [switch]$NoV3Exe, [switch]$V3Narrow, [switch]$BenchButton,
      [string]$GuestProfdata = '', [switch]$GuestProfileNarrow, [int]$MaxStaleProfileTUs = 200, [switch]$PlanOnly, [switch]$BuildOnly)
# Session 102 W2: profile-guided builds, see the header. (The SDK DLL profile path was removed again: docs\research\part2\W1_W2_build.md "SDK profile".)
# Session 102 W1: the AVX2 build is OPT-IN (-V3Exe). -NoV3Exe stays accepted as a no-op alias; both together is a mistake.
if ($V3Exe -and $NoV3Exe) { "make_release: FAILED: -V3Exe and -NoV3Exe together"; exit 1 }
# 2026-11-18 (Jarrod: use AVX2 where the device supports it; the launcher picks wwe2k14_v3.exe, src\launcher\exe_pick.h): the AVX2 exe is part of EVERY release. -NoV3Exe opts out; -V3Exe is now the default (accepted).
if (-not $NoV3Exe) { $V3Exe = [switch]$true }
$ErrorActionPreference = 'Stop'
$R = 'C:\Users\Jarrod\wwe2k14-recomp'
Set-Location $R

function Fail([string]$why) { "make_release: FAILED: $why"; exit 1 }
. (Join-Path $PSScriptRoot 'release_configure_args.ps1')
# Session 102: the profile and the configure lines, before anything else can fail (-PlanOnly stops there).
$profFull = ''
if ($GuestProfdata) {
    if (-not (Test-Path -LiteralPath $GuestProfdata -PathType Leaf)) { Fail "-GuestProfdata: $GuestProfdata not found" }
    $profFull = (Resolve-Path -LiteralPath $GuestProfdata).Path
}
$baseCfg = Get-ReleaseConfigureArgs -Profdata $profFull -Narrow:$GuestProfileNarrow
$wideCfg = Get-ReleaseConfigureArgs -Wide -Profdata $profFull -Narrow:$GuestProfileNarrow
$forceClean = [bool]$GuestProfdata
# 2026-11-18: after each configure, read the compile flags back (check_build_flags.py; S115 STREAMDEL: one game build, no stream switch to check)
# and the ISA / profile are what the configure args asked for. A stale cache value fails the release here, before the long build.
function Test-ConfiguredFlags([string]$dir, [string]$isa) {
    $a = @('-I', (Join-Path $PSScriptRoot 'check_build_flags.py'), $dir, '--guest', $isa, '--ours', $isa)
    if ($profFull) { $a += @('--profdata', $profFull); if (-not $GuestProfileNarrow) { $a += @('--pgo-ours', 'yes') } }
    $o = & py @a 2>&1
    if ($LASTEXITCODE) { Fail "check_build_flags.py on $dir failed:`n$($o -join "`n")" }
    "flags: $dir ok (stream-free cache, isa $isa)"
}
if ($PlanOnly) {
    "plan: clean build: $(if ($forceClean -or -not $Incremental) { 'yes' } else { 'no' })$(if ($forceClean) { ' (forced by -GuestProfdata)' })"
    "plan: base configure: cmake --preset win-amd64-release -B out\release\build -DWWE2K14_RELEASE=ON $($baseCfg -join ' ')"
    if ($V3Exe -and -not $V3Narrow) { "plan: wide configure: cmake --preset win-amd64-release -B out\release\build_v3 -DWWE2K14_RELEASE=ON $($wideCfg -join ' ')" }
    else { "plan: no wide configure ($(if ($V3Exe) { '-V3Narrow' } else { '-NoV3Exe' }))" }
    exit 0
}

$badExt = '.pac', '.bik', '.bik2', '.xex', '.iso', '.cac', '.pdb', '.map', '.pck', '.dlc', '.arc'  # Session 32: + DLC files
# Session 32: DLC is the player's own game content too. Xbox 360 content packages (STFS: CON / LIVE / PIRS) and DLC
# catalogs (DLCC) are refused by their first four bytes, whatever their name, and so is any file in a folder named dlc
# (or dlc_*, dlc2, ...) on either the published or the source path.
$badMagic = 'CON ', 'LIVE', 'PIRS', 'DLCC'
function Test-DlcPath([string]$p) { return ($p -replace '/', '\') -match '(^|\\)dlc[^\\]*\\' }
function Get-Magic([string]$path) {
    try {
        $fs = [System.IO.File]::OpenRead($path)
        try { $b = New-Object byte[] 4; $n = $fs.Read($b, 0, 4) } finally { $fs.Dispose() }
        if ($n -lt 4) { return '' }
        return [System.Text.Encoding]::ASCII.GetString($b)
    } catch { return '(unreadable)' }  # review: fail closed, an unreadable file is a hit
}

# The forbidden-content scan of $stage. $files: published path -> source; $buildOutputs: the published paths that
# may come from $build. Returns the hits (empty = clean).
function Get-ForbiddenHits([string]$stage, $files, [string[]]$buildOutputs, [string]$build, $redist = @{}) {
    $hits = [System.Collections.Generic.List[string]]::new()
    $tracked = @(git -C $R ls-files | ForEach-Object { (Join-Path $R $_).ToLowerInvariant() -replace '/', '\' })
    $staged = @(Get-ChildItem -Recurse -File $stage)
    foreach ($f in $staged) {
        $rel = $f.FullName.Substring($stage.Length + 1)
        if ($badExt -contains $f.Extension.ToLowerInvariant()) { $hits.Add("forbidden extension: $rel") }
        $magic = Get-Magic $f.FullName
        if ($badMagic -ccontains $magic -or $magic -eq '(unreadable)') { $hits.Add("Xbox content package or DLC catalog (magic '$magic'): $rel") }
        if (Test-DlcPath $rel) { $hits.Add("in a DLC folder: $rel") }
        if ($redist.Contains($rel)) {
            # A third-party redistributable: allowed only as an unmodified copy of its source.
            if ((Get-FileHash -LiteralPath $f.FullName).Hash -ne (Get-FileHash -LiteralPath $redist[$rel]).Hash) {
                $hits.Add("redistributable differs from its source: $rel")
            }
            continue
        }
        if ($f.Name -match '^(nvngx_|sl\.)') { $hits.Add("NVIDIA file: $rel") }
        if (-not $files.Contains($rel)) { $hits.Add("not on the file list: $rel") }
    }
    foreach ($k in $files.Keys) {
        if ($redist.Contains($k)) { continue }  # checked above (byte for byte against its source)
        $src = [System.IO.Path]::GetFullPath($files[$k]).ToLowerInvariant()
        $isBuild = $buildOutputs -contains $k -and $src.StartsWith(([System.IO.Path]::GetFullPath($build)).ToLowerInvariant() + '\')
        if (Test-DlcPath $src) { $hits.Add("from a DLC folder: $k <- $src") }
        foreach ($forbidden in 'game_data', 'generated', 'out') {
            $root = (Join-Path $R $forbidden).ToLowerInvariant() + '\'
            if ($src.StartsWith($root) -and -not $isBuild) { $hits.Add("from $forbidden\: $k <- $src") }
        }
        if (-not $isBuild -and $tracked -notcontains $src) { $hits.Add("not a committed file: $k <- $src") }
    }
    # Hash match against every file under game_data\ (same size only; the size list is cheap).
    $bySize = @{}
    foreach ($f in $staged) { $bySize[[string]$f.Length] = $true }
    $gameFiles = 0; $hashed = 0
    foreach ($g in Get-ChildItem -Recurse -File (Join-Path $R 'game_data') -ErrorAction SilentlyContinue) {
        $gameFiles++
        if (-not $bySize.ContainsKey([string]$g.Length)) { continue }
        $hashed++
        $gh = (Get-FileHash -LiteralPath $g.FullName -Algorithm SHA256).Hash
        foreach ($f in $staged | Where-Object { $_.Length -eq $g.Length }) {
            if ((Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash -eq $gh) {
                $hits.Add("same bytes as a game file: $($f.Name) = $($g.FullName.Substring($R.Length + 1))")
            }
        }
    }
    Write-Host "scan: $($staged.Count) files staged; $gameFiles game files checked by size, $hashed hashed"
    return , $hits
}

if ($SelfTest) {
    $st = Join-Path $R 'out\release\selftest'
    if (Test-Path $st) { Remove-Item -Recurse -Force $st }
    $null = New-Item -ItemType Directory -Force -Path $st
    # The smallest game file (fast to hash), copied under a harmless name: only the hash check can catch it.
    $small = Get-ChildItem -Recurse -File (Join-Path $R 'game_data\extracted') | Where-Object Length -gt 64 | Sort-Object Length | Select-Object -First 1
    Copy-Item -LiteralPath $small.FullName (Join-Path $st 'notes.txt')
    Set-Content -LiteralPath (Join-Path $st 'nvngx_dlss.dll') -Value 'not a real dll'
    Set-Content -LiteralPath (Join-Path $st 'intro.bik2') -Value 'not a real movie'
    # An allowed redistributable whose bytes differ from its source (a tampered or wrong file).
    $null = New-Item -ItemType Directory -Force -Path (Join-Path $st 'nvidia')
    Set-Content -LiteralPath (Join-Path $st 'nvidia\sl.dlss.dll') -Value 'not the real sl.dlss.dll'
    # Session 32: a fake Xbox package under a harmless name (our own bytes: LIVE + zeros), and a file in a dlc folder.
    [System.IO.File]::WriteAllBytes((Join-Path $st 'readme2.txt'), [byte[]](@(0x4C, 0x49, 0x56, 0x45) + (,0 * 60)))
    $null = New-Item -ItemType Directory -Force -Path (Join-Path $st 'dlc')
    Set-Content -LiteralPath (Join-Path $st 'dlc\pack.txt') -Value 'not a real pack'
    $planted = [ordered]@{ 'notes.txt' = Join-Path $R 'README.md'; 'nvngx_dlss.dll' = Join-Path $R 'README.md'; 'intro.bik2' = Join-Path $R 'README.md'
                           'nvidia\sl.dlss.dll' = Join-Path $R 'thirdparty\streamline\sdk\bin\x64\sl.dlss.dll'
                           'readme2.txt' = Join-Path $R 'README.md'; 'dlc\pack.txt' = Join-Path $R 'README.md' }
    $red = @{ 'nvidia\sl.dlss.dll' = Join-Path $R 'thirdparty\streamline\sdk\bin\x64\sl.dlss.dll' }
    $h = Get-ForbiddenHits $st $planted @() $st $red
    $h | ForEach-Object { "  hit: $_" }
    $want = @('same bytes as a game file: notes.txt', 'NVIDIA file: nvngx_dlss.dll', 'forbidden extension: intro.bik2',
              'redistributable differs from its source: nvidia\sl.dlss.dll',
              "Xbox content package or DLC catalog (magic 'LIVE'): readme2.txt", 'in a DLC folder: dlc\pack.txt')
    $missed = @($want | Where-Object { $w = $_; -not ($h | Where-Object { $_.StartsWith($w) }) })
    Remove-Item -Recurse -Force $st
    if ($missed.Count) { "make_release -SelfTest: FAILED, missed: $($missed -join '; ')"; exit 1 }
    "make_release -SelfTest: PASS (the scan caught all $($want.Count) planted files; game file planted: $($small.Length) bytes)"
    exit 0
}
$fileVersion = (Get-Content (Join-Path $R 'VERSION') -TotalCount 1).Trim()
$suffix = ''
if ($LocalTest) {
    if ($LocalTest -notmatch '^[a-z0-9][a-z0-9-]*$') { Fail "-LocalTest wants a short lower-case name (letters, digits, -)" }
    if ($Version) { Fail "-LocalTest names the version itself; leave out -Version" }
    $suffix = "-$LocalTest-playtest"
    $Version = "$fileVersion$suffix"
    $Playtest = [switch]$true
}
if (-not $Version) { Fail "-Version is required" }

# ---- 1. state
if ("$fileVersion$suffix" -ne $Version) { Fail "VERSION says '$fileVersion', -Version is '$Version' (edit VERSION and commit it first)" }
if ($Playtest -and $Version -notmatch 'playtest') { Fail "-Playtest needs a version with 'playtest' in it" }
if (-not $Playtest -and $Version -match 'playtest') { Fail "'$Version' is a playtest version: pass -Playtest" }
$dirty = @(git status --porcelain --untracked-files=no)
if ($dirty.Count) { Fail "uncommitted changes:`n$($dirty -join "`n")" }
# The SDK changes travel only as patches\rexglue-sdk\full: they must rebuild the SDK branch exactly (Session 25: the old
# patch series silently didn't).
if ($LocalTest) {
    "SDK patch export check skipped (-LocalTest: a local test build of a branch SDK, never published)"
} else {
    $sdkCheck = py "$R\tools\sdk_patches\export_series.py" --check 2>&1
    if ($LASTEXITCODE) { Fail "the SDK patch export is out of date (run py tools\sdk_patches\export_series.py, commit full\):`n$($sdkCheck -join "`n")" }
    $sdkCheck | Select-Object -Last 1
}
$commit = (git rev-parse --short HEAD).Trim()
"make_release: $Version from commit $commit$(if ($Playtest) { ' (playtest)' })"

# ---- 2. build
$build = Join-Path $R 'out\release\build'
. "$R\tools\env.ps1" *> $null
. "$R\tools\runlock.ps1"
. "$PSScriptRoot\..\harness\thread_share.ps1"
. "$PSScriptRoot\..\admit\Admit.ps1"
. "$PSScriptRoot\parallel_builds.ps1"
$sdkCmake = (Select-String -Path "$R\out\build\win-amd64-release\CMakeCache.txt" -Pattern '^rexglue_DIR:PATH=(.*)$').Matches[0].Groups[1].Value
if ($GuestProfdata) { "profile: guest code$(if (-not $GuestProfileNarrow) { ' and our sources' }) from $GuestProfdata (clean build)" }
# S115 FOLLOWLOCK: -BuildOnly (tools\release\follow.ps1's child) asks BUILD, so it re-enters the follow's build hold (an EXCLUSIVE request inside a build
# hold throws); the full release keeps the exclusive hold (release.ps1 runs it after the follow has exited).
$lock = Enter-RunLock -Name "make_release $Version" -Mode $(if ($BuildOnly) { 'Build' } else { 'Exclusive' })
try {
    if ((-not $Incremental -or $forceClean) -and (Test-Path $build)) { Remove-Item -Recurse -Force $build }
    $t0 = Get-Date
    $log = Join-Path $R "logs\release_build_$Version.log"
    cmake --preset win-amd64-release -B $build -DWWE2K14_RELEASE=ON "-DWWE2K14_VERSION_SUFFIX=$suffix" "-Drexglue_DIR=$sdkCmake" @baseCfg *>&1 | Out-File $log
    if ($LASTEXITCODE) { Fail "configure failed (see $log)" }
    Test-ConfiguredFlags $build 'base'
    $wide = $V3Exe -and -not $V3Narrow
    $builds = @(@{ Name = 'wwe2k14.exe'; Exe = 'cmake'; Argv = @('--build', $build); Log = $log })
    if ($wide) {
        # Session 102 W1: the wide build, a second build folder with its own configure (our sources AND the generated guest code at x86-64-v3,
        # -ffp-contract=off in both). Only the game exe target is built; the DLLs, launcher and viewer are the base build's (the SDK stays SSE4.1).
        # S112 RELEASEPAR: configured before either build starts, so the two build side by side below; its own log.
        $buildV3 = Join-Path $R 'out\release\build_v3'
        $logV3 = Join-Path $R "logs\release_build_${Version}_v3.log"
        if ((-not $Incremental -or $forceClean) -and (Test-Path $buildV3)) { Remove-Item -Recurse -Force $buildV3 }
        cmake --preset win-amd64-release -B $buildV3 -DWWE2K14_RELEASE=ON "-DWWE2K14_VERSION_SUFFIX=$suffix" "-Drexglue_DIR=$sdkCmake" `
            @wideCfg *>&1 | Out-File $logV3
        if ($LASTEXITCODE) { Fail "wwe2k14_v3.exe configure failed (see $logV3)" }
        Test-ConfiguredFlags $buildV3 'v3'
        $builds += @{ Name = 'wwe2k14_v3.exe'; Exe = 'cmake'; Argv = @('--build', $buildV3, '--target', 'wwe2k14'); Log = $logV3 }
    }
    # S112 RELEASEONE: the compile queue is asked for all the threads (the exclusive hold; -BuildOnly: the build hold's share, tools\harness\thread_share.ps1
    # Get-ThreadShareJobs) and the builds run what memory admits; the hold ends with
    # the builds (the viewer build below takes its own). S112 RELEASEPAR: ONE ask for both exes; the grant is split between them
    # (tools\release\parallel_builds.ps1 Get-ParallelBuildSplit, a unit kept back for the second main.cpp) and they build at the same time, each into
    # its own log. A failure in either stops the other and fails the release naming that build's log. A grant too small to split: one after the other.
    # S115 GAMELAUNCH: both exes' trees route every compile through the reservation ledger (CMakeLists.txt's compiler launcher), so each unit is admitted at its own
    # launch and the grant split below is threads only: the run lock's thread share (all the threads under the exclusive hold; -BuildOnly, a release
    # follow's child beside the Android build, gets its share), WWE_BUILD_PARALLEL caps it; no once-at-start memory sizing.
    $jobs = Get-ThreadShareJobs -Lock $lock -Who "make_release $Version$(if ($wide) { ' (both exes)' })"
    if ("$env:WWE_BUILD_PARALLEL" -match '^\d+$' -and [int]$env:WWE_BUILD_PARALLEL -ge 1) { $jobs = [Math]::Min($jobs, [int]$env:WWE_BUILD_PARALLEL) }
    $split = Get-ParallelBuildSplit -Granted $jobs -Builds $builds.Count
    # S112 RELEASEPAR review finding 4 (main session's call): side by side pays only where one file (src\main.cpp, ~84 s) is the critical path, i.e. an
    # incremental build; a clean build is compile-count bound (~1500 s of work per exe) and two half-width builds are slower than two full ones in series.
    $clean = (-not $Incremental) -or $forceClean
    if ($clean -and $builds.Count -gt 1) { $split = $null; "build: one after the other (a clean build is bound by compile count, not by main.cpp)" }
    $sets = [System.Collections.Generic.List[object]]::new()
    if ($split) {
        for ($i = 0; $i -lt $builds.Count; $i++) { $builds[$i].Argv += @('-j', $split[$i]) }
        $sets.Add($builds)
        if ($builds.Count -gt 1) { "build: side by side, -j $($split -join ' + ') of the $jobs granted" }
    } else {
        foreach ($b in $builds) { $b.Argv += @('-j', $jobs); $sets.Add(@($b)) }
        if (-not $clean) { "build: one after the other, -j $jobs each (a grant of $jobs is too small to split)" }
    }
    # S115 CODEGEN (docs\research\s115\CODEGEN.md): codegen as its own pass first (base folder, then the v3 folder), one at a time, before the exe
    # builds: in one pass the units reading the generated headers were planned clean before codegen rewrote them (build.ps1 has the same pass).
    $cg = @(@{ Name = 'codegen'; Exe = 'cmake'; Argv = @('--build', $build, '--target', 'wwe2k14_codegen'); Log = $log })
    if ($wide) { $cg += @{ Name = 'codegen (v3 folder)'; Exe = 'cmake'; Argv = @('--build', $buildV3, '--target', 'wwe2k14_codegen'); Log = $logV3 } }
    for ($i = $cg.Count - 1; $i -ge 0; $i--) { $sets.Insert(0, @($cg[$i])) }
    foreach ($set in $sets) {
        $res = Invoke-ParallelBuilds -Builds $set
        foreach ($x in $res.Results) { "build: $($x.Name) $($x.State) in $($x.Seconds) s (log $($x.Log))" }
        if ($res.Failed) {
            $stopped = @($res.Results | Where-Object State -eq 'stopped' | ForEach-Object Name)
            Fail "$($res.Failed.Name) build failed, exit $($res.Failed.Code) (see $($res.Failed.Log))$(if ($stopped.Count) { "; stopped: $($stopped -join ', ')" })"
        }
    }
    $staleBase = if ($GuestProfdata) { Get-ProfileStaleCount $log } else { 0 }   # review 8: counted before the viewer build appends to the same log
    $staleV3 = if ($GuestProfdata -and $wide) { Get-ProfileStaleCount $logV3 } else { 0 }
    foreach ($dll in Get-ChildItem "$env:REXSDK\bin\rex*.dll") { Copy-Item $dll.FullName (Join-Path $build $dll.Name) -Force }
    # Session 98 (Jarrod: "Obviously we'll need to add those to the PC build"): the Arena Viewer / Superstar Importer. Our own code; it reads the player's files at run time.
    pwsh -NoProfile -File "$R\tools\assets\build_viewer.ps1" *>&1 | Out-File $log -Append
    if ($LASTEXITCODE) { Fail "wwe2k14_assets.exe failed (see $log)" }
    Copy-Item (Join-Path $R 'out\tools\wwe2k14_assets.exe') (Join-Path $build 'wwe2k14_assets.exe') -Force
    if ($V3Exe -and $V3Narrow) {
        try { $jobs = Request-ShareJobs -Lock $lock -Who "make_release $Version v3 (generated code)" -Kind cc.generated } catch { Fail "not admitted, nothing built: $($_.Exception.Message)" }
        & py "$R\tools\perf\guest_variant_exe.py" --name v3 --variant $(if ($profFull) { "pgouse+v3" } else { "v3" }) $(if ($profFull) { "--profdata", $profFull }) --tus all --jobs $jobs --build-dir $build --dlls $build `
            --out (Join-Path $build 'v3') --exe-name wwe2k14_v3.exe *>&1 | Out-File $log -Append
        if ($LASTEXITCODE) { Fail "wwe2k14_v3.exe failed (see $log)" }
        Release-BuildParallel
        Copy-Item (Join-Path $build 'v3\exe\wwe2k14_v3.exe') (Join-Path $build 'wwe2k14_v3.exe') -Force
        # Its own map, kept here and never zipped: a crash line's wwe2k14_v3.exe+0x... offset means nothing against wwe2k14.map.
        Copy-Item (Join-Path $build 'v3\exe\wwe2k14_v3.map') (Join-Path $build 'wwe2k14_v3.map') -Force
        if ($GuestProfdata) { $staleV3 = (Get-ProfileStaleCount $log) - $staleBase }   # the narrow build appends to the base build's log
    } elseif ($wide) {
        # the wide exe, built above beside the base one
        Copy-Item (Join-Path $buildV3 'wwe2k14.exe') (Join-Path $build 'wwe2k14_v3.exe') -Force
        # Its own map, kept here and never zipped: a crash line's wwe2k14_v3.exe+0x... offset means nothing against wwe2k14.map.
        Copy-Item (Join-Path $buildV3 'wwe2k14.map') (Join-Path $build 'wwe2k14_v3.map') -Force
    }
    if ($GuestProfdata) {  # review G: how much of the profile the compiler found out of date
        foreach ($pair in @(@('wwe2k14.exe', $staleBase), @('wwe2k14_v3.exe', $staleV3))) {
            "profile: $($pair[1]) translation unit(s) of $($pair[0]) report an out-of-date profile (limit $MaxStaleProfileTUs each)"
            if ($pair[1] -gt $MaxStaleProfileTUs) { Fail "the profile is stale for $($pair[1]) translation units of $($pair[0]) (> $MaxStaleProfileTUs): train again (tools\release\pgo_guest_train.txt)" }
        }
    }
    "build: $([int]((Get-Date) - $t0).TotalSeconds) s"
} finally { Exit-RunLock $lock }
$pin = pwsh -NoProfile -File "$R\tools\build.ps1" -CheckOnly -ExeDir $build
$pin | Select-Object -Last 1
if ($LASTEXITCODE) { Fail "SDK pin check failed:`n$($pin -join "`n")" }
if ($BuildOnly) { "make_release: BUILD ONLY PASS ($Version, commit $commit): out\release\build is at this commit (no collect, scan or zip: tools\release\follow.ps1)"; exit 0 }

# ---- 3. collect
$name = "wwe2k14-recomp-$Version"
$stage = Join-Path $R "out\release\stage\$name"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
$null = New-Item -ItemType Directory -Force -Path $stage
# published path -> source
$files = [ordered]@{
    'wwe2k14.exe'             = Join-Path $build 'wwe2k14.exe'
    'wwe2k14_launcher.exe'    = Join-Path $build 'wwe2k14_launcher.exe'
    'wwe2k14_assets.exe'      = Join-Path $build 'wwe2k14_assets.exe'
    'rexruntime.dll'          = Join-Path $build 'rexruntime.dll'
    'rexgpu-xenos.dll'        = Join-Path $build 'rexgpu-xenos.dll'
    'data\ids\characters.json'= Join-Path $R 'db\ids\characters.json'
    'data\ids\arenas.json'    = Join-Path $R 'db\ids\arenas.json'
    'README.md'               = Join-Path $R 'docs\release\README.md'
    'LICENSE'                 = Join-Path $R 'docs\release\LICENSE'
    'THIRD_PARTY_NOTICES.md'  = Join-Path $R 'docs\release\THIRD_PARTY_NOTICES.md'
    'CHANGELOG.md'            = Join-Path $R 'docs\release\CHANGELOG.md'
}
# Session 61 (Jarrod: the shader list may be shipped next to the exe): hashes, XOR masks and pipeline states only; the
# game rebuilds the shaders from the player's own files at boot (src\shader_list.h).
if (Test-Path -LiteralPath (Join-Path $R 'db\shaders\shader_list.txt')) {
    $files['shader_list.txt'] = Join-Path $R 'db\shaders\shader_list.txt'
}
# Session 77 (XDET_PLAN.md "P7 testers": every build, Jarrod's interview 2026-10-31 ~15:30): the launcher's
# Determinism check (ABOUT) plays this recording (controller inputs only: CLAUDE.md rule 1 exception) with this route.
$files['xdet\xdet_check.rec'] = Join-Path $R 'tools\xdet\refs\xdet_check.rec'
$files['xdet\check_route.txt'] = Join-Path $R 'tools\xdet\check_route.txt'
# S102 U4: the launcher's BENCHMARK button needs bench\ (3 routes without screenshot lines, nav\boot_to_menu.txt, states.toml) next to the exe. OFF until the button's
# first real run (-BenchButton, default off): without the files the launcher does not show the button.
if ($BenchButton) {
    $benchStage = Join-Path $R 'out\release\bench_stage'
    if (Test-Path $benchStage) { Remove-Item -Recurse -Force $benchStage }
    py -I (Join-Path $R 'tools\launcher\make_bench_dir.py') $benchStage
    if ($LASTEXITCODE -ne 0) { throw 'make_bench_dir.py failed' }
    foreach ($f in 'brock_entrance.txt', 'bryan_entrance.txt', 'match.txt', 'nav\boot_to_menu.txt', 'states.toml') { $files["bench\$f"] = Join-Path $benchStage "bench\$f" }
}
if ($LocalTest) {  # our route: the launcher's performance test
    $files['perf_test.txt'] = Join-Path $R 'tools\input_scripts\short\s41_perf_breakdown.txt'  # Session 41
    $files['PERFORMANCE_TEST.txt'] = Join-Path $R 'tools\native\PERFORMANCE_TEST.txt'  # the steps for the tester
}
$buildOutputs = @('wwe2k14.exe', 'wwe2k14_launcher.exe', 'wwe2k14_assets.exe', 'rexruntime.dll', 'rexgpu-xenos.dll')
# 2026-11-18: wwe2k14_v3.exe is required in the zip unless -NoV3Exe (checked again on the finished zip below, check_zip_contents.py).
if ($V3Exe) { $files['wwe2k14_v3.exe'] = Join-Path $build 'wwe2k14_v3.exe'; $buildOutputs += 'wwe2k14_v3.exe' }
# Third-party redistributables: published path -> source (copied unmodified; the scan compares them byte for byte).
$crt = Get-ChildItem 'C:\Program Files\Microsoft Visual Studio\2022\*\VC\Redist\MSVC\*\x64\Microsoft.VC143.CRT' -Directory |
    Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { Fail "no Visual C++ redist folder (Microsoft.VC143.CRT) found" }
$nv = Join-Path $R 'thirdparty\streamline\sdk\bin\x64'
$redist = [ordered]@{}
foreach ($d in 'msvcp140.dll', 'msvcp140_atomic_wait.dll', 'vcruntime140.dll', 'vcruntime140_1.dll') { $redist[$d] = Join-Path $crt.FullName $d }
foreach ($d in 'sl.interposer.dll', 'sl.common.dll', 'sl.dlss.dll', 'nvngx_dlss.dll', 'nvngx_dlss.license.txt') { $redist["nvidia\$d"] = Join-Path $nv $d }
$redist['nvidia\streamline.license.txt'] = Join-Path $R 'thirdparty\streamline\sdk\license.txt'
# Session 33: AMD FidelityFX (FSR 3; MIT), built from AMD's own SDK source by tools\fsr\build_ffx.ps1.
$redist['amd_fidelityfx_vk.dll'] = Join-Path $R 'thirdparty\FidelityFX-SDK\ffx-api\bin\amd_fidelityfx_vk.dll'
"redistributables: VC++ runtime from $($crt.FullName); NVIDIA from $nv"
foreach ($k in $redist.Keys) { $files[$k] = $redist[$k] }
foreach ($k in $files.Keys) {
    $src = $files[$k]
    if (-not (Test-Path -LiteralPath $src -PathType Leaf)) { Fail "missing $src" }
    $dst = Join-Path $stage $k
    $null = New-Item -ItemType Directory -Force -Path (Split-Path $dst -Parent)
    Copy-Item -LiteralPath $src $dst
}
# The version stamped into the docs.
foreach ($doc in 'README.md', 'CHANGELOG.md') {
    $p = Join-Path $stage $doc
    (Get-Content -Raw $p).Replace('{{VERSION}}', $Version).Replace('{{COMMIT}}', $commit) | Set-Content -NoNewline $p
}

# The full licence texts, from each library's own file (docs\release\third_party_licenses.txt: name | path[#head:N|#tail:N]).
$notices = Join-Path $stage 'THIRD_PARTY_NOTICES.md'
foreach ($line in Get-Content (Join-Path $R 'docs\release\third_party_licenses.txt')) {
    if ($line -match '^\s*(#|$)') { continue }
    $libName, $spec = ($line -split '\|', 2) | ForEach-Object { $_.Trim() }
    $path, $cut = $spec -split '#', 2
    $full = Join-Path $R $path
    if (-not (Test-Path -LiteralPath $full -PathType Leaf)) { Fail "licence file missing: $path ($libName)" }
    $text = Get-Content -LiteralPath $full
    if ($cut -match '^head:(\d+)$') { $text = $text | Select-Object -First ([int]$Matches[1]) }
    if ($cut -match '^tail:(\d+)$') { $text = $text | Select-Object -Last ([int]$Matches[1]) }
    Add-Content -LiteralPath $notices -Value "`n## $libName`n`nFrom ``$path``$(if ($cut) { " ($cut lines)" }):`n`n``````text"
    Add-Content -LiteralPath $notices -Value $text
    Add-Content -LiteralPath $notices -Value '```'
}

# ---- 4. the forbidden-content scan
$hits = Get-ForbiddenHits $stage $files $buildOutputs $build $redist
if ($hits.Count) { Fail "forbidden content:`n  $($hits -join "`n  ")" }

# ---- 5. zip
$outDir = Join-Path $R $(if ($LocalTest) { 'out\release\localtest' } else { 'out\release' })
$null = New-Item -ItemType Directory -Force -Path $outDir
$zip = Join-Path $outDir "$name.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path $stage -DestinationPath $zip -CompressionLevel Optimal
Add-Type -AssemblyName System.IO.Compression.FileSystem
$za = [System.IO.Compression.ZipFile]::OpenRead($zip)
try { $entries = @($za.Entries | ForEach-Object FullName) } finally { $za.Dispose() }
$allowedRedist = @($redist.Keys | ForEach-Object { "$name/$_".Replace('\', '/') })
foreach ($e in $entries) {
    $ext = [System.IO.Path]::GetExtension($e).ToLowerInvariant()
    $leaf = Split-Path $e -Leaf
    if ($allowedRedist -contains $e.Replace('\', '/')) { continue }  # checked byte for byte in the scan
    if ($badExt -contains $ext -or $leaf -match '^(nvngx_|sl\.)' -or (Test-DlcPath $e)) { Remove-Item -Force $zip; Fail "the zip holds $e" }
}
# S102 S0-6: the game exe's pdb never ships: a second, content-based check on the finished zip (a renamed pdb is caught too).
& py -I (Join-Path $R 'tools\release\check_zip_symbols.py') $zip
if ($LASTEXITCODE -ne 0) { Remove-Item -Force $zip; Fail "the zip holds a symbol file (check_zip_symbols.py)" }
$reqExes = @('wwe2k14.exe'); if ($V3Exe) { $reqExes += 'wwe2k14_v3.exe' }
& py -I (Join-Path $R 'tools\release\check_zip_contents.py') $zip --require @reqExes
if ($LASTEXITCODE -ne 0) { Remove-Item -Force $zip; Fail "the zip lacks a required exe (check_zip_contents.py)" }
$sha = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
"$sha  $name.zip" | Set-Content -LiteralPath "$zip.sha256"
if (-not $LocalTest) {  # the release's docs (a local test leaves them alone)
    foreach ($doc in 'README.md', 'LICENSE', 'THIRD_PARTY_NOTICES.md', 'CHANGELOG.md') { Copy-Item (Join-Path $stage $doc) (Join-Path $outDir $doc) -Force }
}
"zip: $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) MB, $($entries.Count) entries)"
"sha256: $sha"
"make_release: PASS ($Version, commit $commit)"
