# Build + install the ReXGlue SDK for Android arm64 (thirdparty\rexglue-sdk-src, whatever branch it is on) into
# out\android\sdk-install-arm64 (ANDROID_PLAN.md step 2.1). Holds the run lock. Log: logs\android\sdk_<Run>.log.
#   pwsh -File tools\android\build_sdk_android.ps1 -Run a01               incremental build + install
#   pwsh -File tools\android\build_sdk_android.ps1 -Run a01 -Reconfigure  re-run CMake first (first build, CMake edits)
# The PC SDK build (tools\build_sdk.ps1, out/build/win-amd64) is untouched; the install is never registered in the
# CMake user package registry, so the PC game build can never find it.
#   -SourceRoot <worktree>: build that SDK worktree (S93) in out/android/sdk-build-arm64-wt (or -BuildDir), installing to the shared prefix
#   -KeepGoing: ninja -k 0 (build every file it can; lists all failures in one pass while porting)
param([string]$Run = '', [switch]$Reconfigure, [int]$Jobs = 0, [switch]$KeepGoing, [string]$SourceRoot = '', [string]$BuildDir = '')
. "$PSScriptRoot\..\harness\required_param_guard.ps1"   # S112 RELEASEONE: never a prompt
Assert-RequiredParams $PSBoundParameters @('Run') 'pwsh -NoProfile -File tools\android\build_sdk_android.ps1 -Run NAME [-Reconfigure]'
. "$PSScriptRoot\env.ps1"
$ErrorActionPreference = 'Continue'
. "$ProjectRoot\tools\runlock.ps1"
. "$ProjectRoot\tools\harness\folderlock.ps1"
. "$PSScriptRoot\..\harness\thread_share.ps1"

$sdk   = "$ProjectRoot\thirdparty\rexglue-sdk-src"
$build = if ($BuildDir) { $BuildDir } elseif ($SourceRoot) { "$($AndroidDirs.SdkBuild)-wt" } else { $AndroidDirs.SdkBuild }
$inst  = $AndroidDirs.SdkInstall
[void][System.IO.Directory]::CreateDirectory("$ProjectRoot\logs\android")
$log = "$ProjectRoot\logs\android\sdk_$Run.log"

if ($SourceRoot) { $sdk = (Resolve-Path $SourceRoot).Path }  # S93: build a worktree (own build dir, shared install); the main checkout stays untouched
# S115 ANDROIDLEDGER: no branch guard. It refused every branch but 'android', which is merged into wwe2k14-local (its last commit 61ca96d9 is an ancestor)
# and named by no pin since; every caller passed -AllowBranch <the checkout's branch> to get past it. What an APK must match is the pin's COMMIT:
# build_apk.ps1 -Release and build_all.ps1 (tools\release\follow_lib.ps1 Test-AndroidSdkPinned) read it from the stamp written below.
$branch = "$(git -C $sdk branch --show-current)".Trim()
# S115 ANDROIDLEDGER: every compile is admitted at its own launch by the machine-wide ledger (kind cc.android_sdk: the NDK clang's peaks apart from the
# PC's; keys = the source paths under the SDK root), so ninja runs at the thread share. A folder configured before (or for another root) is reconfigured.
$admitLaunch = "py;-I;$("$ProjectRoot\tools\admit\admit_ledger.py".Replace('\', '/'));run;--root;$($sdk.Replace('\', '/'));--kind;cc.android_sdk;--"
if ((Test-Path "$build\CMakeCache.txt") -and -not (Select-String -LiteralPath "$build\CMakeCache.txt" -SimpleMatch -Pattern "=$admitLaunch" -Quiet)) { $Reconfigure = [switch]$true }

# Session 92: BUILD class (like fast_build): this writes only under out\android, so it shares the PC with untimed runs.
$lock = Enter-RunLock -Name "build_sdk_android.ps1 $Run" -Mode Build
# S110 BUILDLOCK (docs\research\s110\BUILDLOCK.md): the BUILD hold stays (the SDK source checkout is switched by EXCLUSIVE SDK work). The install folder's WRITER
# lock (tools\harness\folderlock.ps1): build_apk.ps1 (no run lock since S110) and build_game_android.ps1 read it.
try { $dirLock = Enter-FolderLocks -Write @($inst) -Name "build_sdk_android.ps1 $Run" }
catch { Exit-RunLock $lock; "build_sdk_android.ps1: REFUSED, nothing built: $($_.Exception.Message)"; exit 6 }
if ($Jobs -lt 1) {   # S115 ANDROIDLEDGER: the run lock's thread share; memory is admitted per compile at its launch (the launcher above, kind cc.android_sdk)
    $Jobs = Get-ThreadShareJobs -Lock $lock -Who "build_sdk_android.ps1 $Run" -Quiet
    if ("$env:WWE_BUILD_PARALLEL" -match '^\d+$' -and [int]$env:WWE_BUILD_PARALLEL -ge 1) { $Jobs = [Math]::Min($Jobs, [int]$env:WWE_BUILD_PARALLEL) }   # the manual override
    Write-Host "[share] build_sdk_android.ps1 ${Run}: $Jobs jobs (the run lock's thread share; each compile is admitted at its own launch by tools\admit\admit_ledger.py)"
}
try {
$t0 = Get-Date
"== SDK android build $Run, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), SDK $(git -C $sdk log --oneline -1)" | Out-File $log
if ($Reconfigure -or -not (Test-Path "$build\CMakeCache.txt")) {
    $flags = "-march=armv8.2-a"
    & $CMake -S $sdk -B $build -G Ninja "-DCMAKE_MAKE_PROGRAM=$Ninja" `
        "-DCMAKE_TOOLCHAIN_FILE=$NdkToolchainFile" -DANDROID_ABI=arm64-v8a "-DANDROID_PLATFORM=android-$MinApi" `
        -DANDROID_STL=c++_shared -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$inst" `
        "-DCMAKE_C_FLAGS=$flags" "-DCMAKE_CXX_FLAGS=$flags" `
        -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_ENABLE_FIDELITYFX=OFF -DREXGLUE_BUILD_TESTS=OFF `
        -DCMAKE_EXPORT_NO_PACKAGE_REGISTRY=ON -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF `
        "-DCMAKE_C_COMPILER_LAUNCHER=$admitLaunch" "-DCMAKE_CXX_COMPILER_LAUNCHER=$admitLaunch" *>&1 | Out-File $log -Append
    $code = $LASTEXITCODE
    if ($code -ne 0) {
        "configure failed (exit $code), log: $log"
        Get-Content $log | Select-String 'CMake Error|error' -Context 0, 3 | Select-Object -First 15 | ForEach-Object { $_.ToString() }
        exit $code
    }
}
$ninjaArgs = if ($KeepGoing) { @('--', '-k', '0') } else { @() }
# S115 RELEASEFOLLOW: the stamp goes before the build and is written again only after a successful install (below), so a failed or partial install never
# keeps a stamp naming the pin (build_all.ps1 -Release skips the SDK build on it: tools\release\follow_lib.ps1 Test-AndroidSdkPinned).
Remove-Item -LiteralPath "$inst\sdk_commit.txt" -ErrorAction SilentlyContinue
& $CMake --build $build --target install -j $Jobs @ninjaArgs *>&1 | Out-File $log -Append
$code = $LASTEXITCODE
"sdk android build exit: $code  elapsed: $([int]((Get-Date) - $t0).TotalSeconds)s  log: $log"
Get-Content $log | Select-String ': error|FAILED|error:|undefined symbol' | Select-Object -First $(if ($KeepGoing) { 80 } else { 30 }) |
    ForEach-Object { $_.Line.Substring(0, [Math]::Min(300, $_.Line.Length)) }
if ($code -ne 0) { exit $code }

foreach ($so in 'librexruntime.so', 'librexgpu-xenos.so') {
    $f = Get-ChildItem $inst -Recurse -Filter $so -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($f) { "{0}: {1:N1} MB  {2}" -f $so, ($f.Length / 1MB), $f.FullName } else { "${so}: not in the install folder" }
}
# Release lane 280: stamp which SDK commit this install was built from. build_apk.ps1 -Release refuses an install whose commit is not the
# PC pin's (tools\sdk_pins.json, last entry), so the APK and the PC exe never carry different SDK code. Written only after a successful install.
$sdkCommit = (git -C $sdk rev-parse HEAD).Trim()
$sdkDirty = @(git -C $sdk status --porcelain --untracked-files=no --ignore-submodules=all).Count
@("commit=$sdkCommit", "branch=$branch", "dirty_tracked_files=$sdkDirty", "built=$(Get-Date -Format 'yyyy-MM-dd HH:mm')", "run=$Run") | Set-Content "$inst\sdk_commit.txt"
"stamp: $inst\sdk_commit.txt  commit=$sdkCommit dirty=$sdkDirty"
} finally { Exit-FolderLocks $dirLock; Exit-RunLock $lock }
