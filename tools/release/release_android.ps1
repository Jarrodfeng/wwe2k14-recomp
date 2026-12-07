# The phone half of a release, run by tools\release\release.ps1 (S112 RELEASEONE; docs\DECISIONS.md 2026-12-04 22:2x, Jarrod: "For the release we
# should make sure it gets all it needs"; after the v0.5.2 APK command slip: "Welp, not good at all"). One command, one ask: release.ps1 builds,
# checks and publishes the APK too, so no release depends on the main session typing build_all / check_apk / gh by hand.
#   preflight  Get-ReleaseAndroidPlan: android\VERSION is "android-<Version>"; the CHANGELOG section has a "### Android" part (the notes); the SDK
#              checkout (thirdparty\rexglue-sdk-src) is on the pin's branch at the pin's commit (tools\sdk_pins.json, last entry) with no tracked
#              edits (Get-ReleaseSdkDirty: a submodule symlink checked out as a copy of its target is not one); docs\release\android_notes_template.md
#              is there; GitHub has no android-<Version> release yet (-Publish); the previous
#              android-v* release (the notes link it). Every problem is a refusal before any build.
#   build      Invoke-ReleaseAndroidBuild: under an EXCLUSIVE run lock (the release gets the whole PC; its children re-enter it, so each build runs ninja at
#              all the threads, tools\harness\thread_share.ps1 Get-ThreadShareJobs, and each compile waits for its memory at its own launch:
#              tools\admit\admit_ledger.py run, S115 ANDROIDLEDGER)
#                pwsh -NoProfile -NonInteractive -File tools\android\build_all.ps1 -Run rel_<Version> -Release
#              then, outside the lock, check_apk.py <apk> --build-tools <newest> --release --stream-free. The branch is READ from the SDK checkout and
#              checked against the pin, never typed. A build of this commit whose APK hash is in out\release\last_build.json is reused (checked again).
#   notes      New-ReleaseAndroidNotes: the template with the "### Android" part, the PC release's link and the previous phone release's link
#              (the shape of android-v0.5.1's body).
#   publish    Publish-ReleaseAndroid: gh release create android-<Version> <apk> --prerelease, after the PC release; GitHub's digest = our SHA-256.
# Functions only: dot-sourcing this file runs nothing. Invoke-ReleaseAndroidBuild needs tools\runlock.ps1 dot-sourced by the caller.

function Get-ReleaseAndroidPart([string]$WhatsNew) {
    $m = [regex]::Match($WhatsNew, '(?ms)^### Android[ \t]*\r?\n(.*?)(?=^### |^## |\z)')
    if ($m.Success) { return $m.Groups[1].Value.Trim() }
    return ''
}

# The SDK checkout's uncommitted tracked changes, one line each (S112 RELEASEONE review, Jarrod's decision B). Refused: an edit of ours, a submodule at
# another commit than the recorded one, and a real edit inside a submodule. NOT refused: a submodule symlink that Windows checked out as a copy of its
# target (core.symlinks=false; thirdparty\libmspack's cabextract\mspack is 15 such files, each byte-equal to the libmspack\mspack file it links to, and
# the SDK compiles lzxd.c from there): the bytes are the pinned commit's. Plain git status calls that submodule modified.
function Get-ReleaseSdkDirty([string]$Sdk) {
    $out = [System.Collections.Generic.List[string]]::new()
    $plain = @(& git -C $Sdk status --porcelain --untracked-files=no 2>$null | Where-Object { "$_".Trim() })
    $ours = @(& git -C $Sdk status --porcelain --untracked-files=no --ignore-submodules=dirty 2>$null | Where-Object { "$_".Trim() })
    foreach ($l in $ours) { $out.Add("$l") }
    foreach ($l in @($plain | Where-Object { $ours -notcontains $_ })) {   # a submodule at its recorded commit whose own files changed
        $p = "$l".Substring(3).Trim('"')
        $dir = Join-Path $Sdk $p
        foreach ($f in @(& git -C $dir diff HEAD --name-only 2>$null | Where-Object { "$_".Trim() })) {
            $same = $false
            $tree = "$(& git -C $dir ls-tree HEAD -- $f 2>$null)"
            if ($tree -match '^120000 blob ([0-9a-f]+)\t') {
                $file = Join-Path $dir $f
                $target = Join-Path (Split-Path $file -Parent) "$(& git -C $dir cat-file blob $Matches[1] 2>$null)".Trim()
                $same = (Test-Path -LiteralPath $file -PathType Leaf) -and (Test-Path -LiteralPath $target -PathType Leaf) -and
                        ((Get-FileHash -LiteralPath $file).Hash -eq (Get-FileHash -LiteralPath $target).Hash)
            }
            if ($same) { continue }
            $out.Add(" M $p/$f (inside the submodule $p)")
        }
    }
    return @($out)
}

function Get-ReleaseAndroidPlan {
    param([string]$R, [string]$Version, [string]$WhatsNew, [string]$Repo, [string]$Gh, [switch]$Publish, [string]$Template)
    $problems = [System.Collections.Generic.List[string]]::new()
    $notes = [System.Collections.Generic.List[string]]::new()
    $tag = "android-$Version"
    $verFile = Join-Path $R 'android\VERSION'
    $androidVersion = if (Test-Path -LiteralPath $verFile) { "$(Get-Content -LiteralPath $verFile -TotalCount 1)".Trim() } else { '' }
    if ($androidVersion -ne $tag) {
        $problems.Add("android\VERSION says '$androidVersion', this release's phone build is '$tag' (tools\release\bump_version.ps1 -Version $Version -Apply, commit; or -NoAndroid for a PC-only release)")
    }
    $part = Get-ReleaseAndroidPart $WhatsNew
    if (-not $part) { $problems.Add("the '## $Version' section of docs\release\CHANGELOG.md has no '### Android' part (the phone release's notes; -NoAndroid for a PC-only release)") }
    if (-not (Test-Path -LiteralPath $Template)) { $problems.Add("missing $Template") }
    # The SDK checkout: branch and commit must be the pin's.
    $sdk = Join-Path $R 'thirdparty\rexglue-sdk-src'
    $branch = "$(& git -C $sdk branch --show-current 2>$null)".Trim()
    $commit = "$(& git -C $sdk rev-parse HEAD 2>$null)".Trim()
    $dirty = @(Get-ReleaseSdkDirty $sdk)
    $pin = $null
    try { $pin = @((Get-Content -Raw (Join-Path $R 'tools\sdk_pins.json') | ConvertFrom-Json).pins)[-1] } catch { }
    if (-not $pin) { $problems.Add('tools\sdk_pins.json has no pin') }
    if (-not $commit) { $problems.Add("$sdk is not a git checkout") }
    elseif (-not $branch) { $problems.Add("the SDK checkout $sdk is on no branch (detached at $($commit.Substring(0, 9))): check out the pin's branch$(if ($pin) { " $($pin.sdk_branch)" })") }
    if ($pin -and $commit -and $commit -ne $pin.sdk_commit) { $problems.Add("the SDK checkout is at $($commit.Substring(0, 9)), the pin $($pin.id) is $("$($pin.sdk_commit)".Substring(0, 9)): the APK would not match the PC build") }
    if ($pin -and $branch -and $pin.sdk_branch -and $branch -ne $pin.sdk_branch) { $problems.Add("the SDK checkout is on '$branch', the pin $($pin.id) names '$($pin.sdk_branch)'") }
    if ($dirty.Count) { $problems.Add("the SDK checkout has $($dirty.Count) uncommitted tracked change(s), so the APK would not be the pin's code: $(($dirty | Select-Object -First 3 | ForEach-Object { "$_".Trim() }) -join '; ')") }
    # GitHub (reads only)
    & $Gh release view $tag --repo $Repo *> $null
    if ($LASTEXITCODE -eq 0) {
        if ($Publish) { $problems.Add("GitHub already has a release $tag") } else { $notes.Add("GitHub already has $tag (fine for a prepare run; -Publish would refuse)") }
    }
    $prev = @(& $Gh release list --repo $Repo --limit 60 --json tagName --jq '.[].tagName' 2>$null | Where-Object { "$_" -match '^android-v\d' -and "$_" -ne $tag }) | Select-Object -First 1
    if (-not $prev) { $problems.Add("no earlier android-v* release on GitHub (the notes link the previous phone release)") }
    $run = "rel_$Version"
    [pscustomobject]@{
        Tag = $tag; Version = $Version; Number = $Version.TrimStart('v'); AndroidVersion = $androidVersion; Part = $part; Template = $Template
        SdkDir = $sdk; SdkBranch = $branch; SdkCommit = $commit; PinId = $(if ($pin) { $pin.id } else { '' }); Previous = "$prev"; Run = $run; R = $R; Repo = $Repo
        BuildArgs = @('-NoProfile', '-NonInteractive', '-File', (Join-Path $R 'tools\android\build_all.ps1'), '-Run', $run, '-Release')   # S115 ANDROIDLEDGER: no -AllowBranch
        Apk = Join-Path $R "out\android\apk\wwe2k14-$tag.apk"
        Problems = @($problems); Notes = @($notes)
    }
}

function Show-ReleaseAndroidPlan($Plan, [string]$NotesFile, [switch]$Publish) {
    $c = if ($Plan.SdkCommit) { $Plan.SdkCommit.Substring(0, 9) } else { '?' }
    "  android: $($Plan.Tag) (pre-release), android\VERSION '$($Plan.AndroidVersion)'"
    "  android: SDK checkout $($Plan.SdkDir): branch '$($Plan.SdkBranch)' at $c (pin $($Plan.PinId))"
    "  android: build, under an exclusive run lock (each build: all the threads, as far as the compile queue admits for memory): pwsh $($Plan.BuildArgs -join ' ')"
    "  android: check: py -I $($Plan.R)\tools\android\check_apk.py $($Plan.Apk) --build-tools <newest build-tools> --release --stream-free"
    $n = @([regex]::Matches("$($Plan.Part)", '(?m)^- ')).Count
    "  android: notes: $NotesFile from $($Plan.Template) ('### Android': $n entries; links $($Plan.Version) and $(if ($Plan.Previous) { $Plan.Previous } else { '?' }))"
    "  android: publish$(if (-not $Publish) { ' (with -Publish)' }), after the PC release: gh release create $($Plan.Tag) $($Plan.Apk) --repo $($Plan.Repo) --target main --title $($Plan.Tag) --notes-file $NotesFile --prerelease; GitHub's digest checked"
}

function Set-ReleaseStateProp($State, [string]$Name, $Value) {
    if ($State.PSObject.Properties.Name -contains $Name) { $State.$Name = $Value } else { $State | Add-Member -NotePropertyName $Name -NotePropertyValue $Value }
}

# -> @{ Ok; Why; Sha; Reused; Lines }. The build's whole output goes to $Log.
function Invoke-ReleaseAndroidBuild($Plan, $State, [string]$Head, [string]$Log) {
    $lines = [System.Collections.Generic.List[string]]::new()
    $reused = $false
    if ($State -and "$($State.android_commit)" -eq $Head -and (Test-Path -LiteralPath $Plan.Apk) -and
        "$($State.android_sha)" -eq (Get-FileHash -Algorithm SHA256 -LiteralPath $Plan.Apk).Hash) {
        $reused = $true
        $lines.Add("reusing the APK built for $($Head.Substring(0, 7)): $($Plan.Apk)")
    } else {
        $lock = Enter-RunLock -Name "release $($Plan.Version) android"
        try {
            & pwsh @($Plan.BuildArgs) *> $Log
            $code = $LASTEXITCODE
        } finally { Exit-RunLock $lock }
        Get-Content -LiteralPath $Log | Where-Object { "$_" -match '^(\[share\]|apk:|release pin check|libmain\.so:|game android build exit|sdk build exit|check_apk:|build_\w+\.ps1:)' } | ForEach-Object { $lines.Add("$_") }
        if ($code) { return @{ Ok = $false; Why = "build_all.ps1 exit $code (see $Log)"; Lines = @($lines) } }
    }
    if (-not (Test-Path -LiteralPath $Plan.Apk)) { return @{ Ok = $false; Why = "no APK at $($Plan.Apk) (see $Log)"; Lines = @($lines) } }
    . (Join-Path $Plan.R 'tools\android\env.ps1') *> $null
    $ErrorActionPreference = 'Continue'
    $chk = @(& py -I (Join-Path $Plan.R 'tools\android\check_apk.py') $Plan.Apk --build-tools $BuildTools --release --stream-free 2>&1 | ForEach-Object { "$_" })
    $chkCode = $LASTEXITCODE
    $chk | ForEach-Object { $lines.Add($_) }
    if ($chkCode) { return @{ Ok = $false; Why = "check_apk.py --release failed (exit $chkCode)"; Lines = @($lines) } }
    $sha = (Get-FileHash -Algorithm SHA256 -LiteralPath $Plan.Apk).Hash
    return @{ Ok = $true; Why = ''; Sha = $sha; Reused = $reused; Lines = @($lines) }
}

function New-ReleaseAndroidNotes($Plan) {
    $t = (Get-Content -Raw -LiteralPath $Plan.Template).Replace('{{VERSION}}', $Plan.Version).Replace('{{NUMBER}}', $Plan.Number).
         Replace('{{ANDROID}}', $Plan.Part).Replace('{{REPO}}', $Plan.Repo).Replace('{{PREVIOUS}}', $Plan.Previous)
    if ($t -match '\{\{') { throw "the Android notes template has a placeholder left: $($Plan.Template)" }
    return $t
}

# -> @{ Ok; Why }
function Publish-ReleaseAndroid($Plan, [string]$NotesFile, [string]$Sha, [string]$Gh) {
    & $Gh release create $Plan.Tag $Plan.Apk --repo $Plan.Repo --target main --title $Plan.Tag --notes-file $NotesFile --prerelease
    if ($LASTEXITCODE) {
        return @{ Ok = $false; Why = "gh release create $($Plan.Tag) failed (the PC release is out). By hand: gh release create $($Plan.Tag) $($Plan.Apk) --repo $($Plan.Repo) --target main --title $($Plan.Tag) --notes-file $NotesFile --prerelease" }
    }
    $leaf = Split-Path -Leaf $Plan.Apk
    # S112 v0.5.2.1: the jq filter was built inside "$(...)" with nested `" quotes, and gh got it split in two ("accepts at most 1 arg(s), received 2"):
    # the digest read came back empty and the check failed on a correct upload. The filter is one plain string now, as release.ps1's own PC check does it.
    $jq = '.assets[] | select(.name == "' + $leaf + '") | .digest'
    $digest = ((& $Gh release view "$($Plan.Tag)" --repo "$($Plan.Repo)" --json assets --jq $jq) | Out-String).Trim()
    if ($digest -ne "sha256:$($Sha.ToLower())") { return @{ Ok = $false; Why = "GitHub's digest '$digest' of $leaf is not our SHA-256 $Sha" } }
    return @{ Ok = $true; Why = '' }
}
