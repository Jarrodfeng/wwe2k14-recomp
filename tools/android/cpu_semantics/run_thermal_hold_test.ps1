# S115 HEADROOM: src\android_thermal_hold.h's heat hold (which signal drives it, hot / cool) on made-up readings
# (thermal_hold_test.cpp), built on the PC with clang. Seconds; no game run, no phone.
#   pwsh -NoProfile -File tools\android\cpu_semantics\run_thermal_hold_test.ps1
$ErrorActionPreference = 'Stop'
$R = Split-Path (Split-Path (Split-Path $PSScriptRoot))
. "$R\tools\env.ps1"
$d = Join-Path $R 'out\android\cpu_semantics\thermal_hold'
New-Item -ItemType Directory -Force $d | Out-Null
& clang++ -std=c++20 -O1 -Wall (Join-Path $PSScriptRoot 'thermal_hold_test.cpp') -o "$d\thermal_hold_test.exe"
if ($LASTEXITCODE) { throw 'thermal_hold_test build failed' }
& "$d\thermal_hold_test.exe"
exit $LASTEXITCODE
