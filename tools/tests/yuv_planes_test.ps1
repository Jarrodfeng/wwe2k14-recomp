# S114 TRONBLACK: builds and runs tools\tests\yuv_planes_test.cpp (src\yuv_planes_core.h, the Android tron decoder's decode-to-planes rule:
# NV12 / NV21 / I420 / P010, padded strides, crops, MediaImage2 blobs, colour format numbers; planted twins). 0 game runs.
#   pwsh -NoProfile -File tools\tests\yuv_planes_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$out = Join-Path $root 'out\yuv_planes_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'yuv_planes_test.exe'
& clang++ -std=c++20 -O1 -Wall "-I$root\src" "$PSScriptRoot\yuv_planes_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
