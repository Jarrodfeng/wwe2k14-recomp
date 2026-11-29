# SHADERMAP: builds shader_facts.cpp against the objects of a built SDK worktree (a copy of tools\shaders\packets\build_disasm.ps1: same toolchain, same
# link recipe). A HOST tool, not the game exe: no tools\build.ps1 and no run lock. 0 game runs.
#   & tools\shaders\shadermap\build_facts.ps1 [-Worktree C:\...\thirdparty\sdk-wt\s99]   -> out\tools\shadermap\shader_facts.exe (in the MAIN checkout;
#   out\tools is kept by the session-end tidy, out\shadermap is not)
param([string]$Worktree = 'C:\Users\Jarrod\wwe2k14-recomp\thirdparty\sdk-wt\s99')
$ErrorActionPreference = 'Stop'
$R = 'C:\Users\Jarrod\wwe2k14-recomp'
. "$R\tools\env.ps1" *> $null
$Tool = Join-Path $PSScriptRoot 'shader_facts.cpp'
$ViBuild = "$Worktree\out\build\win-amd64"
$Bin = "$R\out\tools\shadermap"
New-Item -ItemType Directory -Force $Bin | Out-Null
$wtF = $Worktree.Replace('\', '/')
$mainF = "$R\thirdparty\rexglue-sdk-src".Replace('\', '/')
Push-Location $ViBuild
try {
    $c = (& ninja -f build-Release.ninja -t commands src/graphics/CMakeFiles/rexgpu-xenos.dir/Release/pipeline/shader/translator.cpp.obj | Select-Object -Last 1)
    $c = $c -replace '^\S*sccache\S*\s+', ''
    $c = $c -replace '-Xclang -include-pch -Xclang \S+', '' -replace '-Xclang -include -Xclang \S+', ''
    $c = $c -replace '(?<=\s)-MD\s+-MT\s+\S+\s+-MF\s+\S+', '' -replace '(?<=\s)-o\s+\S+', '' -replace '(?<=\s)-c\s+\S+\s*$', ''
    $c = $c.Replace("$wtF/thirdparty", "$mainF/thirdparty")
    $obj = "$Bin\shader_facts.obj"
    $rsp = "$Bin\compile.rsp"
    ($c -replace '^\S+\s+', '').Replace('\"', '\\"') + " -c `"$($Tool.Replace('\', '/'))`" -o `"$($obj.Replace('\', '/'))`"" | Set-Content -Encoding ascii $rsp
    & clang++ "@$rsp"
    if ($LASTEXITCODE) { throw "compile failed $LASTEXITCODE" }
    $impl = Get-Content 'CMakeFiles\impl-Release.ninja'
    $at = ($impl | Select-String -Pattern '^build .*rexgpu-xenos\.dll' | Select-Object -First 1).LineNumber
    $libs = ($impl[$at..($at + 12)] | Where-Object { $_ -match '^\s+LINK_LIBRARIES = ' }) -replace '^\s+LINK_LIBRARIES = ', ''
    $objs = Get-ChildItem 'src\graphics\CMakeFiles\rexgpu-xenos.dir\Release' -Recurse -Filter *.obj | ForEach-Object { '"' + $_.FullName.Replace('\', '/') + '"' }
    $exe = "$Bin\shader_facts.exe"
    $lrsp = "$Bin\link.rsp"
    (@("`"$($obj.Replace('\', '/'))`"") + $objs + @($libs, '-fuse-ld=lld-link', '-Wl,/DEBUG:NONE', "-o `"$($exe.Replace('\', '/'))`"")) -join "`n" | Set-Content -Encoding ascii $lrsp
    & clang++ "@$lrsp"
    if ($LASTEXITCODE) { throw "link failed $LASTEXITCODE" }
} finally { Pop-Location }
Copy-Item "$Worktree\out\win-amd64\Release\rexruntime.dll" $Bin -Force
"built $exe"
