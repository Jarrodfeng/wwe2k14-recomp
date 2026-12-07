# S115 TECAAPAINT: builds and runs tools\tests\created_arena_paint_test.cpp (a created arena's paint and logos, src\assets\created_arena_paint.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\created_arena_paint_test.ps1
#       A. planted bytes (the game's paint rules one by one, and a whole Apply); B. the player's own pac\car files with the frozen mirror's
#       arena 200 and the TEST mirror userdata_caa2 (both read in place, compared before and after; level 0 of every painted texture written
#       as a TGA under out\created_arena_paint_test\<mirror>); then the planted twins (each must fail its named check).
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$tp = Join-Path $root 'thirdparty\rexglue-sdk-src\thirdparty'
if (-not (Test-Path "$tp\stb\stb_image.h")) { $tp = "$main\thirdparty\rexglue-sdk-src\thirdparty" }  # (a worktree has no thirdparty)
$out = Join-Path $root 'out\created_arena_paint_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'created_arena_paint_test.exe'
& clang++ -std=c++20 -O1 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -fuse-ld=lld "-I$root\src" "-I$tp\stb" "-I$tp\xxHash" "$PSScriptRoot\created_arena_paint_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
# The mirrors and the game files are the MAIN checkout's (a landing worktree has neither of its own).
$bench = if (Test-Path (Join-Path $root 'out\bench\userdata_frozen')) { $root } else { $main }
$game = ''
foreach ($g in @((Join-Path $root 'game_data\extracted'), (Join-Path $main 'game_data\extracted'))) { if (Test-Path (Join-Path $g 'pac\car')) { $game = $g; break } }
& $exe $bench $game $out
$rc = $LASTEXITCODE
# Planted twins (g_paint_plant in the header): each must make its NAMED check fail.
$plants = [ordered]@{ '1' = 'tga.rows_flipped'; '2' = 'tga.palette_argb'; '3' = 'apply.logo_into_b'; '4' = 'apply.prts_skips_missing_parts' }
foreach ($p in $plants.Keys) {
  $o = & $exe --plant $p 2>&1
  $caught = ($LASTEXITCODE -eq 1) -and [bool]($o | Select-String -SimpleMatch ('FAIL ' + $plants[$p]))
  "twin plant $p ($($plants[$p])): $(if ($caught) { 'caught' } else { 'NOT CAUGHT' })"
  if (-not $caught) { $rc = 1 }
}
exit $rc
