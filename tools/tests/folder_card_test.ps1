# S112 FOLDERPOP: builds and runs tools\tests\folder_card_test.cpp (the phone launcher's folder card over HOME,
# src\launcher_mobile\folder_card_core.h; two planted twins must fail first), then tools\tests\modal_scrim_imgui_test.cpp (the card's
# dimmed layer, src\launcher_mobile\modal_scrim_imgui.h, on a real ImGui context from the SDK's ImGui sources; its planted twin must
# fail first). 0 game runs.
#   pwsh -NoProfile -File tools\tests\folder_card_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\folder_card_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'folder_card_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\folder_card_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$imgui = Join-Path $root 'thirdparty\rexglue-sdk-src\thirdparty\imgui'
if (-not (Test-Path "$imgui\imgui.h")) { $imgui = 'C:\Users\Jarrod\wwe2k14-recomp\thirdparty\rexglue-sdk-src\thirdparty\imgui' }  # (a worktree has no thirdparty)
$gexe = Join-Path $out 'modal_scrim_imgui_test.exe'
$isrc = @('imgui.cpp', 'imgui_draw.cpp', 'imgui_widgets.cpp', 'imgui_tables.cpp') | ForEach-Object { Join-Path $imgui $_ }
& clang++ -std=c++20 -O1 -Wno-pragma-once-outside-header "-I$root\src" "-I$imgui" "$PSScriptRoot\modal_scrim_imgui_test.cpp" @isrc -o $gexe
if ($LASTEXITCODE -ne 0) { 'modal_scrim_imgui_test: compile failed'; exit 3 }
& $gexe
exit $LASTEXITCODE
