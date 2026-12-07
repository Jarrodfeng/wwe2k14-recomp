# S115 save slots: make a SLOTTED TEST mirror for a game check, with the launchers' own core (tools\save\slots_make_test.cpp).
# Copies out\bench\<From> (default userdata_frozen, only read) to out\bench\<To>, moves its save into slot 1, adds an empty slot -Empty
# and makes slot -Active the active one. Then `run_list -Data <To>` starts the game on it WITHOUT the launchers' slot flags, so the game
# resolves the slot itself (src\save_slot_start.h). Refuses any target outside out\bench (never Jarrod's real save).
#   pwsh -NoProfile -File tools\save\slots_make_test.ps1 -To userdata_slots -Empty 2 -Active 2
param([string]$To = 'userdata_slots', [string]$From = 'userdata_frozen', [int]$Empty = 2, [int]$Active = 2)
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$main = 'C:\Users\Jarrod\wwe2k14-recomp'
if ($To -notmatch '^userdata_[A-Za-z0-9_]+$' -or $To -eq 'userdata_frozen') { "refused: -To must be a userdata_* TEST name under out\bench (not userdata_frozen)"; exit 2 }
. "$main\tools\env.ps1" *> $null
$json = Join-Path $main 'thirdparty\rexglue-sdk-src\thirdparty\inja\third_party\include'
$out = Join-Path $root 'out\slots_make_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'slots_make_test.exe'
& clang++ -std=c++20 -O2 "-I$root\src" "-I$json" -D_CRT_SECURE_NO_WARNINGS -Wno-deprecated-declarations "$PSScriptRoot\slots_make_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
$src = Join-Path $main "out\bench\$From"
$dst = Join-Path $main "out\bench\$To"
robocopy $src $dst /MIR /NFL /NDL /NJH /NJS | Out-Null
if ($LASTEXITCODE -ge 8) { "robocopy failed ($LASTEXITCODE)"; exit 2 }
& $exe $dst --empty $Empty --active $Active
exit $LASTEXITCODE
