# S112 MODSHOME: builds and runs tools\tests\mods_home_test.cpp (the MODS home's layout maths, src\launcher\mods_home_core.h, with its
# planted twins, and the static checks of both launchers' hooks: the repo root is passed). 0 game runs.
#   pwsh -NoProfile -File tools\tests\mods_home_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\mods_home_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'mods_home_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\mods_home_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe $root
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
# (review) the dispatch made from the one category list: every row reaches its page, and a launcher with no page for a row does not
# compile (mods_home_pages_twin.cpp; its twin build leaves ModsPageTrons out and must fail on that name).
$twin = "$PSScriptRoot\mods_home_pages_twin.cpp"
$twinExe = Join-Path $out 'mods_home_pages_twin.exe'
& clang++ -std=c++20 -O1 "-I$root\src" $twin -o $twinExe
if ($LASTEXITCODE -ne 0) { 'pages twin: compile failed'; exit 2 }
& $twinExe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$err = (& clang++ -std=c++20 -fsyntax-only -DMODS_TWIN_MISSING_PAGE "-I$root\src" $twin 2>&1 | Out-String)
if ($LASTEXITCODE -eq 0) { 'FAIL: a launcher with no page for a category compiled (mods_home_pages_twin.cpp -DMODS_TWIN_MISSING_PAGE)'; exit 1 }
if ($err -notmatch 'ModsPageTrons') { "FAIL: the missing-page build failed, but not on ModsPageTrons:`n$err"; exit 1 }
'mods_home_pages_twin: a category with no page does not compile (ModsPageTrons named)'
exit 0
