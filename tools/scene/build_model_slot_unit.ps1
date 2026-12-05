# S112 RELEASEFULL: the units row's entry for the model slot unit (tools\scene\model_slot_unit.cpp). Builds out\tools\model_slot_unit.exe by running the rig build (tools\scene\build_rig.ps1),
# which compiles the shared rig objects and links model_slot_unit.exe beside frame_rig.exe and the other rig units. Compile only: no game, no run lock, no SDK.
#   pwsh -NoProfile -File tools\scene\build_model_slot_unit.ps1
# tools\handback\check_units.py finds this script by its name (build_model_slot_unit.ps1 + model_slot_unit.cpp) and runs model_slot_unit.exe bare (every check, no plant) when the diff touches
# the unit, its #include closure or a source this script names:
#   src\renderer_scene\front_end.cpp  src\renderer_scene\record_frame.cpp  src\renderer_scene\frame_hooks.cpp  src\renderer_scene\rf_c_core.cpp
$ErrorActionPreference = 'Stop'
& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'build_rig.ps1')
if ($LASTEXITCODE -ne 0) { throw "build_rig.ps1 failed (exit $LASTEXITCODE): model_slot_unit.exe not built" }
