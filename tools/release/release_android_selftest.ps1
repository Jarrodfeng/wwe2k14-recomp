# Selftest of tools\release\release_android.ps1's notes (S112 RELEASEONE): the "### Android" part of a CHANGELOG section and the pre-release body
# rendered from docs\release\android_notes_template.md in the shape of android-v0.5.1's body. No build, no gh, no lock.
#   pwsh -NoProfile -File tools\release\release_android_selftest.ps1      -> exit 0 only when every row is PASS
# The SDK checkout's tracked changes (Get-ReleaseSdkDirty, S112 RELEASEONE review, Jarrod's decision B) on a scratch git repo under %TEMP% (git only).
# -Plant flag: the submodule content is not filtered (--ignore-submodules=dirty dropped): the libmspack-shaped row must FAIL (exit 1).
# -Plant inner: every change inside a submodule is accepted (no symlink check): the real-edit-inside-a-submodule row must FAIL (exit 1).
param([ValidateSet('', 'flag', 'inner')][string]$Plant = '')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
. (Join-Path $PSScriptRoot 'release_android.ps1')
if ($Plant) {
    $src = Get-Content -Raw (Join-Path $PSScriptRoot 'release_android.ps1')
    $src = if ($Plant -eq 'flag') { $src.Replace(' --ignore-submodules=dirty', '') } else { $src.Replace('if ($same) { continue }', 'continue') }
    . ([scriptblock]::Create($src))
}
$fails = 0
function T([string]$name, [bool]$ok, [string]$got = '') { if ($ok) { "PASS $name" } else { "FAIL $name$(if ($got) { ": $got" })"; $script:fails++ } }
$changelog = Get-Content -Raw (Join-Path $root 'docs\release\CHANGELOG.md')
$sec = [regex]::Match($changelog, '(?ms)^## v0\.5\.2[ \t]*\r?\n(.*?)(?=^## |\z)').Groups[1].Value.Trim()
$part = Get-ReleaseAndroidPart $sec
$bullets = @([regex]::Matches($part, '(?m)^- \*\*')).Count
T 'v0.5.2: the ### Android part has its 3 entries' ($bullets -eq 3) "$bullets"
T 'v0.5.2: the part starts at its first entry (the Mali black screen)' ($part.StartsWith('- **Black screen from boot on Mali phones')) $part.Substring(0, [Math]::Min(60, $part.Length))
T 'v0.5.2: the part stops before the next ### heading' (-not ($part -match '(?m)^### |Building tron previews'))
$sec2 = "intro`n`n### Fixed`n`n- **a**`n`n### Android`n`n- **phone one**`n  more`n"
T 'a ### Android part at the end of a section' ((Get-ReleaseAndroidPart $sec2) -eq "- **phone one**`n  more")
T 'no ### Android part: empty (preflight refuses)' ((Get-ReleaseAndroidPart "### Fixed`n`n- **a**") -eq '')
$plan = [pscustomobject]@{ Template = (Join-Path $root 'docs\release\android_notes_template.md'); Version = 'v0.5.2'; Number = '0.5.2'; Part = $part
                           Repo = 'Jarrodfeng/wwe2k14-recomp'; Previous = 'android-v0.5.1' }
$notes = New-ReleaseAndroidNotes $plan
T 'notes: no placeholder left' (-not ($notes -match '\{\{'))
T 'notes: the pre-release lead line' ($notes.StartsWith('Pre-release. Same app and signing key as before'))
# (\r?: the template is CRLF in a Windows checkout, core.autocrlf; .NET's multiline $ stops only before \n, so a bare $ failed on every checkout)
T 'notes: the heading in android-v0.5.1''s shape' ($notes -match "(?m)^## What's new in 0\.5\.2 on the phone\r?$")
T 'notes: the Android entries' ($notes.Contains('- **Black screen from boot on Mali phones'))
T 'notes: the PC release link' ($notes.Contains('https://github.com/Jarrodfeng/wwe2k14-recomp/releases/tag/v0.5.2'))
T 'notes: the previous phone release link' ($notes.Contains('Everything from android-v0.5.1 is included: https://github.com/Jarrodfeng/wwe2k14-recomp/releases/tag/android-v0.5.1'))
# The SDK checkout's tracked changes. A submodule (sub) with lib\real.c and mirror\real.c, a symlink to ../lib/real.c, written as a COPY of its target the way
# thirdparty\libmspack's cabextract\mspack is on this PC (core.symlinks=false: 15 files, each byte-equal to its target).
$tmp = Join-Path ([IO.Path]::GetTempPath()) "release_android_selftest_$PID"
function G { & git -c user.name=selftest -c user.email=selftest@localhost -c core.symlinks=false -c protocol.file.allow=always -c core.autocrlf=false @args *> $null }
try {
    $sub = Join-Path $tmp 'sub'; $sdk = Join-Path $tmp 'sdk'
    [void][IO.Directory]::CreateDirectory((Join-Path $sub 'lib')); [void][IO.Directory]::CreateDirectory($sdk)
    G init -q $sub
    [IO.File]::WriteAllText((Join-Path $sub 'lib\real.c'), "int real;`n")
    G -C $sub add lib/real.c
    [IO.File]::WriteAllText((Join-Path $tmp 'link.txt'), '../lib/real.c')   # a symlink blob holds its target, no newline
    $blob = "$(& git -C $sub hash-object -w (Join-Path $tmp 'link.txt'))".Trim()
    G -C $sub update-index --add --cacheinfo "120000,$blob,mirror/real.c"
    G -C $sub commit -q -m one
    [IO.File]::WriteAllText((Join-Path $sub 'lib\other.c'), "int other;`n")
    G -C $sub add lib/other.c
    G -C $sub commit -q -m two
    G init -q $sdk
    [IO.File]::WriteAllText((Join-Path $sdk 'ours.c'), "int ours;`n")
    G -C $sdk add ours.c
    G -C $sdk submodule add -q $sub thirdparty/sub
    G -C $sdk commit -q -m base
    $sm = Join-Path $sdk 'thirdparty\sub'
    T 'sdk: a clean checkout: nothing' (@(Get-ReleaseSdkDirty $sdk).Count -eq 0) (@(Get-ReleaseSdkDirty $sdk) -join ' | ')
    Copy-Item -LiteralPath (Join-Path $sm 'lib\real.c') -Destination (Join-Path $sm 'mirror\real.c') -Force
    $raw = @(& git -C $sdk status --porcelain --untracked-files=no)
    T 'sdk: the scratch submodule shows dirty to plain git status, as libmspack does' ($raw.Count -eq 1) ($raw -join ' | ')
    T 'sdk: a submodule symlink written as a copy of its target (libmspack): not refused' (@(Get-ReleaseSdkDirty $sdk).Count -eq 0) (@(Get-ReleaseSdkDirty $sdk) -join ' | ')
    [IO.File]::WriteAllText((Join-Path $sm 'lib\real.c'), "int real; int patched;`n")
    $d = @(Get-ReleaseSdkDirty $sdk)
    T 'sdk: a real edit inside a submodule: refused, named' (($d.Count -ge 1) -and (($d -join ' ') -match 'thirdparty/sub/lib/real\.c')) ($d -join ' | ')
    G -C $sm checkout -q -- lib/real.c
    Copy-Item -LiteralPath (Join-Path $sm 'lib\real.c') -Destination (Join-Path $sm 'mirror\real.c') -Force
    G -C $sm checkout -q HEAD~1
    $d = @(Get-ReleaseSdkDirty $sdk)
    T 'sdk: the submodule at another commit: refused' ($d.Count -ge 1) ($d -join ' | ')
    G -C $sm checkout -q -
    [IO.File]::WriteAllText((Join-Path $sdk 'ours.c'), "int ours; int edited;`n")
    $d = @(Get-ReleaseSdkDirty $sdk)
    T 'sdk: a tracked edit of ours: refused' ((($d -join ' ') -match 'ours\.c') -and -not (($d -join ' ') -match 'thirdparty/sub')) ($d -join ' | ')
} catch { T 'sdk: the rows ran without an error' $false "$($_.Exception.Message)" }
finally { Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue }
"release_android_selftest: $(if ($fails) { "$fails FAIL" } else { 'all PASS' })$(if ($Plant) { " (planted: $Plant)" })"
exit $(if ($fails) { 1 } else { 0 })
