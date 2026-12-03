# S114 ROWNAMES: builds out\tools\rules_dump.exe (tools\menus\rules_dump\rules_dump.cpp) and, with -Out FILE, runs it into FILE and appends
# the family hook rows (src\mouse_rules\*_hooks.inc: their functions are SDK code the host build leaves out, so the rows are printed as
# text, comments dropped, whitespace joined). Compile only: no game, no SDK.
#   pwsh -NoProfile -File tools\menus\rules_dump\build_rules_dump.ps1 -Out out\rules_before.txt
param([string]$Out = '')
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'rules_dump.exe'
& clang++ -O0 -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -Wno-unused-command-line-argument (Join-Path $PSScriptRoot 'rules_dump.cpp') -o $exe
if ($LASTEXITCODE -ne 0) { throw 'rules_dump compile failed' }
Write-Host "built $exe"
if ($Out) {
  $lines = & $exe
  if ($LASTEXITCODE -ne 0) { throw 'rules_dump failed' }
  $hooks = foreach ($f in (Get-ChildItem (Join-Path $repo 'src\mouse_rules') -Filter '*_hooks.inc' | Sort-Object Name)) {
    $t = (Get-Content $f.FullName | Where-Object { $_ -notmatch '^\s*//' }) -join ' '
    $t = ($t -replace '\s+', ' ').Trim()
    if ($t) { "hooks $($f.Name): $t" }
  }
  $dir = Split-Path -Parent $Out
  if ($dir) { New-Item -ItemType Directory -Force $dir | Out-Null }
  [System.IO.File]::WriteAllText($Out, ((@($lines) + @($hooks)) -join "`n") + "`n")
  Write-Host "wrote $Out"
}
