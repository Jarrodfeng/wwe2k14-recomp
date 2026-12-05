# S112 LOGOTITLE: builds and runs tools\tests\title_logo_ext_test.cpp (src\title_logo_ext_core.h: a created title's custom logos past
# 2 high / 8 low, and the Layout parameter of src\logo_store_ext_core.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\title_logo_ext_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$out = Join-Path $root 'out\title_logo_ext_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'title_logo_ext_test.exe'
& clang++ -std=c++20 -O2 "-I$root\src" "$PSScriptRoot\title_logo_ext_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
