# S113 ANDSTORE (review): the phone's move of the player's files (android\java\...\UserFolder.java: app folder <-> Download/WWE 2K14 or
# a picked folder) run on the PC with tools\android\user_folder\UserFolderTest.java against host stubs of the few android.* members it
# uses (tools\android\user_folder\stubs; never in the APK). No Android device, no game. The APK's own javac is build_apk.ps1's.
#   pwsh -NoProfile -File tools\android\user_folder.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
. "$PSScriptRoot\env.ps1" -AllowMissing
$javac = if ($Jdk) { "$Jdk\bin\javac.exe" } else { 'javac' }
$javaexe = if ($Jdk) { "$Jdk\bin\java.exe" } else { 'java' }
$obj = "$root\out\launcher_mobile\user_folder_classes"
if (Test-Path $obj) { Remove-Item $obj -Recurse -Force }
[void](New-Item -ItemType Directory -Force $obj)
$src = @(Get-ChildItem "$PSScriptRoot\user_folder" -Recurse -Filter *.java | ForEach-Object { $_.FullName })
$src += "$root\android\java\io\github\jarrodfeng\wwe2k14\UserFolder.java"
& $javac -encoding UTF-8 -nowarn -d $obj @src
if ($LASTEXITCODE -ne 0) { "user_folder: javac failed"; exit 1 }
& $javaexe -cp $obj io.github.jarrodfeng.wwe2k14.UserFolderTest
exit $LASTEXITCODE
