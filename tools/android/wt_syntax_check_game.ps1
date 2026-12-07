# S101 lane 127: Android (NDK clang, arm64) syntax-only compile of game-exe sources from a WORKTREE. Takes no run lock, starts no game, touches no
# device. S115 ANDROIDLEDGER: it runs tools\android\android_syntax.py (its header has the rules): the main checkout's Android game build's own lines
# (out\android\game-arm64-off) and compiler, parsed through tools\compile\game_syntax.py's result store, PCHs (src/pch_main.h for the main group,
# src/pch_units.h for every other unit) and per-launch admitted pool, the worktree's src first on the include path. It used to parse one unit at a
# time with the headers as text and no store (864 s for 101 units).
#   pwsh -NoProfile -File tools\android\wt_syntax_check_game.ps1 -Worktree <path> [-Files main.cpp,renderer_scene\arena_ours.cpp]
#   -Files default: src/main.cpp and every src\ file in CMakeLists.txt's WWE2K14_MAIN_SOURCES and WWE2K14_SOURCES.
#   -ListOnly: print the files it would check and stop (no build read, no compile).   Exit code = number of files with an error.
param([string]$Worktree = '', [string[]]$Files = @(), [switch]$ListOnly)
. "$PSScriptRoot\..\harness\required_param_guard.ps1"   # S112 RELEASEONE: never a prompt
Assert-RequiredParams $PSBoundParameters @('Worktree') 'pwsh -NoProfile -File tools\android\wt_syntax_check_game.ps1 -Worktree <path> [-Files main.cpp,...]'
$pyArgs = @('-I', (Join-Path $PSScriptRoot 'android_syntax.py'), '--root', (Resolve-Path $Worktree).Path)
$list = @($Files | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
if ($list.Count) { $pyArgs += @('--files', ($list -join ',')) }
if ($ListOnly) { $pyArgs += '--list-only' }
& py @pyArgs
exit $LASTEXITCODE
