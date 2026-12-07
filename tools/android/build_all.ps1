# The whole Android chain in one go: SDK (incremental) -> game library -> launcher -> APK [-> install]. Stops at the first failure.
#   pwsh -File tools\android\build_all.ps1 -Run b01 [-Install]
#   -Run left out (S112 RELEASEONE: never a prompt): b<yyyyMMdd_HHmm>, the logs then carry the time.
# The game's precompiled headers are thrown away when the SDK install changed headers (CMake does not track the
# installed SDK's headers: a stale PCH fails with "has been modified since the precompiled header was built").
param([string]$Run = '', [switch]$Install, [switch]$Release)  # S115 ANDROIDLEDGER: -AllowBranch is gone (build_sdk_android.ps1 builds whatever branch the SDK checkout is on)
. "$PSScriptRoot\env.ps1"
if (-not $Run.Trim()) { $Run = 'b' + (Get-Date -Format 'yyyyMMdd_HHmm'); "build_all.ps1: -Run $Run" }
$inc = "$($AndroidDirs.SdkInstall)\include"
$before = if (Test-Path $inc) { (Get-ChildItem $inc -Recurse -File | Measure-Object LastWriteTime -Maximum).Maximum } else { $null }
# S115 RELEASEFOLLOW / ANDROIDLEDGER: the SDK build is skipped when the install is the pin's (its stamp names the pin's commit, the SDK checkout is at that
# commit with no tracked edits, both libraries present and not newer than the stamp: tools\release\follow_lib.ps1 Test-AndroidSdkPinned), for a dev build
# as for a release: a rebuild would compile the same commit into the same install. A checkout on another commit, or with edits, builds as before.
. "$PSScriptRoot\..\release\follow_lib.ps1"
$sdkSkip = Test-AndroidSdkPinned $AndroidDirs.SdkInstall "$ProjectRoot\thirdparty\rexglue-sdk-src" "$ProjectRoot\tools\sdk_pins.json"
if ($sdkSkip.Ok) { "build_all.ps1: SDK build skipped: $($sdkSkip.Why)" }
else {
    "build_all.ps1: SDK build runs: $($sdkSkip.Why)"
    pwsh -NoProfile -File "$PSScriptRoot\build_sdk_android.ps1" -Run "$Run-sdk"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
$after = (Get-ChildItem $inc -Recurse -File | Measure-Object LastWriteTime -Maximum).Maximum
if ($before -ne $after) {
    Get-ChildItem "$($AndroidDirs.Game)\CMakeFiles" -Recurse -Filter 'cmake_pch.hxx.pch' -ErrorAction SilentlyContinue | Remove-Item
    "SDK headers changed: the game's precompiled headers will be rebuilt"
}
# S115 STREAMDEL: one game build (the stream-free one); -StreamFree / -Stream are gone.
$relArgs = @(); if ($Release) { $relArgs += '-Release' }   # S105 ADEV: only the game library takes -Release (WWE2K14_RELEASE=ON); the launcher build has no such flag
pwsh -NoProfile -File "$PSScriptRoot\build_game_android.ps1" -Run "$Run-game" @relArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
pwsh -NoProfile -File "$PSScriptRoot\build_launcher.ps1" -Target android  # Session 71: the launcher (liblauncher.so)
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$apkArgs = @()
if ($Install) { $apkArgs += '-Install' }
if ($Release) { $apkArgs += '-Release' }  # lane 280: no debuggable flag + the SDK-pin check; a dev build (no -Release) is unchanged
pwsh -NoProfile -File "$PSScriptRoot\build_apk.ps1" @apkArgs
exit $LASTEXITCODE
