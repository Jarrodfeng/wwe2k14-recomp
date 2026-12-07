# S115 TECAA: builds and runs tools\tests\created_arenas_test.cpp (the created-arena save reader, src\assets\created_arenas.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\created_arenas_test.ps1
#       the frozen save mirror read in place (never written: compared before and after), the TEST mirror userdata_caa when present,
#       the PRTS bg rule, and the planted twins (scratch copies under this checkout's out\created_arenas_test\twins)
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$stb = Join-Path $root 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path "$stb\stb_image.h")) { $stb = "$main\thirdparty\rexglue-sdk-src\thirdparty\stb" }  # (a worktree has no thirdparty)
$out = Join-Path $root 'out\created_arenas_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'created_arenas_test.exe'
& clang++ -std=c++20 -O1 -Wall -Wextra -Wno-unused-function -D_CRT_SECURE_NO_WARNINGS "-I$root\src" "-I$stb" "$PSScriptRoot\created_arenas_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
# The mirrors are the MAIN checkout's out\bench (a landing worktree has none of its own).
$bench = if (Test-Path (Join-Path $root 'out\bench\userdata_frozen')) { $root } else { $main }
& $exe $bench (Join-Path $out 'twins')
exit $LASTEXITCODE
