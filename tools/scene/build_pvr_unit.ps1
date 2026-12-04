# S112 PVRCLOTH: the units row's entry for the posed-vertex ring unit (tools\scene\pvr_unit.cpp). Builds out\tools\pvr_unit.exe by running the rig build (tools\scene\build_rig.ps1),
# which compiles the shared rig objects and links pvr_unit.exe beside frame_rig.exe and the other rig units. Compile only: no game, no run lock, no SDK.
#   pwsh -NoProfile -File tools\scene\build_pvr_unit.ps1
# tools\handback\check_units.py finds this script by its name (build_pvr_unit.ps1 + pvr_unit.cpp) and runs pvr_unit.exe bare (every check, no plant) when the diff touches the unit, its
# #include closure or a source this script names. The sources the unit's cloth / posed cases run through (their #include closures count too):
#   src\renderer_scene\front_end.cpp  src\renderer_scene\char_effects.cpp  src\renderer\renderer_parts\uploads.inc  src\renderer\renderer_parts\render.inc
# (the planted twins and the capture half stay with tools\scene\pvr_check.py)
$ErrorActionPreference = 'Stop'
& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'build_rig.ps1')
if ($LASTEXITCODE -ne 0) { throw "build_rig.ps1 failed (exit $LASTEXITCODE): pvr_unit.exe not built" }
