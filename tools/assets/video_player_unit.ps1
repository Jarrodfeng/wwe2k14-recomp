# S112 R100MOVIE review: builds and runs tools\assets\video_player_unit.cpp, the PC TRONS / viewer player (src\assets\view\video_player.cpp) on four
# H.264 clips of known YUV: 1920x1080 (decoded as 1920x1088), 1280x720, 642x362 (decoded as 656x368), 1918x1078. Needs ffmpeg (libx264) on PATH.
# Usage: pwsh -NoProfile -File tools\assets\video_player_unit.ps1     (exit 0 = every clip matches the game's movie matrix)
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
. (Join-Path $repo 'tools\env.ps1') | Out-Null
$ff = Get-Command ffmpeg -ErrorAction SilentlyContinue
if (-not $ff) { Write-Host 'video_player_unit: no ffmpeg on PATH (it makes the test clips)'; exit 2 }
$dir = Join-Path $repo 'out\tools\video_player_unit'
New-Item -ItemType Directory -Force $dir | Out-Null
$exe = Join-Path $dir 'video_player_unit.exe'
& clang++ -O2 -std=c++20 -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -I (Join-Path $repo 'src') -I (Join-Path $repo 'src\assets\view') `
  (Join-Path $PSScriptRoot 'video_player_unit.cpp') (Join-Path $repo 'src\assets\view\video_player.cpp') -o $exe -lmfplat -lmfreadwrite -lmfuuid -lole32 -lpropsys
if ($LASTEXITCODE -ne 0) { Write-Host 'video_player_unit: build failed'; exit 1 }
$clips = @()
foreach ($size in @('1920x1080', '1280x720', '642x362', '1918x1078')) {
  $w, $h = $size -split 'x'
  $yuv = Join-Path $dir "q_$size.yuv"
  $mp4 = Join-Path $dir "q_$size.mp4"
  & $exe --write-yuv $w $h $yuv
  if ($LASTEXITCODE -ne 0) { Write-Host "video_player_unit: could not write $yuv"; exit 1 }
  & $ff.Source -loglevel error -y -f rawvideo -pix_fmt yuv420p -s $size -r 30 -i $yuv -c:v libx264 -qp 4 -pix_fmt yuv420p -profile:v high $mp4
  if ($LASTEXITCODE -ne 0) { Write-Host "video_player_unit: ffmpeg failed on $size"; exit 1 }
  Remove-Item $yuv
  $clips += $mp4
}
& $exe @clips
exit $LASTEXITCODE
