# S113 ANDLOGO: builds and runs tools\tests\logo_phone_test.cpp (the logo import both launchers share, src\launcher\logo_save_core.h; the
# picture fit src\logo_fit.h; the originals src\launcher_mobile\logo_originals.h; the Java / native answer number). 0 game runs.
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$stb = Join-Path $root 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path "$stb\stb_image.h")) { $stb = 'C:\Users\Jarrod\wwe2k14-recomp\thirdparty\rexglue-sdk-src\thirdparty\stb' }  # (a worktree has no thirdparty)
$out = Join-Path $root 'out\logo_phone_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logo_phone_test.exe'
& clang++ -std=c++20 -D_CRT_SECURE_NO_WARNINGS "-I$root\src" "-I$stb" "$PSScriptRoot\logo_phone_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
exit $LASTEXITCODE
