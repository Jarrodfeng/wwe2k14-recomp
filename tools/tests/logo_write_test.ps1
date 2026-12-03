# S113 LOGOWRITE: builds and runs tools\tests\logo_write_test.cpp (the logo writer both launchers use, src\launcher\logo_write.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\logo_write_test.ps1
#       the unit: the game's own logo saves under out\bench as the oracle (read through temp copies), a written slot's round trip, the
#       planted twins, the put-back of a damaged write
#   pwsh -NoProfile -File tools\tests\logo_write_test.ps1 -WriteInto out\bench\userdata_logowrite -Picture PNG [-Size 128|256] [-FromFrozen]
#       the real writer (backup, write, read-back check) into a TEST save mirror (never the frozen mirror itself, never a player's save);
#       -FromFrozen first copies out\bench\userdata_frozen there when the folder does not exist yet. Then the route
#       tools\input_scripts\short\logo_write_check.txt shows it in the game (run_list -Data userdata_logowrite).
param([string]$WriteInto = '', [string]$Picture = '', [int]$Size = 256, [switch]$FromFrozen)
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$main\tools\env.ps1" *> $null
$stb = Join-Path $root 'thirdparty\rexglue-sdk-src\thirdparty\stb'
if (-not (Test-Path "$stb\stb_image.h")) { $stb = "$main\thirdparty\rexglue-sdk-src\thirdparty\stb" }  # (a worktree has no thirdparty)
$out = Join-Path $root 'out\logo_write_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logo_write_test.exe'
& clang++ -std=c++20 -O2 -D_CRT_SECURE_NO_WARNINGS "-I$root\src" "-I$stb" "$PSScriptRoot\logo_write_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
if ($WriteInto) {
  $dest = if ([IO.Path]::IsPathRooted($WriteInto)) { $WriteInto } else { Join-Path $main $WriteInto }
  $frozen = Join-Path $main 'out\bench\userdata_frozen'
  if ((Resolve-Path -LiteralPath $frozen).Path -eq ((Resolve-Path -LiteralPath $dest -ErrorAction SilentlyContinue).Path)) { 'refused: never the frozen mirror itself'; exit 2 }
  if ($FromFrozen -and -not (Test-Path $dest)) {
    robocopy $frozen $dest /E /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { "robocopy failed ($LASTEXITCODE)"; exit 2 }
    "copied the frozen mirror to $dest"
  }
  & $exe --write-into $dest $Picture $Size
  exit $LASTEXITCODE
}
# The oracle is the game's own saves under the MAIN checkout's out\bench (a landing worktree has none of its own).
$bench = if (Test-Path (Join-Path $root 'out\bench')) { $root } else { $main }
& $exe $root $bench
exit $LASTEXITCODE
