# S112 LOGOSTOREKEY: builds and runs tools\tests\logo_store_tags_test.cpp (src\logo_store_tags_core.h: a created superstar's side logos
# named by global tags, one index for every superstar). 0 game runs.
#   pwsh -NoProfile -File tools\tests\logo_store_tags_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$out = Join-Path $root 'out\logo_store_tags_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logo_store_tags_test.exe'
& clang++ -std=c++20 -O2 "-I$root\src" "$PSScriptRoot\logo_store_tags_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
