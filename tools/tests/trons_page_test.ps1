# S114 TRONSPHONE: builds and runs tools\tests\trons_page_test.cpp (the phone launcher's MODS > TRONS page rules, src\launcher\trons_page_core.h;
# the tron replacement files, src\tron_files_core.h, with the custom slots; the wrestler -> tron table, src\assets\id_names.h; planted twins).
# 0 game runs.
#   pwsh -NoProfile -File tools\tests\trons_page_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\trons_page_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'trons_page_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\trons_page_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe (Join-Path $out 'work')
exit $LASTEXITCODE
