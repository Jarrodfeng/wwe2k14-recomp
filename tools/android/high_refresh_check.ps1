# S112 SCROLLFEEL: compiles our Java with SDL's Java (build_apk.ps1's javac step and flags: HighRefresh.java, the display-mode request,
# and its callers LauncherActivity / ViewerActivity / GameActivity), so a typo fails here and not in the next APK build. No device, no game.
#   pwsh -NoProfile -File tools\android\high_refresh_check.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
. "$PSScriptRoot\env.ps1" -AllowMissing
if (-not $Jdk -or -not (Test-Path $AndroidJar)) { "high_refresh_check: no JDK or android.jar ($AndroidJar): not checked"; exit 4 }
$obj = "$root\out\launcher_mobile\high_refresh_classes"
if (Test-Path $obj) { Remove-Item $obj -Recurse -Force }
[void](New-Item -ItemType Directory -Force $obj)
$sdl = "$root\thirdparty\rexglue-sdk-src\thirdparty\sdl3\android-project\app\src\main\java"
if (-not (Test-Path $sdl)) { $sdl = 'C:\Users\Jarrod\wwe2k14-recomp\thirdparty\rexglue-sdk-src\thirdparty\sdl3\android-project\app\src\main\java' }  # (a worktree has no thirdparty)
$sources = @(Get-ChildItem $sdl, "$root\android\java" -Recurse -Filter *.java | ForEach-Object FullName)
$sources | Set-Content "$obj\..\high_refresh_sources.txt" -Encoding ascii
& "$Jdk\bin\javac.exe" --release 11 -encoding UTF-8 -nowarn -classpath $AndroidJar -d $obj "@$obj\..\high_refresh_sources.txt"
if ($LASTEXITCODE -ne 0) { 'high_refresh_check: javac failed'; exit 1 }
"high_refresh_check: our Java and SDL's compile ($($sources.Count) files)"
exit 0
