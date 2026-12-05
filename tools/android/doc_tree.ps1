# S112 FOLDERPICK: the player's files folder through Android's folder picker (android\java\...\DocIds.java, DocTree.java). On the PC:
#   1. DocIds.java's rules against tools\android\doc_tree\DocIdsTest.java (plain Java: DocIds uses no android.*);
#   2. DocIds.java + DocTree.java compiled against the platform's android.jar (javac only: no dex, no APK, no device), when the Android
#      SDK is on this PC (env.ps1); skipped with a line otherwise.
#   pwsh -NoProfile -File tools\android\doc_tree.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
. "$PSScriptRoot\env.ps1" -AllowMissing
$javac = if ($Jdk) { "$Jdk\bin\javac.exe" } else { 'javac' }
$javaexe = if ($Jdk) { "$Jdk\bin\java.exe" } else { 'java' }
$java = "$root\android\java\io\github\jarrodfeng\wwe2k14"
$obj = "$root\out\launcher_mobile\doc_tree_classes"
if (Test-Path $obj) { Remove-Item $obj -Recurse -Force }
[void](New-Item -ItemType Directory -Force "$obj\host", "$obj\android")
& $javac -encoding UTF-8 -nowarn -d "$obj\host" "$PSScriptRoot\doc_tree\DocIdsTest.java" "$java\DocIds.java"
if ($LASTEXITCODE -ne 0) { "doc_tree: javac (host) failed"; exit 1 }
& $javaexe -cp "$obj\host" io.github.jarrodfeng.wwe2k14.DocIdsTest
if ($LASTEXITCODE -ne 0) { exit 1 }
if ($AndroidJar -and (Test-Path $AndroidJar)) {
    & $javac --release 11 -encoding UTF-8 -nowarn -classpath $AndroidJar -d "$obj\android" "$java\DocIds.java" "$java\DocTree.java"
    if ($LASTEXITCODE -ne 0) { "doc_tree: javac against $AndroidJar failed"; exit 1 }
    "doc_tree: DocTree.java compiles against $AndroidJar"
} else {
    "doc_tree: no android.jar on this PC: DocTree.java not compiled here (build_apk.ps1 compiles it)"
}
exit 0
