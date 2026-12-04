# S112 LOGOSTORE: builds and runs tools\tests\logo_store_ext_test.cpp (src\logo_store_ext_core.h: a created superstar's logo store past
# 2 high / 10 low entries, and its sidecar). 0 game runs.
#   pwsh -NoProfile -File tools\tests\logo_store_ext_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$out = Join-Path $root 'out\logo_store_ext_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logo_store_ext_test.exe'
& clang++ -std=c++20 -O2 "-I$root\src" "$PSScriptRoot\logo_store_ext_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
