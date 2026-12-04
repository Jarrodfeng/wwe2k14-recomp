# The required-parameter guard (S112 RELEASEONE). A [Parameter(Mandatory)] script parameter makes PowerShell PROMPT for it when it is left out,
# and a script started hidden or in the background then sits at that prompt with nobody to answer (v0.5.2: tools\android\build_all.ps1 without
# -Run waited 9 minutes). So the entry points under tools\android and tools\release declare no Mandatory parameter; each names the ones it
# needs here, right after its param block, and a missing one fails at once (exit 2, nothing ran) with the exact command to type:
#
#   param([string]$Run = '', ...)
#   . "$PSScriptRoot\..\harness\required_param_guard.ps1"
#   Assert-RequiredParams $PSBoundParameters @('Run') 'pwsh -NoProfile -File tools\android\build_game_android.ps1 -Run NAME [-Reconfigure]'
#
# A parameter counts as missing when it is not given or given empty / whitespace (an [int] given as 0 is given).
# tools\harness\required_param_guard_selftest.py checks that no such script declares Mandatory and that each guarded one fails fast.
# Dot-sourcing this file runs nothing: one function.

function Assert-RequiredParams {
    param([System.Collections.IDictionary]$Bound, [string[]]$Names, [string]$Usage)
    $missing = @($Names | Where-Object { -not $Bound.ContainsKey($_) -or [string]::IsNullOrWhiteSpace((@($Bound[$_]) -join '')) })
    if (-not $missing.Count) { return }
    $script = Split-Path -Leaf $MyInvocation.PSCommandPath
    Write-Host "${script}: REFUSED, nothing ran: missing $(($missing | ForEach-Object { "-$_" }) -join ', ') (this script never prompts). Run it as:"
    Write-Host "  $Usage"
    exit 2
}
