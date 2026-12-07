# S115 V0GATE (docs\research\s115\V0GATE.md): builds the Arena Viewer's "rdr" backend, out\tools\wwe2k14_assets_rdr.exe, through tools\assets\build_viewer.ps1 -Backend rdr
# (the game's scene unit list, read from CMakeLists.txt). Compile only: no game, no run lock. About 30 s warm, 1-2 min in a fresh worktree.
#   pwsh -NoProfile -File tools\assets\build_viewer_rdr_unit.ps1
# The VIEWRDR lanes (docs\research\s115\VIEWRDR.md, V1-V8: the viewer onto the game renderer) put this script in their OWN proofs, with the viewer's hidden-shot test:
#   py -I tools\scene\selftest.py --game ..\..\..\game_data\extracted     (a landing worktree has no game_data: the main checkout's, three folders up)
# NOT in check.py's units row (S115 review, Jarrod 19:2x on the compile tax): every front-end lane would pay this build + selftest for a backend only the VIEWRDR lanes
# change. tools\handback\check_units.py finds this script by its name and lists it as skipped (it has no check source beside it): leave it that way. At V8 the rdr
# backend becomes the default viewer, which the normal viewer build covers.
$ErrorActionPreference = 'Stop'
& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'build_viewer.ps1') -Backend rdr
if ($LASTEXITCODE -ne 0) { throw "build_viewer.ps1 -Backend rdr failed (exit $LASTEXITCODE): wwe2k14_assets_rdr.exe not built" }
