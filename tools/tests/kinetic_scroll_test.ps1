# S112 SCROLLFEEL: builds and runs tools\tests\kinetic_scroll_test.cpp (the phone's finger-scroll fling, src\kinetic_scroll.h), then
# builds and runs tools\tests\kinetic_scroll_imgui_test.cpp (the Dear ImGui glue every phone list calls, src\kinetic_scroll_imgui.h, on a
# real ImGui context from the SDK's ImGui sources). 0 game runs. (The music picker flings through the same kinetic::Scroller: its own
# test is tools\music\build_picker_shots.ps1 -TestOnly.)
#   pwsh -NoProfile -File tools\tests\kinetic_scroll_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$imgui = Join-Path $root 'thirdparty\rexglue-sdk-src\thirdparty\imgui'
if (-not (Test-Path "$imgui\imgui.h")) { $imgui = 'C:\Users\Jarrod\wwe2k14-recomp\thirdparty\rexglue-sdk-src\thirdparty\imgui' }  # (a worktree has no thirdparty)
$out = Join-Path $root 'out\kinetic_scroll_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'kinetic_scroll_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\kinetic_scroll_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$gexe = Join-Path $out 'kinetic_scroll_imgui_test.exe'
$isrc = @('imgui.cpp', 'imgui_draw.cpp', 'imgui_widgets.cpp', 'imgui_tables.cpp') | ForEach-Object { Join-Path $imgui $_ }
& clang++ -std=c++20 -O1 -Wno-pragma-once-outside-header "-I$root\src" "-I$imgui" "$PSScriptRoot\kinetic_scroll_imgui_test.cpp" @isrc -o $gexe
if ($LASTEXITCODE -ne 0) { 'kinetic_scroll_imgui_test: compile failed'; exit 3 }
& $gexe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
exit 0
