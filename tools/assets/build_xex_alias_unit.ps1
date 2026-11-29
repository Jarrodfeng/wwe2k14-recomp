# S111 NODENAMES review: builds out\tools\xex_alias_unit.exe (tools\assets\xex_alias_unit.cpp: the viewer's default.xex reader of the node-name alias strings,
# assets\xex_image.h, against out\harness\index\image.bin). Compile only: no game, no run lock, no SDK library.   pwsh -NoProfile -File tools\assets\build_xex_alias_unit.ps1
# The retail XEX key comes from the SDK source at build time, as tools\assets\build_viewer.ps1 takes it (never kept in this repo); without it the unit fails loudly.
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$outDir = Join-Path $repo 'out\tools'
New-Item -ItemType Directory -Force $outDir | Out-Null
$xexMod = Join-Path $repo 'thirdparty\rexglue-sdk-src\src\system\xex_module.cpp'
if (-not (Test-Path $xexMod)) {  # a worktree has no thirdparty folder: use the main checkout's
  $xexMod = Join-Path (Resolve-Path (Join-Path $repo '..\..\..')).Path 'thirdparty\rexglue-sdk-src\src\system\xex_module.cpp'
}
$key = @()
if ((Test-Path $xexMod) -and ((Get-Content $xexMod -Raw) -match 'xe_xex2_retail_key\[16\]\s*=\s*\{([^}]*)\}')) {
  $key = @("-DWWE_XEX_RETAIL_KEY=$((($Matches[1] -split ',') | ForEach-Object { $_.Trim() } | Where-Object { $_ }) -join ',')")
} else { Write-Host "warning: no XEX key in $xexMod (the unit will fail: an encrypted default.xex cannot be read)" }
& clang++ -O1 -g -std=c++20 -D_CRT_SECURE_NO_WARNINGS @key (Join-Path $PSScriptRoot 'xex_alias_unit.cpp') -o (Join-Path $outDir 'xex_alias_unit.exe')
if ($LASTEXITCODE -ne 0) { throw 'xex_alias_unit compile failed' }
Write-Host "built $(Join-Path $outDir 'xex_alias_unit.exe')"
