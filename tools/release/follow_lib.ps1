# S115 RELEASEFOLLOW (docs\DECISIONS.md 2026-12-05 19:1x, Jarrod: "Merged main I think would almost always be what's ready for the release";
# "That simple shape sounds lean and structurally sound!"): the release build trees are kept and brought to main's tip by tools\release\follow.ps1,
# which release.ps1 runs first when a tree is stale (not in the background: DECISIONS 2026-12-06 21:2x), so a release recompiles only what changed. This file holds the pure parts both follow.ps1, release.ps1 and
# tools\android\build_all.ps1 read. Dot-sourcing it runs nothing and adds no variable: functions only.
#
#   Read-FollowState PATH                    out\release\follow.json -> object (or $null): one entry per tree (pc, android) = the commit it was last built at
#   Write-FollowTree PATH TREE COMMIT ...    records one tree after its build passed (the others are kept)
#   Get-FollowStale STATE HEAD TREES         the trees not built at HEAD, each with why (never followed / at another commit)
#   Get-FollowRecordWhy CODE MAIN NOW DIRTY  after a tree's build: '' = record it at MAIN; else why not (failed, the checkout moved or was edited meanwhile)
#   Test-FollowCodegenStale ROOT             the generated code is older than its inputs: the Android build then waits for the PC build, which re-runs
#                                            the codegen it compiles (side by side, both trees would run it into generated\default at once)
#   Test-AndroidSdkPinned ...                the Android SDK install is the pin's build (tools\sdk_pins.json, last entry): the SDK build can be skipped
# Selftest: tools\release\follow_selftest.ps1.

function Read-FollowState([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return $null }
    try { return (Get-Content -Raw -LiteralPath $Path | ConvertFrom-Json) } catch { return $null }   # an unreadable file = never followed (every tree stale)
}

function Write-FollowTree([string]$Path, [string]$Tree, [string]$Commit, [string]$Version = '', [string]$Log = '', [int]$Seconds = 0) {
    $state = [ordered]@{}
    $old = Read-FollowState $Path
    if ($old) { foreach ($p in $old.PSObject.Properties) { $state[$p.Name] = $p.Value } }
    $state[$Tree] = [ordered]@{ commit = $Commit; version = $Version; built = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss'); seconds = $Seconds; log = $Log }
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $Path))
    [IO.File]::WriteAllText($Path, ($state | ConvertTo-Json -Depth 4), (New-Object Text.UTF8Encoding $false))
}

function Get-FollowStale($State, [string]$Head, [string[]]$Trees) {
    $out = @()
    foreach ($t in $Trees) {
        $at = ''
        if ($State -and ($State.PSObject.Properties.Name -contains $t)) { $at = "$($State.$t.commit)" }
        if ($at -eq $Head) { continue }
        $why = if ($at) { "built at $($at.Substring(0, [Math]::Min(9, $at.Length))), main is $($Head.Substring(0, [Math]::Min(9, $Head.Length)))" } else { 'never followed' }
        $out += [pscustomobject]@{ Tree = $t; At = $at; Why = $why }
    }
    return $out   # (callers wrap it: @(Get-FollowStale ...))
}

# A tree is recorded at main's commit only when what it built IS that commit: its build passed, and after the build the checkout is still at it with no
# tracked change (a merge, a checkout or a hand edit during the build may have fed the compiler other files). -> '' (record) or why not.
function Get-FollowRecordWhy([int]$Code, [string]$Main, [string]$HeadNow, [int]$DirtyNow) {
    if ($Code -ne 0) { return "FAILED (exit $Code)" }
    if ($HeadNow -ne $Main) { return "the checkout moved to $($HeadNow.Substring(0, [Math]::Min(9, $HeadNow.Length))) during the build" }
    if ($DirtyNow -gt 0) { return "$DirtyNow uncommitted tracked change(s) appeared in the checkout during the build" }
    return ''
}

# The stamp is older than the manifest, a config\*.toml or the codegen tool by more than 5 s (the inputs tools\android\build_game_android.ps1 names; since
# S115 CREALBUILD that build re-runs a stale codegen itself, so this is an ORDER rule only: side by side, both trees would run it at once). -Inputs: the
# test's own files (default: the tree's).
function Test-FollowCodegenStale([string]$Root, [string]$Stamp = '', [string[]]$Inputs = @()) {
    if (-not $Stamp) { $Stamp = Join-Path $Root 'generated\default\codegen.build.stamp' }
    if (-not (Test-Path -LiteralPath $Stamp)) { return $true }
    if (-not $Inputs.Count) {
        $Inputs = @((Join-Path $Root 'wwe2k14_manifest.toml')) + @(Get-ChildItem (Join-Path $Root 'config\*.toml') -ErrorAction SilentlyContinue | ForEach-Object FullName) +
                  @((Join-Path $Root 'thirdparty\rexglue-sdk-vulkan\bin\rexglue.exe'), (Join-Path $Root 'thirdparty\rexglue-sdk-vulkan\bin\rexruntime.dll'))
    }
    $t = (Get-Item -LiteralPath $Stamp).LastWriteTime.AddSeconds(5)
    foreach ($i in $Inputs) { if ((Test-Path -LiteralPath $i) -and (Get-Item -LiteralPath $i).LastWriteTime -gt $t) { return $true } }
    return $false
}

# The rule, pure. $Stamp: the install's sdk_commit.txt as a hashtable (or $null); $Pin: the last pin entry (sdk_commit, id); $SdkHead / $SdkDirty: the SDK
# checkout's commit and its tracked changes (release_android.ps1 Get-ReleaseSdkDirty: a submodule symlink checked out as a copy is not one); $LibsPresent:
# both shared libraries are in the install; $LibsAfterStamp: a library was written after the stamp (build_sdk_android.ps1 writes the stamp after its install,
# so only an install outside it, e.g. a hand `cmake --build ... --target install`, makes a library newer than its stamp). -> @{ Ok; Why }
function Test-AndroidSdkPinnedPure($Stamp, $Pin, [string]$SdkHead, [string[]]$SdkDirty, [bool]$LibsPresent, [bool]$LibsAfterStamp = $false) {
    if (-not $Pin -or -not "$($Pin.sdk_commit)") { return [pscustomobject]@{ Ok = $false; Why = 'no SDK pin (tools\sdk_pins.json)' } }
    $pc = "$($Pin.sdk_commit)"
    if (-not $Stamp) { return [pscustomobject]@{ Ok = $false; Why = 'the Android SDK install has no sdk_commit.txt' } }
    if ("$($Stamp['commit'])" -ne $pc) { return [pscustomobject]@{ Ok = $false; Why = "the install was built from $("$($Stamp['commit'])".Substring(0, [Math]::Min(9, "$($Stamp['commit'])".Length))), the pin $($Pin.id) is $($pc.Substring(0, 9))" } }
    if ("$($Stamp['dirty_tracked_files'])" -ne '0') { return [pscustomobject]@{ Ok = $false; Why = "the install was built with $($Stamp['dirty_tracked_files']) uncommitted SDK edit(s)" } }
    if ($SdkHead -ne $pc) { return [pscustomobject]@{ Ok = $false; Why = "the SDK checkout is at $($SdkHead.Substring(0, [Math]::Min(9, $SdkHead.Length))), the pin is $($pc.Substring(0, 9))" } }
    if (@($SdkDirty).Count) { return [pscustomobject]@{ Ok = $false; Why = "the SDK checkout has $(@($SdkDirty).Count) tracked change(s)" } }
    if (-not $LibsPresent) { return [pscustomobject]@{ Ok = $false; Why = 'the install lacks librexruntime.so / librexgpu-xenos.so' } }
    if ($LibsAfterStamp) { return [pscustomobject]@{ Ok = $false; Why = 'a library in the install is newer than its sdk_commit.txt (installed outside build_sdk_android.ps1: the stamp does not describe it)' } }
    return [pscustomobject]@{ Ok = $true; Why = "the install is pin $($Pin.id) ($($pc.Substring(0, 9))), built clean, and the SDK checkout is at it with no tracked change" }
}

# Reads the files and asks the rule. Needs release_android.ps1 (Get-ReleaseSdkDirty); dot-sourced here when missing.
function Test-AndroidSdkPinned([string]$InstallDir, [string]$SdkDir, [string]$PinFile) {
    if (-not (Get-Command Get-ReleaseSdkDirty -ErrorAction SilentlyContinue)) { . (Join-Path $PSScriptRoot 'release_android.ps1') }
    $pin = $null
    try { $pin = @((Get-Content -Raw -LiteralPath $PinFile | ConvertFrom-Json).pins)[-1] } catch { }
    $stamp = $null
    $sf = Join-Path $InstallDir 'sdk_commit.txt'
    if (Test-Path -LiteralPath $sf) { $stamp = @{}; Get-Content -LiteralPath $sf | ForEach-Object { if ($_ -match '^(\w+)=(.*)$') { $stamp[$Matches[1]] = $Matches[2].Trim() } } }
    $head = "$(& git -C $SdkDir rev-parse HEAD 2>$null)".Trim()
    $dirty = @(Get-ReleaseSdkDirty $SdkDir)
    $soFiles = @('lib\librexruntime.so', 'lib\librexgpu-xenos.so') | ForEach-Object { Join-Path $InstallDir $_ }
    $libs = @($soFiles | Where-Object { Test-Path -LiteralPath $_ }).Count -eq $soFiles.Count
    $after = $false
    if ($libs -and (Test-Path -LiteralPath $sf)) {   # 2 s slack: the stamp is written right after the install
        $st = (Get-Item -LiteralPath $sf).LastWriteTime.AddSeconds(2)
        $after = @($soFiles | Where-Object { (Get-Item -LiteralPath $_).LastWriteTime -gt $st }).Count -gt 0
    }
    return Test-AndroidSdkPinnedPure $stamp $pin $head $dirty $libs $after
}
