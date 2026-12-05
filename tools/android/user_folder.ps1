# S112 APPFOLDER: the player's files on the phone (android\java\...\UserFolder.java: always the app's own folder; FilesProvider's ids) and
# the one-time copy of a 0.5.x shared folder (FolderMigration.java) run on the PC with tools\android\user_folder\UserFolderTest.java against
# host stubs of the few android.* members they use (tools\android\user_folder\stubs; never in the APK). Then, when the Android SDK is on
# this PC (env.ps1), the classes of the folder (UserFolder, FolderMigration, DocIds, DocTree, FilesProvider) compiled against android.jar
# (javac only). No Android device, no game. The APK's own javac is build_apk.ps1's.
#   pwsh -NoProfile -File tools\android\user_folder.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
. "$PSScriptRoot\env.ps1" -AllowMissing
$javac = if ($Jdk) { "$Jdk\bin\javac.exe" } else { 'javac' }
$javaexe = if ($Jdk) { "$Jdk\bin\java.exe" } else { 'java' }
$java = "$root\android\java\io\github\jarrodfeng\wwe2k14"
$obj = "$root\out\launcher_mobile\user_folder_classes"
if (Test-Path $obj) { Remove-Item $obj -Recurse -Force }
[void](New-Item -ItemType Directory -Force "$obj\host", "$obj\android")
$src = @(Get-ChildItem "$PSScriptRoot\user_folder" -Recurse -Filter *.java | ForEach-Object { $_.FullName })
$src += "$java\UserFolder.java", "$java\FolderMigration.java", "$java\DocIds.java"
& $javac -encoding UTF-8 -nowarn -d "$obj\host" @src
if ($LASTEXITCODE -ne 0) { "user_folder: javac failed"; exit 1 }
& $javaexe -cp "$obj\host" io.github.jarrodfeng.wwe2k14.UserFolderTest
if ($LASTEXITCODE -ne 0) { exit 1 }
if ($AndroidJar -and (Test-Path $AndroidJar)) {
    & $javac --release 11 -encoding UTF-8 -nowarn -classpath $AndroidJar -d "$obj\android" "$java\UserFolder.java" "$java\FolderMigration.java" `
        "$java\DocIds.java" "$java\DocTree.java" "$java\FilesProvider.java"
    if ($LASTEXITCODE -ne 0) { "user_folder: javac against $AndroidJar failed"; exit 1 }
    "user_folder: UserFolder, FolderMigration, DocIds, DocTree, FilesProvider compile against $AndroidJar"
} else {
    "user_folder: no android.jar on this PC: the android classes not compiled here (build_apk.ps1 compiles them)"
}
exit 0
exit $LASTEXITCODE
