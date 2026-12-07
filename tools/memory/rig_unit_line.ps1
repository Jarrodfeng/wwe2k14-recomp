# CQM (2026-11-20): ONE compile of one source with the rig's exact compile line (tools\scene\rig_objs.ps1 Get-RigFlags, the one flag set build_rig / the dev rplay / the
# dev fview compile with since S115 RIGREUSE), so measure_peak.py can measure a single tool-build unit. The object goes to -Out (under this tree's out\). Same cache switch
# as the rig: WWE_NO_CCACHE=1 = plain clang++.
#   pwsh -NoProfile -File tools\memory\rig_unit_line.ps1 -Src src\renderer_scene\front_end.cpp -Out out\cqm\rig\front_end.o [-Show]
#   -Extra '-DX=1' appends flags (a define no other compile has = a guaranteed cache miss, for the sccache parent probe)
param([Parameter(Mandatory)][string]$Src, [Parameter(Mandatory)][string]$Out, [switch]$Show, [string[]]$Extra = @())
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
. (Join-Path $repo 'tools\cxx_cache.ps1')
. (Join-Path $repo 'tools\scene\rig_objs.ps1')
$rigArgs = @((Get-RigFlags $repo).Args)
New-Item -ItemType Directory -Force (Split-Path (Join-Path $repo $Out) -Parent) | Out-Null
Push-Location $repo
try {
  if ($Show) { Write-Host ("$cxx0 " + (@($cxxRest) + $rigArgs + $Extra + @($Src, '-o', $Out) -join ' ')) }
  & $cxx0 @cxxRest @rigArgs @Extra $Src -o $Out
  exit $LASTEXITCODE
} finally { Pop-Location }
