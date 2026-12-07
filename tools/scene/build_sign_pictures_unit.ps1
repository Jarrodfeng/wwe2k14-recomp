# S103 CSF: the units row's entry for the crowd signs' file pictures unit (tools\scene\sign_pictures_unit.cpp). Builds out\tools\sign_pictures_unit.exe by running the rig
# build (tools\scene\build_rig.ps1), which compiles the shared rig objects (the stale ones again) and links sign_pictures_unit.exe beside the other rig units.
# Compile only: no game, no run lock, no SDK. S115 CPROOF review: this script linked the rig's object list WITHOUT rebuilding the objects (a pass on stale code after a
# rig header edit) and ran the exe itself; now the rig build links it and tools\handback\check_units.py runs it with the unit's check-args.
#   pwsh -NoProfile -File tools\scene\build_sign_pictures_unit.ps1      then  out\tools\sign_pictures_unit.exe GAME_ROOT   (exit 0 = pass, 2 = no game files)
# tools\handback\check_units.py finds this script by its name (build_sign_pictures_unit.ps1 + sign_pictures_unit.cpp) and runs the exe on the main checkout's
# game_data\extracted when the diff touches the unit, its #include closure or a source this script names. The source the unit's cases run through (its #include
# closure counts too):
#   src\assets\crowd_prop_game_space.cpp
$ErrorActionPreference = 'Stop'
& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'build_rig.ps1')
if ($LASTEXITCODE -ne 0) { throw "build_rig.ps1 failed (exit $LASTEXITCODE): sign_pictures_unit.exe not built" }
